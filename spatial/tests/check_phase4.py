#!/usr/bin/env python3
"""Check Phase 4 conversion and output, with optional previous-fixture parity and timing."""
import argparse
from array import array
from pathlib import Path
import re
import tempfile

from check_decoders import BASIS_FRAMES, FUMA, MIXED_FRAMES, basis_input, basis_score
from check_spatial import (Csound, FIXTURES, RATE, compare, csd, fixture_settings, instrument,
                           make_score_assets, moving_fixture, time_renders, udo)


def conversion_parity(engine, native):
    legacy = udo((FIXTURES / "baseline.csd").read_text(), "Ambix_to_FuMa_conversion")
    conversion = re.search(r"(?ms)^[ \t]*opcode AmbixToFuMa\(.*?^[ \t]*endop\b", native)
    assert conversion, "missing AmbixToFuMa fixture UDO"
    inputs = ", ".join(f"a{channel}" for channel in FUMA)
    outputs = ", ".join(f"aOut{channel}" for channel in FUMA)
    score = basis_score((0,))
    reference = csd(f"""{legacy}
instr 1
{basis_input()}
{outputs} Ambix_to_FuMa_conversion {inputs}
outc {outputs}
endin""", score, len(FUMA))
    actual = csd(f"""{conversion[0]}
instr 1
{basis_input()}
aInput[] fillarray {inputs}
aOutput[] = AmbixToFuMa(aInput)
out aOutput
endin""", score, len(FUMA))
    expected = engine.audio(reference, native=False)
    assert len(expected) == len(FUMA) * (len(FUMA) * BASIS_FRAMES + MIXED_FRAMES)
    assert all(max(map(abs, expected[ch::len(FUMA)])) > 0.1 for ch in range(len(FUMA)))
    peak = compare(expected, engine.audio(actual), len(FUMA), 1e-12, "16-channel AmbiX to FuMa")
    print(f"PASS all 16 AmbiX conversion inputs, peak error {peak:.3g}", flush=True)


def render_output(engine, source, suffix, threads):
    _, log = engine.run(source, ["-m0", "-n", f"-j{threads}"])
    output, = engine.directory.glob(f"*{suffix}.*")
    audio = array("d", output.read_bytes())
    output.unlink()
    return audio, log


def meter_values(log):
    peaks = re.findall(r"instr 32000:\s*time\s+([\d.]+):\s+([\d.]+)", log)
    scales = re.findall(r"Scaling (?:encoded files|decoded audiofile) with ([\d.]+)", log)
    return [float(value) for pair in peaks for value in pair], list(map(float, scales))


def meter_reset(engine, native):
    source = fixture_settings(native, {"gimethod": 1, "giorder": 3, "gienc_dec": 2,
                                       "giformat": 39, "gidc": 0})
    writer = """instr 31999
aW = p4
gaAmbi[0] = aW
endin
"""
    source = source.replace("</CsInstruments>", writer + "</CsInstruments>", 1)
    score = """<CsScore>
i10 0 3.2
i32000 0 3.2
i31999 .25 .1 -3
i31999 1.25 .1 -1.5
e
</CsScore>"""
    source, count = re.subn(r"(?s)<CsScore>.*?</CsScore>", score, source)
    assert count == 1
    _, log = render_output(engine, source, "3rdorderFuMa-enc", 1)
    warnings = list(map(float, re.findall(r"peak ACN_0/W = ([\d.]+)", log)))
    compare([4.2426, 2.1213], warnings, 1, 1e-6, "FuMa W correction and periodic reset")
    _, scales = meter_values(log)
    compare([1, 1 / 3], scales, 1, 1e-6, "cumulative encoded file meter")
    print("PASS FuMa W peak reset and cumulative encoded scaling recommendation", flush=True)


def output_scene(source, method, order, output, layout, channels):
    source = moving_fixture(source)
    voice = instrument(source, 101)
    motion = {"D": (0.5, 6)}
    if method != 0:
        motion["E"] = (-34, 48)  # Excite every 3-D basis channel.
    moving = voice
    for axis, (start, end) in motion.items():
        moving, count = re.subn(rf"(?m)^k{axis}[ \t]*=[^\n]*\bk{axis}_centre\b[^\n]*$",
                                f"k{axis} line {start}, idur, {end}", moving)
        assert count == 1, axis
    source = source.replace(voice, moving)
    if output == 1:
        source = source.replace("nchnls=2", f"nchnls={channels}", 1)
    return fixture_settings(source, {"gimethod": method, "giorder": order, "gienc_dec": output,
                                     "gidecchnls": layout, "giformat": 39, "gidc": 1,
                                     "gidiffref": 1, "gispecref": 1})


