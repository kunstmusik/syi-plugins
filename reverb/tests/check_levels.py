#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Measure complete stereo wet cues and check the example mixes for clipping."""
import argparse
from array import array
import math
import os
from pathlib import Path
import subprocess
import tempfile


def render(plugin, csound, directory, source, *options):
    path = directory / "compare.csd"
    path.write_text(source)
    audio = directory / "return.raw"
    env = dict(os.environ, CSOUND7RC="", OPCODE7DIR=str(directory),
               OPCODE7DIR64=str(directory), CS_USER_PLUGINDIR=str(directory))
    result = subprocess.run([csound, f"--opcode-lib={plugin}", "-m0", "-h", *options,
                             "--format=double", "-o", str(audio), str(path)],
                            env=env, cwd=directory, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True, timeout=60)
    if result.returncode:
        raise RuntimeError(result.stdout)
    return array("d", audio.read_bytes())


def check(plugin, csound, directory, example):
    source = example.read_text()
    wet = source.replace("iDry = .55", "iDry = 0")
    if wet == source:
        raise ValueError("Dry trim missing")
    data = render(plugin, csound, directory, wet)
    levels = []
    for line in source.splitlines():
        if not line.startswith("i1 "):
            continue
        event, label = line.split(";")
        _, start, duration, _, gain, *_ = event.split()
        if label.strip() == "dry":
            continue
        first = round(float(start) * 48000) * 2
        last = first + round(float(duration) * 48000) * 2
        cue = data[first:last]
        if len(cue) != last - first:
            raise ValueError("Truncated cue")
        energy = math.fsum(x*x for x in cue)
        level = 10 * math.log10(energy)
        if not math.isfinite(level):
            raise ValueError("Invalid return")
        levels.append(level)
        target_gain = float(gain) * 10**((levels[0] - level)/20)
        print(f"{label.strip():12s} {level:8.3f} dB   reference trim {target_gain:.6f}")

    mix = render(plugin, csound, directory, source)
    peak = max(map(abs, mix))
    spread = max(levels) - min(levels)
    print(f"{example.name}: wet spread {spread:.3f} dB, mix peak {peak:.4f}")
    if not 0 < peak < 1 or spread > .1:
        raise ValueError("Comparison levels outside tolerance")
    return levels


def check_tails(plugin, csound, directory, example):
    source = example.read_text()
    wet = source.replace("iDry = .55", "iDry = 0")
    paired = example.name in ("Spectral.csd", "Spring.csd")
    if paired:
        seconds, run, extra, count = 44, 6, 11, 7
    elif example.name == "TailCompare.csd":
        seconds, run, extra, count = 62, 6, 12, 10
    else:
        seconds, run, extra, count = 45, 5, 15, 7
    samples = 48000 * 2
    reference = 2 * samples
    normal = render(plugin, csound, directory, wet)
    if len(normal) != seconds * samples:
        raise ValueError("Unexpected default timeline")

    # Delay the stereo return only. The dry snap must still start on the beat.
    shifted = render(plugin, csound, directory, source, "--smacro:PREDELAY=500")
    if shifted[:reference] != normal[:reference]:
        raise ValueError("Dry reference changed")
    if shifted[reference:reference+samples//2] != array("d", (.55*x for x in normal[:samples//2])):
        raise ValueError("Direct signal moved")
    # After the reed stops, compare against the original return sample for sample.
    first = reference + 2*samples
    last = reference + run*samples
    if shifted[first+samples//2:last+samples//2] != normal[first:last]:
        raise ValueError("Incorrect wet pre-delay")
    del shifted

    long = render(plugin, csound, directory, wet, "--smacro:LONG=1", "--smacro:PREDELAY=80")
    expected = len(normal) + count*(extra*samples + round(.08*samples))
    if abs(len(long)-expected) > 64 or not 0 < max(map(abs, long)) < 1:
        raise ValueError("Invalid extended return or timeline")
    if paired or example.name == "TailCompare.csd":
        for audio, duration in ((normal, run), (long, run + extra + .08)):
            step = round(duration*samples)
            levels = []
            if paired:
                # Both files target half the dry stereo energy in either run.
                levels.append(10*math.log10(.5*math.fsum(x*x for x in audio[:reference])))
            for start in range(reference, len(audio), step):
                cue = audio[start:start+step]
                levels.append(10*math.log10(math.fsum(x*x for x in cue)))
                # Short and gated treatments can finish inside the original
                # cue. Check the first full-length variation in each pair.
                require_tail = not paired or start == reference + step
                if (duration > run and require_tail
                        and max(map(abs, cue[run*samples:])) < 1e-5):
                    raise ValueError("Missing long tail")
            if max(levels)-min(levels) > .1:
                raise ValueError(f"{example.name} wet levels differ")
    elif max(map(abs, long[last:last+samples])) < 1e-5:
        raise ValueError("Hall tail ends at original cue boundary")
    print(f"{example.name} pre-delay and long tail passed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plugin", type=Path)
    parser.add_argument("csound")
    args = parser.parse_args()
    examples = Path(__file__).resolve().parents[1] / "examples"
    with tempfile.TemporaryDirectory() as tmp:
        for name in ("ReverbCompare.csd", "Colors.csd", "SpaceAndMotion.csd",
                     "BDVN.csd", "BDVNWidth.csd"):
            check(args.plugin.resolve(), args.csound, Path(tmp), examples / name)

        # The paired hall scores also support switching between files at a cue.
        halls = []
        for name in ("LushHall.csd", "WanderHall.csd"):
            halls.extend(check(args.plugin.resolve(), args.csound, Path(tmp), examples / name))
        if max(halls) - min(halls) > .1:
            raise ValueError("Hall levels differ by more than 0.1 dB across files")
        for name in ("Spectral.csd", "Spring.csd"):
            check(args.plugin.resolve(), args.csound, Path(tmp), examples / name)
        for name in ("LushHall.csd", "WanderHall.csd", "TailCompare.csd",
                     "Spectral.csd", "Spring.csd"):
            check_tails(args.plugin.resolve(), args.csound, Path(tmp), examples / name)
