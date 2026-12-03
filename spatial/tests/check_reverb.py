#!/usr/bin/env python3
"""Compare the 22 wet taps, the corrected fixture projection and rectangular matrices."""
import argparse
import math
from pathlib import Path
import re
import tempfile

from check_spatial import Csound, FIXTURES, RATE, at, compare, csd, instrument, reverb_macro, udo, zak_output

TAPS = 22


def wet_impulse(engine, definition, native, rate, block, mod, duration, gain=0.7, cutoff=5000):
    args = f"aSend, {gain}, {mod}, {cutoff}"
    names = ", ".join(f"aT{i}" for i in range(TAPS))
    encode = (f"aWet[] spatial_global_reverb {args}\n  out aWet" if native else
              f"{names} Spatial_Global_Reverb_2_0 {args}\n  outc {names}")
    body = f"instr 1\n  aSend mpulse 1, 0\n  {encode}\nendin"
    return engine.audio(csd(body if native else definition + "\n" + body,
                            f"i1 0 {duration}", TAPS, block, rate=rate), native=native)


def arrivals(audio):
    return [next(i for i, value in enumerate(audio[c::TAPS]) if abs(value) > 1e-6)
            for c in range(TAPS)]


def impulse_metrics(audio, rate):
    # T20 extrapolated to RT60 from the Schroeder energy decay, plus the
    # fraction of energy above a one-pole 4 kHz crossover and each tap's energy.
    frames = [0.0] * (len(audio) // TAPS)
    per_tap = []
    high_energy = 0
    pole = math.exp(-2 * math.pi * 4000 / rate)
    for c in range(TAPS):
        energy = low = 0
        for i, x in enumerate(audio[c::TAPS]):
            low += (1 - pole) * (x - low)
            high_energy += (x - low) ** 2
            power = x*x
            frames[i] += power
            energy += power
        per_tap.append(energy)
    total = sum(per_tap)
    assert total > 0 and min(per_tap) > 0
    remaining = 0
    for i in reversed(range(len(frames))):
        remaining += frames[i]
        frames[i] = remaining
    t5, t25 = (next(i for i, e in enumerate(frames) if e <= total * 10**(-db/10))
               for db in (5, 25))
    return [3 * (t25 - t5) / rate, high_energy / total, *per_tap]


def wet_parity(engine, baseline):
    definition = udo(baseline, "Spatial_Global_Reverb_2_0")
    for rate, block, mod, seconds in ((44100, 1, 0, 0.15), (48000, 32, 0, 0.15),
                                      (44100, 64, 1, 0.4), (48000, 10, 1, 1.6)):
        ref, actual = (wet_impulse(engine, definition, native, rate, block, mod, seconds)
                       for native in (False, True))
        error = compare(ref, actual, TAPS, 2e-5, f"wet taps sr={rate}, mod={mod}")
        if mod == 0:
            assert arrivals(ref) == arrivals(actual)
            if rate == RATE:
                at_48k = arrivals(ref)
        if seconds == 1.6:
            ref_metrics, metrics = (impulse_metrics(stream, rate) for stream in (ref, actual))
            compare(ref_metrics, metrics, 1, 2e-5, "RT60, high-band energy and 22 tap energies")
            print(f"PASS 22 modulated taps, peak error {error:.3g}, RT60 {metrics[0]:.3f} s, "
                  f"high-band energy fraction {metrics[1]:.5f}", flush=True)
    old, fixed = (arrivals(wet_impulse(engine, definition, native, 96000, 32, 0, 0.075))
                  for native in (False, True))
    assert old[14:16] == [3613, 3613] and fixed[15] == 3617
    assert old[:15] + old[16:] == fixed[:15] + fixed[16:]
    for rate in (32000, 88200):
        delays = arrivals(wet_impulse(engine, definition, True, rate, 16, 0, 0.075))
        primes = {n for n in range(2, 2 * max(delays)) if all(n % d for d in range(2, math.isqrt(n) + 1))}
        for actual, base in zip(delays, at_48k):
            target = base * rate / RATE
            closest = min(primes, key=lambda n: (abs(n - target), n))
            assert actual == closest, (rate, base, closest, actual)
            primes.remove(closest)


def fixture_projection(engine, baseline, native):
    original = instrument(baseline, 30000)
    directions = "\n".join(re.findall(r"^i[AE]\d+[ \t]*=[ \t]*-?[\d.]+", original, re.M))
    macro = reverb_macro(baseline)
    # One impulse per input makes every column independently observable.
    signals = "\n".join(f"arev{i} mpulse 0.25, 0, {i}/1000" for i in range(1, TAPS + 1))
    input_array = "aWet[] init 22\n" + "\n".join(f"aWet[{i-1}] = arev{i}" for i in range(1, TAPS + 1))
    port = instrument(native, 30000).split("\n", 1)[1].split("#undef", 1)[0]
    port, changes = re.subn(r"^  aWet\[\] spatial_global_reverb [^\n]+",
                            input_array, port, flags=re.M)
    assert changes == 1
    # Isolating one reference macro per UDO instance gives each tap its own coefficients.
    point = "opcode RefPoint, 0, aii\narev1, iA1, iE1 xin\n$GLOBALREVERBENCODING(1)\nendop"
    for method in (1, 2):
        for order in range(4):
            channels = (order + 1)**2
            params = f"giorder init {order}\ngimethod init {method}\n"
            calls = "\n".join(f"RefPoint arev{i}, iA{i}, iE{i}" for i in range(1, TAPS + 1))
            ref_orc = (params + f"zakinit {channels}, 1\n{macro}\n{point}\ninstr 1\n"
                       f"{directions}\n{signals}\n{calls}\n{zak_output(channels)}\nendin")
            actual_orc = (params + f"gaRevSend[] init 1\ngaAmbi[] init {channels}\ninstr 1\n{signals}\n{port}\n"
                          "out gaAmbi\nclear gaAmbi\nendin")
            score = "i1 0 0.03"
            ref = engine.audio(csd(ref_orc, score, channels), native=False)
            actual = engine.audio(csd(actual_orc, score, channels))
            pulses = [n for n, w in enumerate(ref[0::channels]) if abs(w) > .01]
            assert len(pulses) == TAPS
            if order >= 1:
                x = 1 if method == 1 else 3
                z = 3 if method == 1 else 2
                assert actual[pulses[0] * channels + x] > .24  # first tap faces front
                assert actual[pulses[-2] * channels + z] > .24 and actual[pulses[-1] * channels + z] < -.24
            compare(ref, actual, channels, 2e-6, f"projection method={method}, order={order}")
    print("PASS 22 independent reverb directions, every channel, FuMa and ACN orders 0–3", flush=True)


def matrix_bus(engine):
    setup = """gaBus[] init 3
instr 1
  aMarker = 0.125
  gaBus[2] = aMarker
endin
instr 2, 3
  iM[][] init 2, 3
  iM[0][0] = 1
  iM[0][1] = -2
  iM[0][2] = 3
  iM[1][1] = 4
  iM[1][2] = 0.5
  aIn[] init 3
  aIn[0] = p4
  aIn[1] = p4 * 0.25
  aIn[2] = p4 * -0.5
  spatial_matrix_mix gaBus, aIn, iM
endin
instr 4
  out gaBus
  clear gaBus
endin"""
    score = f"i1 0 {at(40)}\ni2 {at(3)} {at(12)} 0.25\ni3 0 {at(19)} 0.5\ni4 0 {at(40)}"
    expected = []
    for i in range(40):
        x = .25 * (3 <= i < 15) + .5 * (i < 19)
        expected.extend((-x, .75*x, .125))
    for threads in (1, 4):
        compare(expected, engine.audio(csd(setup, score, 3, sample_accurate=True), threads=threads),
                3, 1e-7, f"rectangular matrix, {threads} threads")
    alias = """instr 1
  setksmps 2
  aBus[] init 2
  aBus[0] = 0.25
  aBus[1] = 0.5
  iM[][] init 2, 2
  iM[0][1] = 1
  iM[1][0] = 2
  spatial_matrix_mix aBus, aBus, iM
  out aBus
endin"""
    compare([.75, 1] * 40, engine.audio(csd(alias, f"i1 0 {at(40)}", 2)), 2, 1e-7,
            "aliased matrix input with local ksmps")
    hoa = """instr 1
  iAz[] fillarray 27, -131
  iEl[] fillarray 36, -15
  iM[][] spatial_ambix_matrix iAz, iEl, 7
  aIn[] init 2
  aOne = 0.25
  aTwo = -0.125
  aIn[0] = aOne
  aIn[1] = aTwo
  aField[] init 64
  aDirect[] init 64
  spatial_matrix_mix aField, aIn, iM
  spatial_ambix_enc_mix aDirect, aOne, 27, 36, 7
  spatial_ambix_enc_mix aDirect, aTwo, -131, -15, 7
  aField -= aDirect
  out aField
  clear aField
  clear aDirect
endin"""
    data = engine.audio(csd(hoa, f"i1 0 {at(40)}", 64))
    compare([0] * (40 * 64), data, 64, 1e-7, "seventh-order matrix and independent encoders")


def boundaries_and_errors(engine):
    # A separate consumer observes the entire output, including note boundaries and reuse.
    orc = """gaWet[] init 22
instr 1
  aSend mpulse p4, 0
  gaWet spatial_global_reverb aSend, 0.8, 1, 4000
endin
instr 2
  outch 1, gaWet[7], 2, gaWet[3]
  clear gaWet
endin"""
    score = f"i1 {at(3)} {at(2804)} 1\ni1 {at(3003)} {at(3992)} 0\ni2 0 {at(7000)}"
    ref, actual = (engine.audio(csd(orc, score, 2, block, sample_accurate=True)) for block in (1, 32))
    compare(ref, actual[:len(ref)], 2, 2e-6, "sample-accurate reverb")
    assert max(map(abs, actual)) > .01 and not any(actual[2*2807:])
    for args in ("1.1, 1, 4000", ".7, 1, 25000", ".7, 1, -10", ".7, sqrt(-1), 5000"):
        engine.run(csd(f"instr 1\naIn = 1\naWet[] spatial_global_reverb aIn, {args}\nendin",
                       "i1 0 .1"), ["-n"], error="invalid sample rate, feedback, modulation or cutoff")
    engine.run(csd("instr 1\naIn = 1\naWet[] spatial_global_reverb aIn, .8, 100, 1000\nendin",
                   "i1 0 .1"), ["-n"], error="modulation exceeds")
    prefix = "instr 1\naIn[] init 3\naBus[] init 2\niM[][] init "
    for shape, assignment, message in (("2, 2", "", "columns must match"),
                                       ("3, 3", "", "rows must fit"),
                                       ("2, 3", "iM[0][1] = sqrt(-1)", "gains must be finite")):
        engine.run(csd(prefix + f"{shape}\n{assignment}\nspatial_matrix_mix aBus, aIn, iM\nendin",
                       "i1 0 .1"), ["-n"], error=message)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plugin", type=Path)
    parser.add_argument("csound", nargs="?", default="csound")
    args = parser.parse_args()
    baseline = (FIXTURES / "baseline.csd").read_text()
    with tempfile.TemporaryDirectory(prefix="spatial-reverb-") as temp:
        engine = Csound(args.csound, args.plugin.resolve(), Path(temp))
        wet_parity(engine, baseline)
        fixture_projection(engine, baseline, (FIXTURES / "native.csd").read_text())
        matrix_bus(engine)
        boundaries_and_errors(engine)
    print("All spatial reverb checks passed.", flush=True)


if __name__ == "__main__":
    main()
