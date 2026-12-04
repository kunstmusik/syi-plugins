#!/usr/bin/env python3
"""Compare the dense Csound and spatial fixtures and optionally benchmark both."""
import argparse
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


def render_audio(engine, source, native, label, threads):
    audio = engine.audio(source, native=native, threads=threads)
    assert len(audio) == FRAMES * len(CHANNELS), (label, threads, len(audio))
    for channel, name in enumerate(CHANNELS):
        samples = audio[channel::len(CHANNELS)]
        assert all(map(math.isfinite, samples)), (label, threads, name, "nonfinite samples")
        assert max(map(abs, samples)) > 0.001, (label, threads, name, "silent output")
    return audio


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
            audio[label, threads] = render_audio(engine, source, native, label, threads)
        failures.extend(compare_channels(audio[label, 1], audio[label, 4],
                                         f"{label} at 1 vs 4 threads", 1e-7, 1e-6))
    baseline, spatial = (case[0] for case in cases)
    for threads in THREADS:
        failures.extend(compare_channels(audio[baseline, threads], audio[spatial, threads],
                                         f"Csound vs spatial, threads={threads}", 2e-6, 5e-6))
    assert not failures, "\n".join(failures)


def benchmark(engine, cases):
    for threads in THREADS:
        print(f"Timing both scores with {threads} thread(s)", flush=True)
        measurements = {label: [] for label, _, _ in cases}
        for repeat in range(3):
            offset = repeat % len(cases)
            for label, source, native in cases[offset:] + cases[:offset]:
                measurements[label].append(timed_render(engine, source, native, threads=threads))
        print(f"Dense score, 48 kHz, ksmps=10, threads={threads}, median of 3 no-output renders")
        for label, runs in measurements.items():
            cpu, wall = (statistics.median(run[index] for run in runs) for index in (0, 1))
            rss = [run[2] for run in runs if run[2] is not None]
            memory = f"{statistics.median(rss):.1f} MiB" if rss else "unavailable on this platform"
            print(f"  {label:14} CPU {cpu:.3f} s   wall {wall:.3f} s   peak RSS {memory}", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plugin", type=Path)
    parser.add_argument("csound", nargs="?", default="csound")
    parser.add_argument("--benchmark", action="store_true", help="benchmark after checking sample parity")
    args = parser.parse_args()
    plugin = args.plugin.resolve()
    assert plugin.is_file(), plugin
    cases = (
        ("Csound", (FIXTURES / "dense_baseline.csd").read_text(), False),
        ("spatial", (FIXTURES / "dense.csd").read_text(), True),
    )
    for label, source, _ in cases:
        for macro, value in DEFAULTS.items():
            assert re.search(rf"(?m)^#define\s+{macro}\s+#{value}#\s*$", source), (label, macro, value)

    with tempfile.TemporaryDirectory(prefix="spatial-dense-") as temp:
        engine = Csound(args.csound, plugin, Path(temp))
        fixture_parity(engine, cases)
        if args.benchmark:
            benchmark(engine, cases)


if __name__ == "__main__":
    main()
