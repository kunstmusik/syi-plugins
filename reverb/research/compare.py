#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Compare wet, dual-mono impulse responses in the same Csound installation."""
import argparse
import math
from pathlib import Path
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tests"))
from check_dvn import render
from check_reverb import arrival, band_decay, decay, density

RATE = 48000


def report(name, audio):
    first = arrival(audio)
    l, r = audio[::2], audio[1::2]
    corr = sum(x*y for x, y in zip(l, r)) / math.sqrt(
        sum(x*x for x in l) * sum(y*y for y in r))
    width = RATE // 20
    windows = []
    for ms in (0, 50, 150, 300):
        i = first + ms * RATE // 1000
        windows.append((density(l[i:i+width]) + density(r[i:i+width])) / 2)
    values = " ".join(f"{x:6.3f}" for x in windows)
    low, high = (band_decay(audio, RATE, f) for f in (250, 15000))
    print(f"{name:32} {1000*first/RATE:6.2f} {decay(audio, RATE):6.3f} "
          f"{low:6.3f} {high:6.3f} {corr:7.3f} {values}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plugin", type=Path)
    parser.add_argument("csound", nargs="?", default="csound")
    args = parser.parse_args()
    print("Opcode and controls              ms wet  RT60s  250Hz  15kHz     L/R   +0ms  +50ms +150ms +300ms")
    with tempfile.TemporaryDirectory() as temp:
        for name, call in (
            ("reverbsc .8, 12000", "reverbsc aSend, aSend, .8, 12000"),
            ("scatterverb 2.6, 1.3, .5", "scatterverb aSend, aSend, 2.6, 1.3, .5"),
            ("scatterverb 1.9, 1.9, 0", "scatterverb aSend, aSend, 1.9, 1.9, 0"),
            # Same settings as the five-second wet cues in ReverbCompare.csd.
            ("scatterverb 3, 1.7, .45", "scatterverb aSend, aSend, 3, 1.7, .45"),
            ("dplate", "dplate aSend, .68, .3, .98, .75, .32"),
            ("lushhall", "lushhall aSend, aSend, 3, 1.1, .62, .34, .6, 1"),
            ("wanderhall", "wanderhall aSend, aSend, 3, .4, .38, .72, .42, 145, 1"),
            ("bloomverb", "bloomverb aSend, aSend, 3, .39, .78, .17, .45, 0"),
        ):
            audio = render(args.plugin.resolve(), args.csound, Path(temp), call,
                           rate=RATE, frames=5*RATE)
            report(name, audio)


if __name__ == "__main__":
    main()
