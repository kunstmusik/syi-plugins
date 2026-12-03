#!/usr/bin/env python3
"""Profile the fixture's two Doppler branches against bypass."""
import argparse
from pathlib import Path
import tempfile

from check_spatial import (FIXTURES, Csound, RATE, compare, csd, fixture_settings,
                           make_score_assets, time_renders)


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


def full_score(engine):
    make_score_assets(engine.directory)
    port = (FIXTURES / "native.csd").read_text()
    # Keep the same orchestra and UDO dispatch. Change only the two kernels.
    replacements = {
        "spatial_doppler aIn, kDistanceM, 0, 345, 6, iMaxHistory":
            "doppler aIn, kDistanceM, 0, 345, 6",
        "spatial_vdelayxw aIn, aDelay, 1, 1024": "vdelayxw aIn, aDelay, 1, 1024",
    }
    reference = port
    for native, builtin in replacements.items():
        assert reference.count(native) == 1, native
        reference = reference.replace(native, builtin)

    bypass = engine.audio(port)
    for mode, name in ((1, "smoothed linear"), (2, "1024-point sinc")):
        builtin, native = (fixture_settings(score, {"gidoppler": mode}) for score in (reference, port))
        ref_one = engine.audio(builtin)
        assert len(ref_one) == 2 * RATE * 16
        assert max(abs(a - b) for a, b in zip(ref_one, bypass)) > 1e-3, name
        for threads in (1, 4):
            label = f"full score, {name}, threads={threads}"
            ref = ref_one if threads == 1 else engine.audio(builtin, threads=threads)
            actual = engine.audio(native, threads=threads)
            error = compare(ref, actual, 2, 2e-8, label)
            compare(ref_one, actual, 2, 2e-8, f"{label}, against one-thread reference")
            print(f"PASS {label}, peak stereo error {error:.3g}", flush=True)
            time_renders(engine, {"Csound opcode": (builtin, True), "spatial opcode": (native, True)},
                         f"16-second full score with {name} Doppler", threads=threads, repeats=3)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("csound", nargs="?", default="csound")
    parser.add_argument("--full-score", metavar="PLUGIN", type=Path,
                        help="compare and time the full native fixture with a spatial plugin")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="spatial-doppler-") as tmp:
        if args.full_score:
            plugin = args.full_score.resolve()
            assert plugin.is_file(), plugin
            full_score(Csound(args.csound, plugin, Path(tmp)))
            return
        engine = Csound(args.csound, None, Path(tmp))
        pitch_check(engine)
        paths = [(36, 12), (12, 36)] * (VOICES // 2)
        cases = {name: (scene(algorithm, paths), False) for name, algorithm in MODES.items()}
        time_renders(engine, cases, f"Doppler render, {VOICES} moving sources, {DURATION} seconds")


if __name__ == "__main__":
    main()
