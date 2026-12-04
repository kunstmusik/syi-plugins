#!/usr/bin/env python3
"""Check binaural convolution and optionally time the two fixture decoders."""
import argparse
import math
import os
from pathlib import Path
import re
import shutil
import sys
import tempfile

from check_spatial import Csound, FIXTURES, compare, csd, time_renders


RATES = (44100, 48000, 96000)
ORDERS = (2, 3)
FUMA = "wxyzrstuvklmnopq"
HOP = {44100: 128, 48000: 128, 96000: 256}
TOLERANCE = 2e-7


def synthetic_parity(engine):
    # Tap indices straddle the hop boundaries and reach a third partition.
    rows = (
        {0: .5, 127: -.25, 128: .125, 269: .2},
        {15: .4, 135: -.3, 290: .125},
        {1: -.25, 126: .5, 256: -.15},
        {6: .2, 129: .5, 256: -.1},
    )
    hop = 128
    notes = ((3, 610), (803, 333))
    end = 1160
    assignments = "\n".join(f"iFIR[{row}][{tap}] = {gain}"
                            for row, taps in enumerate(rows) for tap, gain in taps.items())
    orchestra = f"""instr 1
  iFIR[][] init 4, 291
  {assignments}
  aOne mpulse 0.5, 0
  aTwo mpulse -0.25, 0, 37 / sr
  aInput[] fillarray aOne, aTwo
  aStereo[] spatial_binaural aInput, iFIR, {hop}
  out aStereo
endin
instr 2
  aZero = 0
  outc aZero, aZero
endin"""
    for block in (1, 10, 32):
        rate = 48000
        score = "\n".join(f"i1 [{start}/{rate}] [{length}/{rate}]" for start, length in notes)
        score += f"\ni2 0 [{end}/{rate}]"
        expected = [0.0] * (end * 2)
        for start, length in notes:
            for ear in range(2):
                for channel, (offset, amplitude) in enumerate(((0, .5), (37, -.25))):
                    for tap, gain in rows[ear * 2 + channel].items():
                        frame = offset + hop + tap
                        if frame < length:
                            expected[(start + frame) * 2 + ear] += amplitude * gain
        actual = engine.audio(csd(orchestra, score, 2, block, sample_accurate=True, rate=rate))
        # Csound can pad the last output block beyond the requested end.
        expected.extend([0.] * (len(actual) - len(expected)))
        compare(expected, actual, 2, TOLERANCE, f"synthetic 3-partition binaural, ksmps={block}")
    print("PASS synthetic binaural latency, tap placement, tails and partial blocks", flush=True)


def extract_udo(source, name):
    match = re.search(rf"^[ \t]*opcode[ \t]+{name}(?=[ \t(,]).*?^[ \t]*endop\b",
                      source, flags=re.M | re.S)
    assert match, f"missing fixture UDO {name}"
    return match[0]


def binaural_source(fixture, rate, order, optimized, scene, seconds=0.1):
    projection = "Binaural_Speakers_2nd_order" if order == 2 else "Octagon1_Decode_3rd_order"
    decoder = "Binaural_Decode_2nd_order" if order == 2 else "Binaural_Decode_3rd_order"
    names = ("Decode_Matrix", projection, decoder)
    if optimized:
        names = ("Load_Binaural_Bank", *names)
    definitions = "\n".join(extract_udo(fixture, name) for name in names)
    if optimized:
        definitions = "#define SPATIAL_BINAURAL #1#\n" + definitions
    components = FUMA[:(order + 1) ** 2]
    if scene == "impulse":
        signals = "\n".join(f"a{component} mpulse {0.36 if i == 0 else -0.09}, 0, {i * 3}/sr"
                            for i, component in enumerate(components))
        control = "kBlend init 0.37"
    else:
        signals = "\n".join(f"a{component} oscili {0.05 if i % 2 == 0 else -0.04}, {93 + i * 71}\n"
                            f"a{component} *= aWindow" for i, component in enumerate(components))
        window = ("aWindow linseg 0, .002, 1, .025, 1, .003, 0, .07, 0"
                  if scene == "motion" else "aWindow = 1")
        signals = f"{window}\n{signals}"
        control = "kBlend oscili 0.5, 36\nkBlend += 0.5"
    args = ", ".join(f"a{component}" for component in components)
    if order == 2:
        args += ", kBlend"
    body = f"""{definitions}
instr 1
{signals}
{control}
aLeft, aRight {decoder} {args}
outc aLeft, aRight
endin"""
    return csd(body, f"i1 0 {seconds}", 2, 10, rate=rate)


def data_paths(root, rate):
    return tuple(root / f"hrtf-{rate}-{ear}.dat" for ear in ("left", "right"))


