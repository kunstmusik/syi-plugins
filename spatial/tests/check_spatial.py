#!/usr/bin/env python3
"""Check spatial rendering and optionally benchmark the encoders or the full score."""
import argparse
from array import array
import math
import os
from pathlib import Path
import re
import statistics
import struct
import subprocess
import tempfile
import time
import wave

FIXTURES = Path(__file__).resolve().parents[1] / "research" / "fixtures"
RATE = 48000
REFERENCE_NAMES = ("Ambix_Encoding_High_Order_zak", "FuMa_Encoding_2nd_3rd_Order_zak")


def csd(orchestra, score, channels=1, block=10, dbfs=1, sample_accurate=False, rate=RATE):
    return f"""<CsoundSynthesizer>
<CsOptions>
{'--sample-accurate' if sample_accurate else ''}
</CsOptions>
<CsInstruments>
sr = {rate}
ksmps = {block}
nchnls = {channels}
0dbfs = {dbfs}
{orchestra}
</CsInstruments>
<CsScore>
{score}
e
</CsScore>
</CsoundSynthesizer>
"""


def at(frame):
    return f"[{frame}/{RATE}]"


class Csound:
    def __init__(self, executable, plugin, directory):
        self.executable = executable
        self.plugin = plugin
        self.directory = directory
        self.env = dict(os.environ, CSOUND7RC="", SSDIR=str(directory),
                        OPCODE7DIR=str(directory), OPCODE7DIR64=str(directory),
                        CS_USER_PLUGINDIR=str(directory), LC_ALL="C")

    def run(self, source, flags, native=True, error=None):
        if isinstance(source, str):
            path = self.directory / "check.csd"
            path.write_text(source)
        else:
            path = source
        cmd = [self.executable, "-d"]
        if native:
            cmd.append(f"--opcode-lib={self.plugin}")
        start = time.perf_counter()
        result = subprocess.run([*cmd, *flags, str(path)], cwd=self.directory, env=self.env,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                                errors="replace", timeout=120)
        elapsed = time.perf_counter() - start
        log = result.stdout
        if error:
            assert result.returncode != 0 and error in log, log
        else:
            assert result.returncode == 0, log
            for failure in ("could not open library", "incompatible", "not a valid",
                            "cannot open", "failed to open", "init error", "perf error",
                            "deleting instr", "needs size"):
                assert failure not in log.lower(), log
        return elapsed, log

    def audio(self, source, native=True, threads=1):
        raw = self.directory / "render.raw"
        raw.unlink(missing_ok=True)
        self.run(source, ["-m0", "-j", str(threads), "-h", "--format=double", "-o", str(raw)],
                 native=native)
        return array("d", raw.read_bytes())


def compare(reference, actual, channels, tolerance, label):
    assert len(actual) == len(reference) and len(actual) > 0, (label, len(reference), len(actual))
    peak_error = 0.0
    for i, (want, got) in enumerate(zip(reference, actual)):
        delta = abs(got - want)
        if not delta <= tolerance:  # also catches NaN
            raise AssertionError(f"{label}, frame {i // channels}, channel {i % channels}: "
                                 f"expected {want:.12g}, got {got:.12g}, tolerance {tolerance:g}")
        peak_error = max(peak_error, delta)
    return peak_error


def udo(source, name):
    return re.search(rf"^[ \t]*opcode {name},.*?^[ \t]*endop\b", source, re.M | re.S).group()


def instrument(source, number):
    return re.search(rf"^[ \t]*instr {number}\b.*?^[ \t]*endin\b", source, re.M | re.S).group()


def reverb_macro(source):
    return re.search(r"^#define[ \t]+GLOBALREVERBENCODING\(W\).*?^#$", source, re.M | re.S).group()


def corrected_reverb_reference(baseline):
    # The generated macro reuses i-rate variables in one instrument. Give each
    # expansion its own coefficients while keeping the original equations and FDN.
    macro = reverb_macro(baseline)
    names = sorted(set(re.findall(r"^(i\w+)[ \t]*=", macro, re.M)))
    assert "i_x" in names and "iY3_3" in names
    pattern = r"\b(?:" + "|".join(names) + r")\b"
    fixed = re.sub(pattern, lambda match: match[0] + "$W.", macro)
    return baseline.replace(macro, fixed)


