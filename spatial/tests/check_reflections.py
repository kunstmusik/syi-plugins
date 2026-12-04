#!/usr/bin/env python3
"""Check static and moving early reflections, and optionally benchmark 50 voices."""
import argparse
from array import array
import math
import os
from pathlib import Path
import re
import statistics
import subprocess
import sys
import tempfile
import time

from check_spatial import (Csound, FIXTURES, RATE, REFERENCE_NAMES, at, compare,
                           corrected_reflection_reference, csd, udo, zak_output)

PATHS = ("Diffuse_Early_Reflections_zak", "Specular_Early_Reflections_zak")
ROOM = "1.6, 1.3, 1.1, 0.18, 8000, 1"
UNIT = 4


def reference_udos(baseline):
    names = ("VBAP_zak", *REFERENCE_NAMES, "Diff_Reflection", PATHS[0],
             "Spec_Reflection", PATHS[1])
    return "\n".join(udo(baseline, name) for name in names)


def reflection_score(controls, definition, notes, native, mode=2, order=7, fmt=0,
                     block=10, bound=0, sample_accurate=False):
    channels = (order + 1)**2
    if native:
        header = f"gaBus[] init {channels}"
        encode = ("spatial_early_ref_mix gaBus, aSig, kAz, kEl, kDist, "
                  f"{ROOM}, {UNIT}, {order}, {mode}, {fmt}, {bound}")
        consume = "out gaBus\n  clear gaBus"
    else:
        header = f"giunit init {UNIT}\nzakinit {channels}, 1\n{definition}"
        method = 1 if fmt == 1 else 2
        paths = PATHS if mode == 2 else PATHS[mode:mode + 1]
        encode = "\n  ".join(
            f"{path} aSig, kAz, kEl, kDist, {ROOM}, {method}, {order}" for path in paths)
        consume = zak_output(channels)
    body = f"""{header}
instr 1
  {controls}
  {encode}
endin
instr 2
  {consume}
endin"""
    return csd(body, notes, channels, block, sample_accurate=sample_accurate)


def parity(reference, actual, channels, label, max_peak=0.002, max_rms=0.004):
    assert len(reference) == len(actual) > 0, (label, len(reference), len(actual))
    peak_error = relative_error = 0.0
    active_channels = 0
    for channel in range(channels):
        want, got = reference[channel::channels], actual[channel::channels]
        peak = max(map(abs, want))
        if peak < 1e-8:
            assert all(abs(x) < 1e-8 for x in got), (label, channel, max(map(abs, got)))
            continue
        active_channels += 1
        differences = [abs(a - b) for a, b in zip(want, got)]
        delta = max(differences)
        error = math.sqrt(sum(d*d for d in differences) / sum(x*x for x in want))
        assert delta <= max_peak * peak + 3e-7 and error <= max_rms, (label, channel, delta, peak, error)
        peak_error = max(peak_error, delta)
        relative_error = max(relative_error, error)
    assert active_channels, f"{label}: no active channels"
    return peak_error, relative_error


def static_tests(engine, legacy, corrected):
    controls = """aSig mpulse 0.5, 0
  kAz init p4
  kEl init p5
  kDist init p6"""
    # Axis-aligned and centered sources exercise the removed coordinate clamps.
    cases = ((27, 20, 0.63), (-145, -34, 0.85), (136, 36, 1.20), (90, 0, 0.7), (0, 90, 0.8), (0, 0, 0))
    span = RATE // 8
    notes = "\n".join(f"i1 {at(i * span)} {at(span)} {az} {el} {dist}"
                      for i, (az, el, dist) in enumerate(cases))
    notes += f"\ni2 0 {at(span * len(cases))}"
    peak = legacy_peak = 0
    for mode, order, fmt in ((0, 7, 0), (1, 7, 0), (0, 3, 1), (1, 3, 1)):
        channels = (order + 1)**2
        args = (mode, order, fmt)
        old = engine.audio(reflection_score(controls, legacy, notes, False, *args), native=False)
        ref = engine.audio(reflection_score(controls, corrected, notes, False, *args), native=False)
        actual = engine.audio(reflection_score(controls, corrected, notes, True, *args, bound=1.2))
        assert len(ref) == len(actual) == len(cases) * span * channels
        for index, case in enumerate(cases):
            start = index * span * channels
            end = start + span * channels
            peak_error, _ = parity(ref[start:end], actual[start:end], channels, (case, args))
            peak = max(peak, peak_error)
            if index < 3:
                error, _ = parity(old[start:end], actual[start:end], channels,
                                  ("original UDO", case, args))
                legacy_peak = max(legacy_peak, error)
            # Cubic interpolation can produce a tiny sample just before the peak.
            a, b = ref[start:end:channels], actual[start:end:channels]
            if max(map(abs, a)) > 1e-4:
                threshold = max(map(abs, a)) * 0.01
                aa = next(i for i, x in enumerate(a) if abs(x) > threshold)
                bb = next(i for i, x in enumerate(b) if abs(x) > threshold)
                assert abs(aa - bb) <= 1, (case, args, aa, bb)
        if mode == 0 and order == 7:
            assert not any(actual[i] for i in range(len(actual)) if i % channels >= 16)
        if mode == 1 and order == 7:
            assert max(map(abs, actual[63::channels])) > 1e-4
    print(f"PASS static impulse parity in ACN and FuMa, peak error {peak:.3g} with corrected angles "
          f"and {legacy_peak:.3g} against the original UDOs off axes", flush=True)


