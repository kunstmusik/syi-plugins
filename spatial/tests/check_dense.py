#!/usr/bin/env python3
"""Compare the dense Csound and spatial fixtures and optionally benchmark both."""
import argparse
from array import array
import math
from pathlib import Path
import re
import statistics
import tempfile

from check_reflections import timed_render
from check_spatial import Csound, FIXTURES, RATE


CHANNELS = ("left", "right")
THREADS = (1, 4)
DEFAULTS = {"DENSE_WAVES": 14, "DENSE_CONTROL": 0, "DENSE_DOPPLER": 1, "DENSE_LOCAL_REVERB": 1}
FRAMES = RATE * 9 // 2


def validate_audio(audio, frames, label):
    assert len(audio) == frames * len(CHANNELS), (label, len(audio))
    for channel, name in enumerate(CHANNELS):
        samples = audio[channel::len(CHANNELS)]
        assert all(map(math.isfinite, samples)), (label, name, "nonfinite samples")
        assert max(map(abs, samples)) > 0.001, (label, name, "silent output")


def compare_channels(reference, actual, label, peak_limit, rms_limit):
    failures = []
    for channel, name in enumerate(CHANNELS):
        expected = reference[channel::len(CHANNELS)]
        observed = actual[channel::len(CHANNELS)]
        differences = [got - want for want, got in zip(expected, observed)]
        peak = max(map(abs, differences))
        rms = math.sqrt(math.fsum(delta * delta for delta in differences)
                        / math.fsum(sample * sample for sample in expected))
        print(f"  {label}, {name}: peak error {peak:.6g}, relative RMS error {rms:.6g}", flush=True)
        if peak > peak_limit or rms > rms_limit:
            failures.append(f"{label}, {name} exceeds peak {peak_limit:g} or RMS {rms_limit:g} tolerance")
    return failures


def fixture_parity(engine, cases):
    print(f"Dense score parity, {FRAMES} stereo frames at {RATE} Hz", flush=True)
    audio = {}
    failures = []
    for label, source, native in cases:
        for threads in THREADS:
            print(f"  Rendering {label} with {threads} thread(s)", flush=True)
            rendered = engine.audio(source, native=native, threads=threads)
            validate_audio(rendered, FRAMES, (label, threads))
            audio[label, threads] = rendered
        failures.extend(compare_channels(audio[label, 1], audio[label, 4],
                                         f"{label} at 1 vs 4 threads", 1e-7, 1e-6))
    baseline, spatial = (case[0] for case in cases)
    for threads in THREADS:
        failures.extend(compare_channels(audio[baseline, threads], audio[spatial, threads],
                                         f"Csound vs spatial, threads={threads}", 2e-6, 5e-6))
    assert not failures, "\n".join(failures)


