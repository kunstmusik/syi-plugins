#!/usr/bin/env python3
"""Compare the native distance filter with butterlp followed by balance2."""
import argparse
from pathlib import Path
import subprocess
import tempfile

from check_spatial import Csound, compare, csd


def parity(engine, tolerance, extreme):
    sweep = """kCutoff linseg 17500, p3 * .3, 180, p3 * .2, -30, \
                       p3 * .2, -30, p3 * .3, 11000"""
    tiny_cutoff = 1e-54 if extreme > 1e100 else 1e-13
    cases = (
        (48000, 1, 0, 4321, "kCutoff init 4100", 1),
        (48000, 10, 3, 6001, sweep, 1),
        (44100, 32, 11, 5013, sweep, 1),
        (48000, 32, 0, 933, "kCutoff init 24009", 1),
        (96000, 7, 5, 601, "kCutoff init 0", 1),
        (48000, 10, 0, 211, f"kCutoff init {tiny_cutoff}", 1),
        (48000, 10, 0, 5231, "kCutoff init 2100", extreme),
        (48000, 10, 0, 5231, "kCutoff init 2100", 1 / extreme),
    )
    peak = 0
    for rate, block, offset, length, cutoff, scale in cases:
        orchestra = f"""instr 1
  aLow oscili 0.27, 711
  aHigh oscili 0.05, 9011
  aGate linseg 1, p3 * .15, 1, p3 * .05, 0, p3 * .35, 0, p3 * .05, 1, p3 * .4, 1
  aInput = (aLow + aHigh) * aGate * p4
  {cutoff}
  aWet butterlp aInput, kCutoff
  aRef balance2 aWet, aInput
  aNative spatial_distance_filter aInput, kCutoff
  aInPlace = aInput
  aInPlace spatial_distance_filter aInPlace, kCutoff
  outc aRef * p5, aNative * p5, aInPlace * p5
endin"""
        score = f"i1 [{offset}/{rate}] [{length}/{rate}] {scale} {1 / scale}"
        audio = engine.audio(csd(orchestra, score, 3, block, sample_accurate=True, rate=rate))
        reference = audio[::3]
        label = f"{rate} Hz, ksmps={block}, gain={scale:g}, cutoff={cutoff.split()[-1]}"
        if cutoff == "kCutoff init 0":
            assert all(value == 0 for value in reference), label
        else:
            assert max(map(abs, reference)) > 0.01, label
        if offset:
            compare([0] * (offset * 3), audio[:offset * 3], 3, 0, label)
        for channel in (1, 2):
            peak = max(peak, compare(reference, audio[channel::3], 1, tolerance, label))
    print(f"PASS distance filter parity across silence, partial blocks, aliasing and level extremes. "
          f"Peak error {peak:.3g}")


def invalid_cutoff(engine):
    orchestra = """instr 1
  aInput oscili 0.1, 700
  kCutoff = sqrt(-1)
  aOut spatial_distance_filter aInput, kCutoff
  out aOut
endin"""
    engine.run(csd(orchestra, "i1 0 0.01"), ["-m0", "-n"], error="cutoff must be finite")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plugin", type=Path)
    parser.add_argument("csound", nargs="?", default="csound")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="spatial-distance-parity-") as temp:
        engine = Csound(args.csound, args.plugin.resolve(), Path(temp))
        version = subprocess.check_output([engine.executable, "--version"], stderr=subprocess.STDOUT,
                                          text=True, env=engine.env)
        if "double samples" in version:
            parity(engine, 2e-9, 1e190)
        else:
            parity(engine, 5e-5, 1e24)
        invalid_cutoff(engine)


if __name__ == "__main__":
    main()
