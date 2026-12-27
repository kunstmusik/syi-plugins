#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Measure spectral decay, width, gated releases and capture in Csound."""
import argparse
from functools import partial
import math
from pathlib import Path
import tempfile

from check_dvn import RATE, close, energy, render


def correlation(ir):
    l, r = ir[::2], ir[1::2]
    return sum(a*b for a, b in zip(l, r)) / math.sqrt(energy(l)*energy(r))


def check(audio):
    base = "spectralverb aSend, 1, 1, 1"
    ir = audio(base, frames=RATE)
    assert .85 < energy(ir) < 1.15
    assert abs(correlation(ir)) < .07
    assert ir == audio(base + ", 0, 0, 2048, 101", block=1, frames=RATE)
    assert ir != audio(base + ", 0, 0, 2048, 102", frames=RATE)
    assert .55 < correlation(audio("spectralverb aSend, 1, 1, .5")) < .75
    mono = audio("spectralverb aSend, 1, 1, 0")
    assert mono[::2] == mono[1::2]
    assert not any(audio(base + ", 1"))  # Nothing captured yet.

    for size in (512, 1024, 2048, 4096, 8192):
        for rate in (8000, 44100, 96000):
            out = audio(f"{base}, 0, 0, {size}", rate=rate, block=256)
            assert not any(out[:size//2])  # N/4 stereo frames of preroll.
            assert 0 < energy(out) < 2
    for param in ("513", "2048.5", "256", "16384"):
        audio(f"{base}, 0, 0, {param}", reject="ifftsize")
    for seed in ("-1", "1.5", "2147483648"):
        audio(f"{base}, 0, 0, 2048, {seed}", reject="iseed")

    # The same instance can start off a block boundary with a fresh ring,
    # deterministic phases and no overlap-add residue from the previous note.
    score = f"i1 0 [2901/{RATE}]\ni1 [3203/{RATE}] [4801/{RATE}]"
    restarted = audio(base, score=score)
    close(restarted[:5802], ir[:5802])
    assert not any(restarted[5802:6406])
    close(restarted[6406:16008], ir[:9602])
    assert not any(restarted[16008:])

    # After startup, a half-second separation should cost 30 dB at RT60=1.
    ratio = energy(ir[60000:84000]) / energy(ir[12000:36000])
    assert abs(10*math.log10(ratio) + 30) < .6
    dark = audio("spectralverb aSend, 1, .15, 1", frames=RATE)
    def brightness(wet):
        tail = wet[RATE//2:]
        return energy(x-y for x, y in zip(tail[2:], tail)) / energy(tail)
    assert brightness(dark) < .1 * brightness(ir)
    gated = audio(base + ", 0, .5")
    assert energy(gated) > 0 and not any(gated[-4096:])
    assert energy(audio("spectralverb aSend*.1, 1, 1, 1, 0, .5")) < .01*energy(gated)

    # Freeze rejects a second impulse completely, even after releasing.
    hold = "linseg:k(0, .125, 0, .001, 1, 1, 1, .001, 0, 3, 0)"
    frozen = audio(f"{base}, {hold}", frames=3*RATE)
    assert frozen == audio(f"{base}, {hold}", delay=23000, frames=3*RATE)
    assert energy(frozen[-RATE:]) < 1e-7 * energy(frozen[RATE:2*RATE])
    held = audio(f"{base}, linseg:k(0, .125, 0, .001, 1, 31, 1)", frames=31*RATE)
    start, end = held[2*RATE:4*RATE], held[-2*RATE:]
    assert energy(start) > 0 and start != end
    assert abs(10*math.log10(energy(end)/energy(start))) < .25

    sweep = "linseg:k(0, .2, 1, .3, 0)"
    out = audio(f"spectralverb aSend, 60*{sweep}, 1.5*{sweep}, {sweep}, 0, {sweep}",
                delay=18800, frames=RATE)
    assert 0 < max(map(abs, out)) < 1


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plugin", type=Path)
    parser.add_argument("csound")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="spectral-") as temp:
        check(partial(render, args.plugin.resolve(), args.csound, Path(temp)))
    print("Spectral checks passed.")