def motion(benchmark=False):
    if benchmark:
        return """aSig oscili 0.005, 209 + p4 * 3
  kAz linseg 23 + p4 * 0.2, p3 * 0.4, 63 + p4 * 0.2, p3 * 0.6, 39 + p4 * 0.2
  kEl linseg -31, p3 * 0.55, -15, p3 * 0.45, -38
  kDist linseg 0.62, p3 * 0.6, 1.18, p3 * 0.4, 0.84"""
    return """aPulse mpulse 0.18, 0.047
  aTone oscili 0.05, 173 + p4
  aSig = aPulse + aTone
  kAz linseg 28, p3 * 0.35, 86, p3 * 0.3, 114, p3 * 0.35, 152
  kEl linseg -16, p3 * 0.2, 0, p3 * 0.42, 39, p3 * 0.38, 29
  kDist linseg 0.64, p3 * 0.4, 1.27, p3 * 0.6, 0.73"""


def moving_tests(engine, legacy, corrected):
    controls = motion()
    notes = "i1 0 0.6 0\ni2 0 0.6"
    peak = relative = 0
    for block in (10, 32):
        refs = []
        for mode in (0, 1, 2):
            ref = engine.audio(reflection_score(controls, corrected, notes, False, mode, block=block),
                               native=False)
            actual = engine.audio(reflection_score(controls, corrected, notes, True, mode, block=block,
                                                   bound=1.3))
            p, r = parity(ref, actual, 64, ("moving", mode, block))
            peak, relative = max(p, peak), max(r, relative)
            refs.append(actual)
        compare(array("d", (a + b for a, b in zip(*refs[:2]))), refs[2], 64, 2e-6, "combined mode")
        default_history = engine.audio(reflection_score(controls, corrected, notes, True, block=block))
        compare(default_history, refs[2], 64, 2e-6, "shortened delay history")
    off_axis = motion(benchmark=True)
    notes = "i1 0 0.24 5\ni2 0 0.24"
    ref = engine.audio(reflection_score(off_axis, legacy, notes, False), native=False)
    actual = engine.audio(reflection_score(off_axis, corrected, notes, True))
    legacy_peak, _ = parity(ref, actual, 64, "moving, original UDO")
    print(f"PASS moving-source parity in both modes and combined, peak error {peak:.3g} "
          f"with corrected angles, worst channel relative RMS {relative:.3g}, "
          f"peak error {legacy_peak:.3g} against the original UDOs off axes", flush=True)


def bus_tests(engine):
    score = f"i1 {at(3)} {at(2604)}\ni1 {at(51)} {at(3252)}\ni2 0 {at(3700)}"
    orc = f"""gaBus[] init 6
instr 1
  aSig oscili 0.25, 197
  spatial_early_ref_mix gaBus, aSig, 37, 24, 0.9, {ROOM}, {UNIT}, 1
endin
instr 2
  aMarker = 0.125
  gaBus[4] = aMarker
  out gaBus
  clear gaBus
endin"""
    source = csd(orc, score, 6, block=32, sample_accurate=True)
    slow, parallel = (engine.audio(source, threads=threads) for threads in (1, 4))
    compare(slow, parallel, 6, 1e-7, "shared bus writers")
    assert max(map(abs, slow[0::6])) > .005
    assert all(x == .125 for x in slow[4:6 * 3700:6])
    # The renderer only masks instrument 2's own boundary, so writes from a
    # reflection note after its last active sample remain observable here.
    assert not any(x for i, x in enumerate(slow[6*3303:], start=6*3303) if i % 6 < 4)
    bounded = orc.replace(f"{UNIT}, 1", f"{UNIT}, 1, 2, 0, 0.8")
    engine.run(csd(bounded, "i1 0 .01", 6), ["-n"], error="source position outside configured range")
    print("PASS sample-accurate notes, multithreaded bus writers and spare channels", flush=True)