def locate_hrtf_dirs(executable, explicit):
    if explicit is not None:
        return [explicit.resolve()]
    settings = [os.environ.get(name, "") for name in ("SPATIAL_HRTF_DIR", "SADIR", "SSDIR")]
    paths = [Path(path).expanduser() for setting in settings
             for path in re.split(r"[;" + re.escape(os.pathsep) + r"]", setting) if path]
    prefix = Path(executable).resolve().parent.parent
    for root in (prefix, Path("/usr"), Path("/usr/local"), Path(sys.prefix)):
        paths.extend(root / name for name in ("share/csound", "share/csound/samples", "share/csound7/samples"))
    for root in (Path.home() / "Library/Frameworks", Path("/Library/Frameworks")):
        paths.extend(sorted((root / "CsoundLib64.framework/Versions").glob("7*/samples")))
    paths.append(FIXTURES.parents[3] / "csound/samples")
    return [path.resolve() for path in paths]


def hrtf_parity(engine, fixture, rate, order):
    largest = [0.0, 0.0]
    for scene in ("impulse", "motion"):
        sources = [binaural_source(fixture, rate, order, optimized, scene)
                   for optimized in (False, True)]
        reference, actual = (engine.audio(text) for text in sources)
        assert len(reference) == len(actual) == rate // 5, (rate, order, scene)
        for ear in range(2):
            want, got = reference[ear::2], actual[ear::2]
            label = (rate, order, scene, ("left", "right")[ear])
            peak = max(map(abs, want))
            assert peak > 1e-3 and all(map(math.isfinite, want)), label
            assert all(map(math.isfinite, got)), label
            if scene == "impulse":
                ends = []
                for audio in (want, got):
                    significant = [i for i, x in enumerate(audio) if abs(x) >= peak * 1e-5]
                    assert significant, label
                    ends.append((significant[0], significant[-1]))
                assert ends[0] == ends[1] and ends[0][0] >= HOP[rate], (label, ends)
                assert ends[0][1] > ends[0][0] + 10, (label, ends)
            if scene == "motion":
                cutoff = int(rate * 0.03)
                # Excitation ends here. Convolution must still produce the tail.
                assert max(map(abs, want[cutoff:cutoff + 2 * HOP[rate]])) > 1e-5, label
                assert max(map(abs, want[cutoff + 5 * HOP[rate]:])) < TOLERANCE, label
            error = compare(want, got, 1, TOLERANCE, f"binaural {label}")
            largest[ear] = max(largest[ear], error)
    print(f"PASS order {order} at {rate} Hz, ksmps=10, peak error "
          f"L {largest[0]:.3g} / R {largest[1]:.3g}", flush=True)


def benchmark(engine, fixture, seconds, repeats):
    for order in ORDERS:
        cases = {
            label: (binaural_source(fixture, 48000, order, optimized, "benchmark", seconds), True)
            for label, optimized in (("hrtfstat + delay", False), ("shared IFFT", True))
        }
        time_renders(engine, cases, f"Order {order} binaural, {seconds:g} seconds", repeats=repeats)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plugin", type=Path)
    parser.add_argument("csound", nargs="?", default="csound")
    parser.add_argument("--hrtf-dir", type=Path, help="directory containing the six Csound HRTF data files")
    parser.add_argument("--require-hrtf", action="store_true", help="fail if any HRTF data files are missing")
    parser.add_argument("--benchmark", action="store_true", help="time both decoders at 48 kHz after parity checks")
    parser.add_argument("--seconds", type=float, default=20, help="audio duration per benchmark render")
    parser.add_argument("--repeats", type=int, default=3, help="benchmark renders per decoder")
    args = parser.parse_args()
    if not math.isfinite(args.seconds) or args.seconds <= 0 or args.repeats < 1:
        parser.error("benchmark seconds and repeat count must be positive")
    executable = shutil.which(args.csound)
    assert executable, f"could not locate {args.csound!r}"
    fixture = (FIXTURES / "native.csd").read_text()
    paths = locate_hrtf_dirs(executable, args.hrtf_dir)
    available = {rate: next((p for p in paths if all(f.is_file() for f in data_paths(p, rate))), None)
                 for rate in RATES}
    missing = [rate for rate, directory in available.items() if directory is None]
    if missing and (args.hrtf_dir or args.require_hrtf):
        parser.error(f"missing Csound HRTF files at sample rates {missing}, use --hrtf-dir")
    if args.benchmark and available[48000] is None:
        parser.error("the benchmark needs both 48 kHz Csound HRTF files, use --hrtf-dir")
    plugin = args.plugin.resolve()
    assert plugin.is_file(), plugin
    with tempfile.TemporaryDirectory(prefix="spatial-binaural-") as temp:
        work = Path(temp)
        engine = Csound(executable, plugin, work)
        engine.env["SADIR"] = str(work)
        synthetic_parity(engine)
        if missing:
            print(f"SKIP real-HRTF parity at sample rates {missing}", flush=True)
        if len(missing) < len(RATES):
            sys.path.insert(0, str(FIXTURES.parent))
            from prepare_binaural import bank_path, prepare_bank

            for rate, directory in available.items():
                if directory is None:
                    continue
                for asset in data_paths(directory, rate):
                    shutil.copyfile(asset, work / asset.name)
                for order in ORDERS:
                    prepare_bank(executable, rate, order, directory, bank_path(work, rate, order))
                    hrtf_parity(engine, fixture, rate, order)
        if args.benchmark:
            benchmark(engine, fixture, args.seconds, args.repeats)


if __name__ == "__main__":
    main()
