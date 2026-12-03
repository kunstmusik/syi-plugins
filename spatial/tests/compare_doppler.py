#!/usr/bin/env python3
"""Compare the fixture's Doppler algorithms and export matched listening clips."""
import argparse
from array import array
import math
from pathlib import Path
import random
from statistics import mean
import sys
import tempfile
import wave
from zipfile import ZipFile, ZIP_DEFLATED

from check_spatial import Csound, RATE, csd
from profile_doppler import MODES, SPEED


METHODS = ("doppler", "vdelayxw (1024 taps)")
PROBES = (250, 1000, 4000, 8000, 12000, 16000)
EMISSIONS = (0.45, 0.65, 0.85, 1.05, 1.25, 1.45)
PASS_SPEED = 24
PASS_OFFSET = 6
PASS_CENTER = 1.5
PASS = f"kDistance = sqrt({PASS_OFFSET}^2 + ({PASS_SPEED} * (timeinsts() - {PASS_CENTER}))^2)"


def render(engine, dry, trajectory, duration):
    effects = "\n  ".join(
        MODES[mode].replace("aResult", f"aOut{i}")
        for i, mode in enumerate(METHODS, 1)
    )
    orchestra = f"""instr 1
  {trajectory}
  {dry}
  {effects}
  outch 1, aOut1, 2, aOut2
endin"""
    stereo = engine.audio(csd(orchestra, f"i1 0 {duration}", 2), native=False)
    assert len(stereo) == round(duration * RATE) * 2
    assert all(map(math.isfinite, stereo))
    return stereo[0::2], stereo[1::2]


def db(value):
    return 20 * math.log10(max(value, 1e-15))


def fit_tone(samples, frequency):
    # Fit the analytic received frequency with a tapered least-squares window.
    window = samples[int(0.65 * RATE):int(1.35 * RATE)]
    n = len(window)
    weights = [0.5 - 0.5 * math.cos(2 * math.pi * i / (n - 1)) for i in range(n)]
    angle = 2 * math.pi * frequency / RATE
    cosines = [math.cos(i * angle) for i in range(n)]
    sines = [math.sin(i * angle) for i in range(n)]
    cc = sum(w * c*c for w, c in zip(weights, cosines))
    ss = sum(w * s*s for w, s in zip(weights, sines))
    cs = sum(w * c*s for w, c, s in zip(weights, cosines, sines))
    xc = sum(w * x*c for w, x, c in zip(weights, window, cosines))
    xs = sum(w * x*s for w, x, s in zip(weights, window, sines))
    determinant = cc * ss - cs*cs
    a = (ss * xc - cs * xs) / determinant
    b = (cc * xs - cs * xc) / determinant
    model = [a*c + b*s for c, s in zip(cosines, sines)]
    error = sum(w * (x-y)**2 for w, x, y in zip(weights, window, model))
    model_energy = sum(w * y*y for w, y in zip(weights, model))
    return math.hypot(a, b), db(math.sqrt(error / model_energy))


def tone_comparison(engine, report):
    report("Steady-tone response relative to 250 Hz, and non-carrier residual")
    report("Each cell shows gain in dB / residual in dBc.")
    report("| Input | Approach doppler | Approach reference | Recede doppler | Recede reference |")
    report("| ---: | ---: | ---: | ---: | ---: |")
    sweeps = []
    images = []
    for start, end in ((36, 12), (12, 36)):
        velocity = (end - start) / 2
        measurements = []
        for frequency in PROBES:
            signals = render(engine, f"aTone oscili 0.15, {frequency}",
                             f"kDistance line {start}, p3, {end}", 2)
            received = frequency / (1 + velocity / SPEED)
            measurements.append([fit_tone(signal, received) for signal in signals])
            if frequency == 8000:
                folded = RATE + (frequency - RATE) / (1 + velocity / SPEED)
                relative = [db(fit_tone(signal, folded)[0] / carrier[0])
                            for signal, carrier in zip(signals, measurements[-1])]
                images.append((folded, relative))
        sweeps.append(measurements)
    for i, frequency in enumerate(PROBES):
        cells = [f"{db(amplitude / sweep[0][mode][0]):+.2f} / {residual:.1f}"
                 for sweep in sweeps for mode, (amplitude, residual) in enumerate(sweep[i])]
        report(f"| {frequency} Hz | {' | '.join(cells)} |")
    report("")
    for direction, sweep in zip(("approach", "recede"), sweeps):
        levels = ", ".join(f"{name}: {db(value / 0.15):+.2f} dB"
                           for name, (value, _) in zip(METHODS, sweep[0]))
        report(f"Absolute 250 Hz gain, {direction}: {levels}.")
    for direction, (frequency, levels) in zip(("approach", "recede"), images):
        report(f"8 kHz probe folded image, {direction}, {frequency:.1f} Hz: "
               f"{levels[0]:.1f} dBc doppler, {levels[1]:.1f} dBc reference.")