def bus_smoke(engine):
    source = FIXTURES / "dense.csd"
    raw = engine.directory / "dense-bus.raw"
    flags = ["-m0"]

    def render(control, groups, threads, expected_groups, waves=2):
        label = f"control={control}, groups={groups}, threads={threads}, waves={waves}"
        raw.unlink(missing_ok=True)
        _, log = engine.run(source, [*flags, f"-j{threads}", f"--smacro:DENSE_WAVES={waves}",
                                    f"--omacro:DENSE_CONTROL={control}",
                                    f"--omacro:DENSE_BUS_GROUPS={groups}", "-h",
                                    "--format=double", "-o", str(raw)])
        selection = f"Dense bus groups: {expected_groups} (Csound threads: {threads})"
        assert selection in log, (label, selection, log)
        audio = array("d", raw.read_bytes())
        validate_audio(audio, RATE + RATE * waves // 4, label)
        return audio

    reference = render(0, 0, 1, 1)
    cases = (
        (0, 0, 4, 4),
        (0, 1, 4, 1),
        (0, 2, 2, 2),
        (0, 3, 4, 3),
        (0, 4, 1, 4),
        (1, 0, 1, 1),
        (1, 0, 4, 1),
        (2, 0, 1, 1),
        (2, 0, 2, 2),
        (2, 0, 4, 4),
        (2, 1, 4, 1),
        (2, 4, 4, 4),
        (3, 0, 1, 1),
        (3, 0, 2, 2),
        (3, 0, 4, 4),
        (3, 1, 4, 1),
        (3, 3, 4, 3),
    )
    failures = []
    for control, groups, threads, expected_groups in cases:
        actual = render(control, groups, threads, expected_groups)
        label = f"control={control}, groups={groups}, threads={threads}"
        failures.extend(compare_channels(reference, actual, label, 1e-7, 1e-6))
    for threads in THREADS:
        named = render(2, 0, threads, threads, waves=4)
        slots = render(3, 0, threads, threads, waves=4)
        failures.extend(compare_channels(named, slots, f"reused slots, threads={threads}", 1e-7, 1e-6))
    assert not failures, "\n".join(failures)

    # Exercise the cap without starting five Csound performance threads on a small runner.
    cap_source = source.read_text()
    thread_query = "giThreads = spatial_thread_count()"
    assert cap_source.count(thread_query) == 1, "missing dense thread-count query"
    cap_source = cap_source.replace(thread_query, "giThreads = 5", 1)
    _, log = engine.run(cap_source, [*flags, "-j1", "--i-only", "--smacro:DENSE_WAVES=0"])
    assert "Dense bus groups: 4 (Csound threads: 5)" in log, log

    for invalid in ("-1", "1.5", "5"):
        engine.run(source, [*flags, "-n", f"--omacro:DENSE_BUS_GROUPS={invalid}"],
                   error="DENSE_BUS_GROUPS must be an integer from 0 to 4")
    print("PASS dense bus selection and stereo parity with direct, named and scheduled controls", flush=True)


def benchmark(engine, cases, repeats=3):
    for threads in THREADS:
        print(f"Timing renders with {threads} thread(s)", flush=True)
        measurements = {label: [] for label, _, _ in cases}
        for repeat in range(repeats):
            offset = repeat % len(cases)
            for label, source, native in cases[offset:] + cases[:offset]:
                measurements[label].append(timed_render(engine, source, native, threads=threads))
        print(f"Dense score, 48 kHz, ksmps=10, threads={threads}, {repeats} no-output render(s) per case")
        for label, runs in measurements.items():
            cpu, wall = (statistics.median(run[index] for run in runs) for index in (0, 1))
            rss = [run[2] for run in runs if run[2] is not None]
            memory = f"{statistics.median(rss):.1f} MiB" if rss else "unavailable on this platform"
            print(f"  {label:14} CPU {cpu:.3f} s   wall {wall:.3f} s   peak RSS {memory}", flush=True)


def control_benchmark(engine, source):
    for waves, repeats in ((14, 3), (56, 1)):
        print(f"Scheduled control transport, {waves} waves at the same 50-voice peak", flush=True)
        score = source.replace("#define DENSE_WAVES #14#", f"#define DENSE_WAVES #{waves}#")
        modes = [("Named channels", 2), ("Reusable slots", 3)]
        if waves == 14:
            modes.append(("Inline producer", 0))
        cases = tuple((label, score.replace("#define DENSE_CONTROL #0#",
                                            f"#define DENSE_CONTROL #{control}#"), True)
                      for label, control in modes)
        benchmark(engine, cases, repeats)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plugin", type=Path)
    parser.add_argument("csound", nargs="?", default="csound")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--benchmark", action="store_true", help="benchmark after checking sample parity")
    mode.add_argument("--bus-smoke", action="store_true", help="check dense bus selection using only the native fixture")
    mode.add_argument("--control-benchmark", action="store_true",
                      help="time the two scheduled control transports at 14 and 56 waves")
    parser.add_argument("--bus-groups", type=int, choices=range(5), default=0,
                        help="set native bus groups for the full comparison (0 selects automatically)")
    args = parser.parse_args()
    if (args.bus_smoke or args.control_benchmark) and args.bus_groups:
        parser.error("--bus-groups applies to the full baseline comparison")
    plugin = args.plugin.resolve()
    assert plugin.is_file(), plugin
    with tempfile.TemporaryDirectory(prefix="spatial-dense-") as temp:
        engine = Csound(args.csound, plugin, Path(temp))
        if args.bus_smoke:
            bus_smoke(engine)
            return
        native = (FIXTURES / "dense.csd").read_text()
        if args.control_benchmark:
            control_benchmark(engine, native)
            return
        native, count = re.subn(r"(?m)^(#define[ \t]+DENSE_BUS_GROUPS[ \t]+)#0#[ \t]*$",
                                rf"\g<1>#{args.bus_groups}#", native)
        assert count == 1, "missing default dense bus group macro"
        if args.bus_groups:
            print(f"Native dense fixture with {args.bus_groups} bus group(s)", flush=True)
        cases = (
            ("Csound", (FIXTURES / "dense_baseline.csd").read_text(), False),
            ("spatial", native, True),
        )
        for label, source, _ in cases:
            for macro, value in DEFAULTS.items():
                assert re.search(rf"(?m)^#define\s+{macro}\s+#{value}#\s*$", source), (label, macro, value)
        fixture_parity(engine, cases)
        if args.benchmark:
            benchmark(engine, cases)


if __name__ == "__main__":
    main()