def vbap_definition():
    native = (FIXTURES / "native.csd").read_text()
    definitions = []
    for name in ("VBAP_mix", "VbapReflections"):
        match = re.search(rf"(?ms)^opcode {name}\(.*?^[ \t]*endop\b", native)
        assert match, name
        definitions.append(match[0])
    return "\n".join(definitions)


def vbap_score(controls, definition, notes, native, mode=2, *, array_reference=False):
    layout = "vbaplsinit 2, 18, " + ", ".join(str(az) for az in range(0, 360, 20))
    if native or array_reference:
        bus = f"giunit init {UNIT}\ngaVbap[] init 18"
        speakers = ", ".join(f"gaVbap[{ch}]" for ch in range(18))
        consume = f"aPad = 0\n  outc {speakers}, aPad, aPad\n  clear gaVbap"
    else:
        bus = f"giunit init {UNIT}\nzakinit 20, 1"
        consume = "outc " + ", ".join(f"zar({ch})" for ch in range(1, 21)) + "\n  zacl 1, 20"
    if native:
        encode = f"VbapReflections(aSig, kAz, kEl, kDist, {ROOM}, {UNIT}, {mode})"
    else:
        paths = PATHS if mode == 2 else PATHS[mode:mode + 1]
        encode = "\n  ".join(f"{path} aSig, kAz, kEl, kDist, {ROOM}, 0, 0" for path in paths)
    return csd(f"""{bus}
{layout}
{definition}
instr 1
  {controls}
  {encode}
endin
instr 2
  {consume}
endin""", notes, 20, sample_accurate=True)


def vbap_tests(engine, legacy, native):
    controls = """aSig mpulse .5, 0
  kAz init p4
  kEl init p5
  kDist init p6"""
    positions = ((0, 0, 0.65), (90, 0, 0.7), (0, 90, 0.8), (180, -90, .8),
                 (359.99, -18, 1.2), (0, 0, 0))
    span = RATE // 8
    anchors = [f"i1 {at(i * span + 3)} {at(span - 7)} {az} {el} {dist}"
               for i, (az, el, dist) in enumerate(positions)]
    anchors.append(f"i2 0 {at(span * len(positions))}")
    moving = motion().replace("linseg 28, p3 * 0.35, 86, p3 * 0.3, 114, p3 * 0.35, 152",
                              "line 340 + p4, p3, 730 + p4")
    notes = "i1 [3/48000] .6 0\ni1 [2443/48000] .48 103\ni2 0 .65"
    bounded, count = re.subn(r"(?m)(spatial_early_ref_taps [^\n]* iMode)$", r"\1, 1.3", native)
    assert count == 1
    error = 0
    for label, scene, score in (("static impulses", controls, "\n".join(anchors)),
                                ("overlapping moving sources", moving, notes)):
        for mode in (0, 1, 2):
            ref = engine.audio(vbap_score(scene, legacy, score, False, mode), native=False)
            assert max(map(abs, ref)) > .001, (label, mode)
            assert not any(ref[18::20]) and not any(ref[19::20])
            if label == "static impulses":
                assert all(max(map(abs, ref[i:i + span * 20])) > .0005
                           for i in range(0, len(ref), span * 20)), mode
            elif mode == 2:
                assert all(max(map(abs, ref[ch::20])) > .001 for ch in range(18))
                short_history = engine.audio(vbap_score(scene, bounded, score, True))
                compare(ref, short_history, 20, 2e-6, "bounded VBAP wall history")
            for threads in (1, 4):
                out = engine.audio(vbap_score(scene, native, score, True, mode), threads=threads)
                assert not any(out[18::20]) and not any(out[19::20])
                error = max(error, compare(ref, out, 20, 2e-6, (label, mode, threads)))
    print(f"PASS static and moving VBAP reflections on 18 speakers and two silent pads "
          f"with 1 and 4 threads, peak error {error:.3g}", flush=True)


def timed_render(engine, source, native, *, threads=1):
    flags = ["-m128", f"-j{threads}", "-n"]
    if not hasattr(os, "wait4") or sys.platform not in ("darwin", "linux"):
        wall, log = engine.run(source, flags, native=native)
        rss_mib = None
    else:
        path = engine.directory / "benchmark.csd"
        path.write_text(source)
        command = [engine.executable, "-d", *flags, str(path)]
        if native:
            command.insert(2, f"--opcode-lib={engine.plugin}")
        start = time.perf_counter()
        with tempfile.TemporaryFile() as log_file:
            with subprocess.Popen(command, cwd=engine.directory, env=engine.env,
                                  stdout=log_file, stderr=subprocess.STDOUT) as proc:
                while True:
                    pid, status, usage = os.wait4(proc.pid, os.WNOHANG)
                    if pid:
                        break
                    if time.perf_counter() - start >= 120:
                        proc.kill()
                        proc.wait()
                        raise TimeoutError("reflection benchmark exceeded 120 seconds")
                    time.sleep(0.01)
                proc.returncode = os.waitstatus_to_exitcode(status)
            wall = time.perf_counter() - start
            log_file.seek(0)
            log = log_file.read().decode(errors="replace")
        assert proc.returncode == 0, log
        rss_mib = usage.ru_maxrss / (1024**2 if sys.platform == "darwin" else 1024)
    match = re.search(r"Elapsed time at end of performance:.*?CPU:\s*([\d.]+)s", log)
    assert match, log
    return float(match[1]), wall, rss_mib