def pulse_comparison(engine, report):
    # Each input pulse is exactly one sample. Use its emission-time distance as
    # a timing reference and reduce the peak measurements to a range.
    report("")
    report("Click peak offset from analytic arrival and pre-peak level")
    report("Pre-peak level is the maximum 1–10 ms before the peak, in dB relative to the peak.")
    report("| Motion | Path | Peak offset range (ms) | Loudest pre-peak sample (dB) |")
    report("| --- | --- | ---: | ---: |")
    trajectories = (
        ("approach", "kDistance line 36, p3, 12", 2, lambda t: 36 - 12*t),
        ("recede", "kDistance line 12, p3, 36", 2, lambda t: 12 + 12*t),
        ("smooth pass", PASS, 3, lambda t: math.hypot(PASS_OFFSET, PASS_SPEED*(t-PASS_CENTER))),
    )
    for name, trajectory, duration, distance in trajectories:
        emissions = (*EMISSIONS, 1.65, 1.85, 2.05, 2.25) if duration > 2 else EMISSIONS
        signals = "\n  ".join(f"aClick{i} mpulse 0.4, 0, {time}" for i, time in enumerate(emissions))
        dry = signals + "\n  aTone = " + " + ".join(f"aClick{i}" for i in range(len(emissions)))
        for mode, samples in zip(METHODS, render(engine, dry, trajectory, duration)):
            offsets, pre_peak = [], []
            for time in emissions:
                expected = RATE * (time + distance(time) / SPEED)
                radius = round(0.012 * RATE)
                peak = max(range(round(expected)-radius, round(expected)+radius),
                           key=lambda i: abs(samples[i]))
                amplitude = abs(samples[peak])
                assert amplitude > 0.05
                offsets.append(1000 * (peak - expected) / RATE)
                before = samples[peak - RATE // 100:peak - RATE // 1000]
                pre_peak.append(db(max(map(abs, before)) / amplitude))
            pre = f"{max(pre_peak):.1f}" if max(pre_peak) > -300 else "silent"
            report(f"| {name} | {mode} | {min(offsets):+.3f} to {max(offsets):+.3f} | {pre} |")


def reversal_comparison(engine, report):
    signals = render(engine, "aTone oscili 0.15, 1000", "kDistance linseg 36, 1, 12, 1, 36", 2)
    arrival = 1 + 12 / SPEED
    high, low = (1000 / (1 + velocity / SPEED) for velocity in (-24, 24))
    report("")
    report("Pitch reversal after an abrupt change from approaching to receding")
    report("| Path | 50% crossing after arrival (ms) | 10–90% transition (ms) |")
    report("| --- | ---: | ---: |")
    for mode, samples in zip(METHODS, signals):
        crossings = [i - a / (b-a) for i, (a, b) in enumerate(zip(samples, samples[1:]))
                     if a < 0 <= b]
        estimates = [((a+b) / (2*RATE), RATE / (b-a)) for a, b in zip(crossings, crossings[1:])]
        times = []
        for fraction in (0.1, 0.5, 0.9):
            wanted = high + fraction * (low-high)
            for (a, fa), (b, fb) in zip(estimates, estimates[1:]):
                if arrival - 0.01 <= a and fa > wanted >= fb:
                    times.append(a + (b-a) * (wanted-fa) / (fb-fa))
                    break
        assert len(times) == 3, (mode, times)
        report(f"| {mode} | {1000 * (times[1]-arrival):+.2f} | {1000 * (times[2]-times[0]):.2f} |")


PLUCKS = """iNotes[] fillarray 196, 261.6256, 293.6648, 392, 329.6276
  kBeats = timeinsts() * 4
  kPitch = iNotes[int(kBeats) % lenarray(iNotes)]
  kNote = exp(-5 * frac(kBeats))
  aNote interp kNote
  aSource vco2 0.26, kPitch
  aBody butterlp aSource, 4800
  aFade linseg 0, 0.07, 1, p3 - 0.33, 1, 0.14, 0, 0.12, 0
  aTone = aBody * aNote * aFade"""

BRIGHT = """aTick mpulse 0.6, 0.17, 0.13
  aMetal reson aTick, 8700, 2200, 1
  aBody reson aTick, 1650, 290, 1
  aToneOsc oscili 0.07, 760
  aNoise rand 0.220, 0.125
  aAir butterhp aNoise, 6000
  kGate = exp(-6 * frac(timeinsts() / 0.17))
  aGate interp kGate
  aFade linseg 0, 0.07, 1, p3 - 0.33, 1, 0.14, 0, 0.12, 0
  aTone = (aMetal * 0.10 + aBody * 0.35 + (aAir + aToneOsc) * aGate) * aFade"""


def write_audio(path, samples, gain):
    pcm = array("h", (round(gain * x * 32767) for x in samples))
    if sys.byteorder != "little":
        pcm.byteswap()
    with wave.open(str(path), "wb") as stream:
        stream.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        stream.writeframes(pcm.tobytes())


def audition(engine, folder, report):
    folder.mkdir(parents=True, exist_ok=True)
    files = []
    key = []
    rng = random.Random(7001)
    for name, dry, trajectory in (("pluck", PLUCKS, "kDistance line 48, p3, 12"),
                                  ("bright-pass", BRIGHT, PASS)):
        signals = render(engine, dry, trajectory, 3)
        if name == "pluck":
            impulses = render(engine, "aTone mpulse 0.4, 0, 1.05", trajectory, 3)
            peaks = [max(range(len(x)), key=lambda i: abs(x[i])) for x in impulses]
            shifts = [max(peaks) - peak for peak in peaks]
            signals = tuple(array("d", [0]) * shift + x[:len(x)-shift]
                            for shift, x in zip(shifts, signals))
            report(f"pluck: one fixed arrival alignment ({abs(peaks[0] - peaks[1])} samples).")
        rms = [math.sqrt(mean(x*x for x in signal[RATE//4:RATE*11//4])) for signal in signals]
        gains = [rms[0] / value for value in rms]
        peak = max(max(map(abs, signal)) * gain for signal, gain in zip(signals, gains))
        headroom = 0.85 / peak
        order = list(range(len(METHODS)))
        rng.shuffle(order)
        for label, i in zip(("A", "B"), order):
            path = folder / f"{name}-{label}.wav"
            write_audio(path, signals[i], gains[i] * headroom)
            files.append(path)
            key.append(f"{path.name}: {METHODS[i]}")
        report(f"{name}: reference RMS adjusted by {db(gains[1]):+.2f} dB for audition.")
    instructions = folder / "listening-notes.txt"
    instructions.write_text(
        "Compare A and B for each source with the same playback level.\n"
        "Pluck is a 48-to-12 m approach over 3 s. Bright-pass is a 24 m/s pass\n"
        "at 6 m closest distance. Both pairs use one RMS gain per clip. The\n"
        "pluck pair is aligned once by arrival time, and the bright pass\n"
        "preserves the full timing differences. Use the key after listening.\n"
    )
    key_file = folder / "key.txt"
    key_file.write_text("\n".join(key) + "\n")
    return [*files, instructions, key_file]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("csound", nargs="?", default="csound")
    parser.add_argument("--output", type=Path, help="write A/B clips and a measurements report here")
    args = parser.parse_args()
    lines = []

    def report(line):
        lines.append(line)
        print(line, flush=True)

    with tempfile.TemporaryDirectory(prefix="spatial-doppler-quality-") as tmp:
        engine = Csound(args.csound, None, Path(tmp))
        report("48 kHz, ksmps=10, one performance thread. Mode 1 uses 6 Hz smoothing.")
        tone_comparison(engine, report)
        pulse_comparison(engine, report)
        reversal_comparison(engine, report)
        if args.output:
            report("")
            files = audition(engine, args.output, report)
            measures = args.output / "measurements.txt"
            measures.write_text("\n".join(lines) + "\n")
            with ZipFile(args.output / "doppler-listening.zip", "w", ZIP_DEFLATED) as archive:
                for path in [*files, measures]:
                    archive.write(path, path.name)


if __name__ == "__main__":
    main()
