#!/usr/bin/env python3
"""Compare the native Doppler paths to the built-in Csound opcodes."""
import argparse
from pathlib import Path
import subprocess
import tempfile

from check_spatial import Csound, compare, csd


def parity(engine, orchestra, score, rate, block, label, tolerance, *,
           sample_accurate=False, channels=2):
    audio = engine.audio(csd(orchestra, score, channels, block,
                             sample_accurate=sample_accurate, rate=rate))
    reference = audio[::channels]
    assert max(map(abs, reference)) > 0.01, label
    return max(compare(reference, audio[channel::channels], 1, tolerance, label)
               for channel in range(1, channels))


def linear_parity(engine, tolerance):
    moving = """kSource linseg 5, 0.08, -2, 0.06, 1, p3 - 0.14, 3
  kMic linseg 0.5, 0.10, -0.3, p3 - 0.10, 0.8"""
    fixed = "kSource init p4\n  kMic init p5"
    peak = 0
    for rate, block, offset, duration, position, speed, cutoff, source, mic in (
        (48000, 1, 0, 0.21, moving, 345, 6, 0, 0),
        (44100, 7, 3, 0.22, moving, 343, 13, 0, 0),
        (96000, 32, 9, 0.23, moving, 345, 0, 0, 0),
        (48000, 10, 0, 0.06, fixed, 345, 6, 0, 0),
        (48000, 32, 13, 0.057, fixed, 345, 6, -0.051, 0.02),
        (48000, 10, 0, 0.19, moving, -1, -1, 0, 0),
    ):
        orchestra = f"""instr 1
  aLo oscili 0.17, 743
  aHi oscili 0.06, 11051
  aInput = aLo + aHi
  {position}
  aRef doppler aInput, kSource, kMic, {speed}, {cutoff}
  aOut = aInput
  aOut spatial_doppler aOut, kSource, kMic, {speed}, {cutoff}, 0.06
  outs aRef, aOut
endin"""
        score = f"i1 [{offset}/{rate}] {duration} {source} {mic}"
        label = f"doppler parity at {rate} Hz, ksmps={block}, offset={offset}"
        peak = max(peak, parity(engine, orchestra, score, rate, block, label, tolerance,
                                sample_accurate=bool(offset)))
    print(f"PASS bounded, in-place doppler with static and moving positions, peak error {peak:.3g}", flush=True)


def sinc_parity(engine, tolerance):
    # Delays are in samples until the final division. Cross the cursor and
    # ring boundaries, including the close positions where a sinc tap wraps.
    moving = """aSamples linseg -0.37, p3 * 0.2, 1.25, p3 * 0.3, 601.3, \
p3 * 0.22, -0.75, p3 * 0.28, 2131.7
  aDelay = aSamples / sr"""
    fixed = "aDelay = p4 / sr"
    peak = 0
    for rate, block, offset, duration, width, length, delay, samples in (
        (48000, 10, 3, 0.193, 1024, 1536, moving, 0),
        (44100, 7, 0, 0.12, 1024, 1025, fixed, 1023.715),
        (96000, 32, 11, 0.067, 1024, 1032, fixed, 5.000000008),
        (48000, 1, 0, 0.012, 1024, 496, fixed, 4.999999988),
        (48000, 10, 0, 0.03, 1024, 700, fixed, 20),
        (48000, 16, 5, 0.12, 63, 2000, moving, 0),
        (48000, 10, 0, 0.022, 0, 0, fixed, -0.4),
    ):
        # A quarter-sample cushion keeps the intended ring length after
        # floating-point conversion of seconds back to integer samples.
        maximum = f"({length + 0.25}/{rate})" if length else "0"
        orchestra = f"""instr 1
  aLow oscili 0.2, 731
  aHigh oscili 0.04, 17351
  aInput = aLow + aHigh
  {delay}
  aRef vdelayxw aInput, aDelay, {maximum}, {width}
  aOut = aInput
  aOut spatial_vdelayxw aOut, aDelay, {maximum}, {width}
  aDelayOut = aDelay
  aDelayOut spatial_vdelayxw aInput, aDelayOut, {maximum}, {width}
  outc aRef, aOut, aDelayOut
endin"""
        score = f"i1 [{offset}/{rate}] {duration} {samples}"
        label = f"vdelayxw parity with width={width}, {rate} Hz, ring={length}"
        peak = max(peak, parity(engine, orchestra, score, rate, block, label, tolerance,
                                sample_accurate=bool(offset), channels=3))
    print(f"PASS fractional, wrapped, and in-place vdelayxw, peak error {peak:.3g}", flush=True)