def fixture_parity(engine, reference, native):
    cases = (
        (2, 7, 2, 2.1, "7th_orderACN-Sn3D-encode", 64),
        (1, 3, 2, 2.1, "3rdorderFuMa-enc", 16),
        (0, 0, 2, 2.1, "vbap", 20),
        (2, 3, 1, 2.1, "uhj-stereo", 2),
        (2, 2, 1, 4, "square_2nd-dec_1-4", 4),
        (2, 2, 1, 8, "cube_2nd-dec_1-8", 8),
    )
    for method, order, output, layout, suffix, channels in cases:
        base = output_scene(reference, method, order, output, layout, channels)
        expected, ref_log = render_output(engine, base, suffix, 1)
        assert len(expected) == channels * (RATE * 4 // 5), suffix
        audible = 18 if method == 0 else channels
        assert all(max(map(abs, expected[ch::channels])) > 0.01 for ch in range(audible)), suffix
        assert all(not any(expected[ch::channels]) for ch in range(audible, channels)), suffix
        ref_peaks, ref_scales = meter_values(ref_log)
        source = output_scene(native, method, order, output, layout, channels)
        peak = 0.0
        for threads in (1, 4):
            actual, log = render_output(engine, source, suffix, threads)
            peak = max(peak, compare(expected, actual, channels, 2e-7, (suffix, threads)))
            assert all(not any(actual[ch::channels]) for ch in range(audible, channels)), suffix
            peaks, scales = meter_values(log)
            compare(ref_peaks, peaks, 2, 1e-5, (suffix, threads, "printed peak and time"))
            compare(ref_scales, scales, 1, 1e-6, (suffix, threads, "printed scaling"))
        print(f"PASS DC-enabled {suffix}, {channels} channels with 1 and 4 threads, "
              f"peak error {peak:.3g}", flush=True)


def benchmark(engine, reference, native):
    # Exercise ACN decoding and DC filtering over the unshortened score.
    settings = {"gimethod": 2, "giorder": 3, "gidc": 1, "gienc_dec": 0, "gidecchnls": 2.1}
    control, port = (fixture_settings(source, settings) for source in (reference, native))
    expected = engine.audio(control)
    assert len(expected) == 2 * 16 * RATE and max(map(abs, expected)) > 0.01
    cases = {"scalar Phase 4 control": (control, True), "native Phase 4": (port, True)}
    for threads in (1, 4):
        peak = compare(expected, engine.audio(port, threads=threads), 2, 2e-7,
                       f"full-score output, threads={threads}")
        print(f"PASS 16-second full-score stereo at {threads} thread(s), peak error {peak:.3g}",
              flush=True)
        time_renders(engine, cases, "16-second score, third-order ACN to UHJ with DC enabled",
                     threads=threads, repeats=3)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plugin", type=Path)
    parser.add_argument("csound", nargs="?", default="csound")
    parser.add_argument("--reference", type=Path, help="previous native fixture for A/B comparison")
    parser.add_argument("--benchmark", action="store_true", help="time the full score with 1 and 4 threads")
    args = parser.parse_args()
    if args.benchmark and args.reference is None:
        parser.error("--benchmark requires --reference")
    plugin = args.plugin.resolve()
    assert plugin.is_file(), plugin
    native = (FIXTURES / "native.csd").read_text()
    with tempfile.TemporaryDirectory(prefix="spatial-phase4-") as temp:
        engine = Csound(args.csound, plugin, Path(temp))
        conversion_parity(engine, native)
        make_score_assets(engine.directory)
        meter_reset(engine, native)
        if args.reference is not None:
            reference = args.reference.read_text()
            fixture_parity(engine, reference, native)
            if args.benchmark:
                benchmark(engine, reference, native)


if __name__ == "__main__":
    main()