def benchmark(engine, legacy, corrected):
    voices, duration = 50, 4
    controls = motion(benchmark=True)

    def scene(native, seconds, udos, bound=0):
        notes = "\n".join(f"i1 0 {seconds} {i}" for i in range(voices))
        return reflection_score(controls, udos, notes + f"\ni2 0 {seconds}", native, bound=bound)

    ref = engine.audio(scene(False, .1, legacy), native=False)
    short_history = engine.audio(scene(True, .1, corrected, bound=1.2))
    parity(ref, short_history, 64, "50-voice reflection scene")
    compare(short_history, engine.audio(scene(True, .1, corrected)), 64, 2e-6, "50-voice short history")
    cases = (
        ("UDO + ZAK", scene(False, duration, legacy), False),
        ("native, 200 ms history", scene(True, duration, corrected), True),
        ("native, source bound 1.2", scene(True, duration, corrected, bound=1.2), True),
    )
    timings = {name: [] for name, _, _ in cases}
    for i in range(len(cases)):
        for name, source, native in cases[i:] + cases[:i]:
            timings[name].append(timed_render(engine, source, native))
    print("50 moving voices, diffuse + specular, seventh-order ACN, 4 seconds at 48 kHz")
    print("ksmps 10, one performance thread, no disk output, median of 3 runs per path")
    for name, values in timings.items():
        cpu = statistics.median(v[0] for v in values)
        wall = statistics.median(v[1] for v in values)
        rss = [v[2] for v in values if v[2] is not None]
        memory = f"{statistics.median(rss):.1f} MiB" if rss else "unavailable on this platform"
        print(f"  {name:27} CPU {cpu:.3f} s   wall {wall:.3f} s   peak RSS {memory}", flush=True)


def benchmark_vbap(engine, legacy, native):
    notes = "\n".join([*(f"i1 0 1 {voice}" for voice in range(50)), "i2 0 1"])
    # Keep the same array panner and bus in both builds to isolate propagation.
    panner = native.split("\nopcode VbapReflections", 1)[0].replace("opcode VBAP_mix(", "opcode VBAP_zak(")
    array_legacy = legacy.replace(udo(legacy, "VBAP_zak"), panner, 1)
    controls = motion(benchmark=True)
    cases = (
        ("scalar reflection DSP", vbap_score(controls, array_legacy, notes, False, array_reference=True)),
        ("native reflection taps", vbap_score(controls, native, notes, True)),
    )
    measurements = {label: [] for label, _ in cases}
    for repeat in range(3):
        offset = repeat % len(cases)
        for label, source in cases[offset:] + cases[:offset]:
            measurements[label].append(timed_render(engine, source, True))
    print("50 moving VBAP voices, both reflection paths, 1 second at 48 kHz, ksmps=10, "
          "one thread, median of 3", flush=True)
    for label, runs in measurements.items():
        cpu, wall = (statistics.median(run[index] for run in runs) for index in (0, 1))
        rss = [run[2] for run in runs if run[2] is not None]
        memory = f"{statistics.median(rss):.1f} MiB" if rss else "unavailable on this platform"
        print(f"  {label:27} CPU {cpu:.3f} s   wall {wall:.3f} s   peak RSS {memory}", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plugin", type=Path)
    parser.add_argument("csound", nargs="?", default="csound")
    parser.add_argument("--benchmark", action="store_true")
    parser.add_argument("--benchmark-vbap", action="store_true")
    args = parser.parse_args()
    baseline = (FIXTURES / "baseline.csd").read_text()
    legacy = reference_udos(baseline)
    corrected = reference_udos(corrected_reflection_reference(baseline))
    vbap = vbap_definition()
    with tempfile.TemporaryDirectory(prefix="spatial-reflections-") as temp:
        engine = Csound(args.csound, args.plugin.resolve(), Path(temp))
        static_tests(engine, legacy, corrected)
        moving_tests(engine, legacy, corrected)
        bus_tests(engine)
        vbap_tests(engine, legacy, vbap)
        if args.benchmark:
            benchmark(engine, legacy, corrected)
        if args.benchmark_vbap:
            benchmark_vbap(engine, legacy, vbap)


if __name__ == "__main__":
    main()