def sinc_reinit(engine, tolerance):
    orchestra = """instr 1
  aInput oscili 0.25, 319
  aDelay = 0.015002
  kRetain init 0
  aContinuous vdelayxw aInput, aDelay, 0.051, 1024
  if timeinstk() == 80 then
    reinit delay
  endif
delay:
  iRetain = i(kRetain)
  iWidth = iRetain == 0 ? 1024 : 4
  aOut spatial_vdelayxw aInput, aDelay, 0.051, iWidth, iRetain
  rireturn
  kRetain = 1
  outs aContinuous, aOut
endin"""
    rate, block = 48000, 10
    peak = parity(engine, orchestra, "i1 0 0.06", rate, block,
                  "vdelayxw retained delay history", tolerance)
    print(f"PASS vdelayxw preserves delay history on requested reinit, peak error {peak:.3g}", flush=True)


def guard_checks(engine):
    for opcode, arguments, error in (
        ("spatial_doppler", "aInput, 0, 0, 0, 6, 0.06", "speed of sound must be positive and finite"),
        ("spatial_doppler", "aInput, 0, 0, 345, -2, 0.06", "filter cutoff must be nonnegative and finite"),
        ("spatial_doppler", "aInput, 0, 0, 345, 6, 0", "history duration must be positive and finite"),
        ("spatial_doppler", "aInput, 0, 0, 345, 6, 1e30", "history duration exceeds the sample index range"),
        ("spatial_doppler", "aInput, 10, 0, 345, 6, 0.005", "history capacity exceeded"),
        ("spatial_doppler", "aInput, 0, kBad, 345, 6, 0.06", "source and microphone positions must be finite"),
        ("spatial_vdelayxw", "aInput, aDelay, -1, 1024", "maximum delay must be finite and nonnegative"),
        ("spatial_vdelayxw", "aInput, aDelay, 1e30, 1024", "maximum delay exceeds the sample range"),
        ("spatial_vdelayxw", "aInput, aDelay, 0.1, sqrt(-1)", "window size must be finite"),
        ("spatial_vdelayxw", "aInput, aDelay, 0.1, 1024, 1", "skip initialization requires an existing delay buffer"),
        ("spatial_vdelayxw", "aInput, aBad, 0.1, 1024", "delay time must be finite"),
    ):
        orchestra = f"""instr 1
  aInput oscili 0.1, 600
  aDelay = 0.001
  iBad = sqrt(-1)
  kBad = iBad
  aBad = iBad
  aOut {opcode} {arguments}
  out aOut
endin"""
        engine.run(csd(orchestra, "i1 0 0.045"), ["-m0", "-n"], error=error)
    print("PASS bounded Doppler history and invalid delay configurations", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plugin", type=Path)
    parser.add_argument("csound", nargs="?", default="csound")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="spatial-doppler-parity-") as temp:
        engine = Csound(args.csound, args.plugin.resolve(), Path(temp))
        version = subprocess.check_output([engine.executable, "--version"], stderr=subprocess.STDOUT,
                                          text=True, env=engine.env)
        tolerance = 2e-9 if "double samples" in version else 2e-7
        linear_parity(engine, tolerance)
        sinc_parity(engine, tolerance)
        sinc_reinit(engine, tolerance)
        guard_checks(engine)


if __name__ == "__main__":
    main()