def corrected_reflection_reference(baseline):
    """Change only the old angle math and its coordinate clamps."""
    for name in ("Diff_Reflection", "Spec_Reflection"):
        original = udo(baseline, name)
        body = re.sub(r"^(kref[xyz])[ \t]*=[^\n]*\?[^\n]*0\.01[^\n]*$", "", original, flags=re.M)
        angles = """kEref = taninv2(krefz, sqrt(krefx^2 + krefy^2))
kAref = taninv2(krefy, krefx)
kAref = (kAref <= 0 ? kAref + 2 * $M_PI : kAref)
"""
        body, count = re.subn(r"(?ms)^kxref[ \t]*=.*?(?=^kDdiff[ \t]*=)", angles, body)
        assert count == 1, name
        body = (body.replace("6.2831", "(2 * $M_PI)")
                .replace("1.5707", "($M_PI / 2)")
                .replace("57.295779513", "(180 / $M_PI)"))
        baseline = baseline.replace(original, body)
    for name in ("Diffuse_Early_Reflections_zak", "Specular_Early_Reflections_zak"):
        original = udo(baseline, name)
        body, count = re.subn(r"^kx[ \t]*=[^\n]*0\.01[^\n]*$", "", original, flags=re.M)
        assert count == 1, name
        baseline = baseline.replace(original, body.replace("0.01745329252", "($M_PI / 180)"))
    return baseline


def reference_udos():
    baseline = (FIXTURES / "baseline.csd").read_text()
    return [udo(baseline, name) for name in REFERENCE_NAMES]


def zak_output(channels):
    signals = ", ".join(f"zar({c})" for c in range(channels))
    return f"outc {signals}\n  zacl 0, {channels - 1}"


