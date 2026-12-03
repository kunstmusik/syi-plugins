#!/usr/bin/env python3
"""Profile the fixture's two Doppler branches against bypass."""
import argparse
from pathlib import Path
import tempfile

from check_spatial import Csound, RATE, csd, time_renders


DURATION = 2
FREQUENCY = 1000
SPEED = 345
VOICES = 24
MODES = {
    "bypass": "aResult = aTone",
    "doppler": f"aResult doppler aTone, kDistance, 0, {SPEED}, 6",
    "vdelayxw (1024 taps)": """aDelay interp kDistance * 0.002898551, 0, 1
  aResult vdelayxw aTone, aDelay, 1, 1024""",
}


def scene(algorithm, paths):
    orchestra = f"""instr 1
  aTone oscili 0.02, {FREQUENCY}
  kDistance line p4, p3, p5
  {algorithm}
  out aResult
endin"""
    return csd(orchestra, "\n".join(f"i1 0 {DURATION} {start} {end}" for start, end in paths))


def steady_pitch(audio):
    # Discard the start of the delay and smoothing, and the last part of the note.
    window = audio[int(0.65 * RATE):int(1.35 * RATE)]
    crossings = [i - a / (b - a) for i, (a, b) in enumerate(zip(window, window[1:]))
                 if a < 0 <= b]
    assert len(crossings) > 100 and max(map(abs, window)) > 0.005
    return RATE * (len(crossings) - 1) / (crossings[-1] - crossings[0])


def pitch_check(engine):
    print("Steady pitch for a 1 kHz source travelling at 12 m/s", flush=True)
    for name, algorithm in MODES.items():
        frequencies = []
        for start, end in ((36, 12), (12, 36)):
            velocity = (end - start) / DURATION
            expected = FREQUENCY if name == "bypass" else FREQUENCY / (1 + velocity / SPEED)
            audio = engine.audio(scene(algorithm, [(start, end)]), native=False)
            assert len(audio) == DURATION * RATE
            pitch = steady_pitch(audio)
            assert abs(pitch - expected) < 1, (name, start, end, pitch, expected)
            frequencies.append(pitch)
        print(f"  {name:22} approach {frequencies[0]:.2f} Hz, recede {frequencies[1]:.2f} Hz",
              flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("csound", nargs="?", default="csound")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="spatial-doppler-") as tmp:
        engine = Csound(args.csound, None, Path(tmp))
        pitch_check(engine)
        paths = [(36, 12), (12, 36)] * (VOICES // 2)
        cases = {name: (scene(algorithm, paths), False) for name, algorithm in MODES.items()}
        time_renders(engine, cases, f"Doppler render, {VOICES} moving sources, {DURATION} seconds")


if __name__ == "__main__":
    main()