def integer_parity(engine, definitions):
    directions = [(0, 0), (90, 0), (180, 0), (-75, 90), (121, -90), (29, 38), (-163, -53)]
    for fmt, limit in enumerate((7, 3)):
        channels = (limit + 1) ** 2
        for block in (1, 10, 32, 100):
            span = 3 * block
            cases = [(order, az, el) for order in range(limit + 1) for az, el in directions]
            score = "\n".join(f"i1 {at(i*span)} {at(span)} {order} {az} {el}"
                              for i, (order, az, el) in enumerate(cases))
            args = "aSig, kAz, kEl, p4"
            setup = "instr 1\n  aSig = 0.25 * 0dbfs\n  kAz init p5\n  kEl init p6"
            base = (f"zakinit {channels}, 1\n{definitions[fmt]}\n{setup}\n"
                    f"  {REFERENCE_NAMES[fmt]} {args}\n  {zak_output(channels)}\nendin")
            dbfs = 32768 if block == 32 else 1
            ref = engine.audio(csd(base, score, channels, block, dbfs), native=False)
            frames = span * len(cases)
            assert len(ref) == frames * channels, (fmt, block, frames, len(ref) // channels)
            assert all(max(map(abs, ref[c::channels])) > 0.001 for c in range(channels))
            for mix in (False, True):
                if mix:
                    body = (f"aBus[] init {channels}\n  spatial_ambix_enc_mix aBus, {args}, {fmt}, 0\n"
                            "  out aBus\n  clear aBus")
                else:
                    body = (f"aBus[] spatial_ambix_enc {args}, {fmt}, 0\n"
                            f"  if lenarray:i(aBus) != {channels} then\n    exitnow -1\n  endif\n"
                            "  out aBus")
                rendered = engine.audio(csd(f"{setup}\n  {body}\nendin", score, channels, block, dbfs))
                compare(ref, rendered, channels, 3e-6 * dbfs,
                        f"integer parity format={fmt}, mix={mix}, ksmps={block}")
    print("PASS per-channel UDO parity for ACN/SN3D orders 0–7 and FuMa orders 0–3", flush=True)


def changing_order(engine):
    # At zero elevation the second-degree ACN gains have these simple closed forms.
    orders = (1, 0.5, 1, 1.5, 2, 1.25, 0, 0, 2)
    angles = (0, 0, 0, 0, 90, 180, 45, -90, -45)
    block, channels = 10, 9
    for smooth in (0, 1):
        expected = []
        previous = None
        for order, az in zip(orders, angles):
            a = math.radians(az)
            w1, w2 = min(order, 1), max(order - 1, 0)
            target = (1, w1*math.sin(a), 0, w1*math.cos(a),
                      w2*math.sqrt(0.75)*math.sin(2*a), 0, -0.5*w2, 0,
                      w2*math.sqrt(0.75)*math.cos(2*a))
            for frame in range(1, block + 1):
                if previous is not None and smooth:
                    expected.extend(p + (g-p)*frame/block for p, g in zip(previous, target))
                else:
                    expected.extend(target)
            previous = target
        for mix in (False, True):
            op = ("aBus[] init 9\n  spatial_ambix_enc_mix aBus," if mix
                  else "aBus[] spatial_ambix_enc")
            body = f"""instr 1
  kOrders[] fillarray {', '.join(map(str, orders))}
  kAngles[] fillarray {', '.join(map(str, angles))}
  kIndex = timeinstk() - 1
  aSig = 1
  {op} aSig, kAngles[kIndex], 0, kOrders[kIndex], 0, {smooth}, 2
  if lenarray:i(aBus) != 9 then
    exitnow -1
  endif
  out aBus
  {'clear aBus' if mix else ''}
endin"""
            audio = engine.audio(csd(body, f"i1 0 {at(block*len(orders))}", channels, block))
            compare(expected, audio, channels, 1e-6, f"order sweep smooth={smooth}, mix={mix}")


def bus_boundaries(engine):
    orchestra = """gaBus[] init 5
instr 1
  aMarker = 0.125
  gaBus[4] = aMarker
endin
instr 2, 3
  aSig = p4
  spatial_ambix_enc_mix gaBus, aSig, p5, 0, 1
endin
instr 4
  out gaBus
  clear gaBus
endin"""
    score = f"i1 0 {at(40)}\ni2 {at(3)} {at(12)} 0.25 0\ni3 0 {at(19)} 0.5 90\ni4 0 {at(40)}"
    expected = []
    for i in range(40):
        front = 0.25 if 3 <= i < 15 else 0
        left = 0.5 if i < 19 else 0
        expected.extend((front+left, left, 0, front, 0.125))
    for threads in (1, 4):
        audio = engine.audio(csd(orchestra, score, 5, sample_accurate=True), threads=threads)
        compare(expected, audio, 5, 1e-7, f"shared bus with {threads} threads")

    # A different instrument inspects guarded samples so 'out' cannot mask an overrun.
    overwrite = """gaOut[] init 4
instr 1
  aSig = 0.25
  gaOut spatial_ambix_enc aSig, 0, 0, 1, 0, 0, 1
endin
instr 2
  out gaOut
  clear gaOut
endin"""
    score = f"i1 {at(3)} {at(12)}\ni2 0 {at(30)}"
    expected = [gain * (3 <= i < 15) for i in range(30) for gain in (0.25, 0, 0, 0.25)]
    compare(expected, engine.audio(csd(overwrite, score, 4, sample_accurate=True)),
            4, 1e-7, "overwrite partial blocks")


def validation(engine):
    def reject(body, error, globals=""):
        orc = f"{globals}\ninstr 1\n  aSig = 1\n  {body}\nendin"
        engine.run(csd(orc, "i1 0 0.01"), ["-m0", "-n"], error=error)
    reject("aBus[] spatial_ambix_enc aSig, 0, 0, 0, 2", "iFormat")
    reject("aBus[] spatial_ambix_enc aSig, 0, 0, 0, 0, 2", "iSmooth")
    reject("aBus[] spatial_ambix_enc aSig, 0, 0, 0, 1, 0, 4", "iMaxOrder")
    reject("aBus[] spatial_ambix_enc aSig, 0, 0, 0, 0, 0, 1.5", "iMaxOrder")
    reject("aBus[] spatial_ambix_enc aSig, 0, 0, -1", "kOrder within capacity")
    reject("aBus[] init 3\n  spatial_ambix_enc_mix aBus, aSig, 0, 0, 1", "kOrder within capacity")
    reject("aBus[] init 4\n  spatial_ambix_enc_mix aBus, aSig, 0, 0, 1, 0, 0, 2", "enough channels")
    reject("aBus[][] init 2, 2\n  spatial_ambix_enc_mix aBus, aSig, 0, 0, 0", "one-dimensional")
    reject("setksmps 2\n  spatial_ambix_enc_mix gaBus, aSig, 0, 0, 0", "ksmps",
           "gaBus[] init 4")
    reject("aBus[] spatial_ambix_enc aSig, sqrt(-1), 0, 0", "angles must be finite")
    reject("aBus[] init 4\n  if timeinstk() > 1 then\n    trim aBus, 3\n  endif\n"
           "  spatial_ambix_enc_mix aBus, aSig, 0, 0, 1", "bus shape or block size changed")


def local_audio(engine):
    # A mono source can come from the destination itself. Exercise a real local
    # block size and ensure writing W leaves the original source available for X.
    body = """instr 1
  setksmps 2
  aBus[] init 4
  aSig = 0.25
  aBus[0] = aSig
  spatial_ambix_enc_mix aBus, aBus[0], 0, 0, 1
  aLocal[] spatial_ambix_enc aBus[3], 90, 0, 1, 0, 0, 1
  outch 1, aBus[0], 2, aBus[3], 3, aLocal[0], 4, aLocal[1]
  clear aBus
endin"""
    compare([0.5, 0.25, 0.25, 0.25] * 40,
            engine.audio(csd(body, f"i1 0 {at(40)}", 4)), 4, 1e-7, "local array alias")
    body = """instr 1
  aSig = 0.25
  vaset sqrt(-1), 2, aSig
  vaset exp(1000), 5, aSig
  aLocal[] spatial_ambix_enc aSig, 0, 0, 0, 0, 0, 0
  aBus[] init 1
  spatial_ambix_enc_mix aBus, aSig, 0, 0, 0
  outch 1, aLocal[0], 2, aBus[0]
  clear aBus
endin"""
    expected = [0 if i % 10 in (2, 5) else 0.25 for i in range(40) for _ in range(2)]
    compare(expected, engine.audio(csd(body, f"i1 0 {at(40)}", 2)), 2, 1e-7, "nonfinite input")


def make_score_assets(directory):
    # GEN01 and diskin2 recognize a sound file by its header. Use deterministic PCM
    # in all five files, including the small stand-ins for the unused instrument tables.
    pcm = b"".join(struct.pack("<h", round(4800 * math.sin(2 * math.pi * 311 * i / RATE)))
                   for i in range(RATE))
    for name in ("fox.wav", "soundin.110", "fwavblnk.aiff", "twopeaks.aiff", "marmstk1.wav"):
        with wave.open(str(directory / name), "wb") as out:
            out.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
            out.writeframes(pcm * 12 if name == "fox.wav" else pcm[:1024])


def reflected_fixture(engine, source, native):
    # Use the template's own multichannel output to check the hybrid bus before decoding.
    settings = {"giorder": 7, "gimethod": 2, "gidiffref": 1, "gispecref": 1,
                "gienc_dec": 2, "giformat": 39}  # encoded output, raw doubles
    for control, value in settings.items():
        source, count = re.subn(rf"(?m)^({control}[ \t]+(?:init|=)[ \t]+)\d+",
                                rf"\g<1>{value}", source)
        assert count == 1, control
    source = source.replace("[10.0 + 6]", "1").replace("i101\t0.0\t10\t", "i101\t0.0\t0.5\t")
    engine.run(source, ["-m0", "-n"], native=native)
    encoded, = engine.directory.glob("*-7th_orderACN-Sn3D-encode.*")
    audio = array("d", encoded.read_bytes())
    encoded.unlink()
    return audio


def fixture_parity(engine):
    assert not list(FIXTURES.glob("*.blue")), "Blue source files belong outside the fixtures"
    make_score_assets(engine.directory)
    baseline = (FIXTURES / "baseline.csd").read_text()
    reference = corrected_reverb_reference(baseline)
    port = (FIXTURES / "native.csd").read_text()
    ref = engine.audio(reference, native=False)
    assert len(ref) == 2 * RATE * 16 and all(max(map(abs, ref[c::2])) > 0.01 for c in (0, 1))
    actual = engine.audio(port)
    error = compare(ref, actual, 2, 2e-6, "16-second score with 22 independent directions")
    original = engine.audio(FIXTURES / "baseline.csd", native=False)
    assert len(original) == len(actual) and all(map(math.isfinite, original))
    change = max(abs(a - b) for a, b in zip(original, actual))
    assert change > 1e-4, "the fixture must distribute the 22 wet taps"
    print(f"PASS 16-second stereo render, error vs corrected UDO {error:.3g}, "
          f"peak change from original projection {change:.5g}", flush=True)
    ref = reflected_fixture(engine, corrected_reflection_reference(reference), native=False)
    assert len(ref) == 64 * RATE and max(map(abs, ref[63::64])) > 0.01
    error = compare(ref, reflected_fixture(engine, port, native=True), 64, 2e-6, "reflected ACN scene")
    print(f"PASS 64-channel fixture with both reflection paths, maximum absolute error {error:.3g}",
          flush=True)


def dense_score(mode, definition, duration):
    channels = 64
    args = "aSig, kAz, kEl, 7"
    if mode == "UDO + ZAK":
        header = f"zakinit 64, 1\n{definition}"
        encode = f"{REFERENCE_NAMES[0]} {args}"
        consume = zak_output(channels)
    else:
        header = "gaBus[] init 64"
        encode = (f"aEncoded[] spatial_ambix_enc {args}, 0, 0\n  gaBus += aEncoded"
                  if mode == "array + sum" else f"spatial_ambix_enc_mix gaBus, {args}, 0, 0")
        consume = "out gaBus\n  clear gaBus"
    body = f"""{header}
instr 1
  aSig oscili 0.001, 200 + p4
  kAz line p4, p3, p4 + 195
  kEl line 53, p3, -47
  {encode}
endin
instr 2
  {consume}
endin"""
    notes = [f"i1 0 {duration} {voice*3.75}" for voice in range(50)]
    notes.append(f"i2 0 {duration}")
    return csd(body, "\n".join(notes), channels)


def benchmark(engine, definition):
    modes = ("UDO + ZAK", "array + sum", "in-place mix")
    ref = engine.audio(dense_score(modes[0], definition, 0.05), native=False)
    assert max(map(abs, ref)) > 0.001
    for mode in modes[1:]:
        compare(ref, engine.audio(dense_score(mode, definition, 0.05)), 64, 2e-6, mode)
    cases = {m: (dense_score(m, definition, 4), m != modes[0]) for m in modes}
    time_renders(engine, cases, "50 moving seventh-order voices, 4 seconds")


def benchmark_full_score(engine):
    base = FIXTURES / "baseline.csd"
    native = FIXTURES / "native.csd"
    fixed, port = corrected_reverb_reference(base.read_text()), native.read_text()
    # Keep the corrected geometry when swapping the UDO reverb into the native score.
    reference = "\n".join((reverb_macro(fixed), udo(fixed, "Spatial_Global_Reverb_2_0"),
                           instrument(fixed, 30000)))
    control = port.replace(instrument(port, 30000), reference)
    compare(engine.audio(fixed, native=False), engine.audio(control), 2, 2e-6, "full-score timing control")
    time_renders(engine, {"corrected UDO": (fixed, False), "original baseline": (base, False),
                          "native encoder + UDO": (control, True), "native encoder + reverb": (native, True)},
                 "16-second stock FuMa score")


def time_renders(engine, cases, title):
    modes = tuple(cases)
    wall = {mode: [] for mode in modes}
    cpu = {mode: [] for mode in modes}
    for first in range(len(modes)):
        for mode in modes[first:] + modes[:first]:
            source, native = cases[mode]
            elapsed, log = engine.run(source, ["-m128", "-j1", "-n"], native=native)
            wall[mode].append(elapsed)
            match = re.search(r"Elapsed time at end of performance:.*?CPU:\s*([\d.]+)s", log)
            if match:
                cpu[mode].append(float(match[1]))
    print(f"{title}, 48 kHz, ksmps=10, one thread, median of {len(modes)} renders", flush=True)
    for label, readings in (("wall", wall), ("CPU", cpu)):
        if all(len(values) == len(modes) for values in readings.values()):
            base = statistics.median(readings[modes[0]])
            for mode in modes:
                elapsed = statistics.median(readings[mode])
                print(f"  {label:4}  {mode:24} {elapsed:.3f} s   {base / elapsed:.2f}x", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plugin", type=Path)
    parser.add_argument("csound", nargs="?", default="csound")
    parser.add_argument("--benchmark", action="store_true")
    parser.add_argument("--benchmark-full-score", action="store_true")
    args = parser.parse_args()
    plugin = args.plugin.resolve()
    assert plugin.is_file(), plugin
    with tempfile.TemporaryDirectory(prefix="spatial-check-") as temp:
        engine = Csound(args.csound, plugin, Path(temp))
        definitions = reference_udos()
        integer_parity(engine, definitions)
        changing_order(engine)
        bus_boundaries(engine)
        validation(engine)
        local_audio(engine)
        fixture_parity(engine)
        if args.benchmark:
            benchmark(engine, definitions[0])
        if args.benchmark_full_score:
            benchmark_full_score(engine)
    print("All spatial checks passed.", flush=True)


if __name__ == "__main__":
    main()
