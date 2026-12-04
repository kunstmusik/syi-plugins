#!/usr/bin/env python3
"""Render the native fixture's legacy HRTFs and ear delays into GEN23 banks."""
import argparse
from array import array
import math
import os
from pathlib import Path
import re
import subprocess
import tempfile


FIXTURE = Path(__file__).resolve().parent / "fixtures" / "native.csd"
RATES = (44100, 48000, 96000)
SPEAKERS = {2: 12, 3: 8}


def bank_path(directory, rate, order):
    return Path(directory) / f"binaural-{rate}-order{order}.txt"


def legacy_routes(rate, order):
    source = FIXTURE.read_text()
    wrapper = re.search(rf"(?ms)^[ \t]*opcode Binaural_Decode_{order}(?:nd|rd)_order\b"
                        r".*?^[ \t]*endop\b", source)[0]
    routes = re.findall(r'(?m)^[ \t]*(\w+),[ \t]*(\w+)[ \t]+hrtfstat[ \t]+'
                        rf'\w+,[ \t]*([^,]+),[ \t]*([^,]+),[ \t]*"hrtf-{rate}-left\.dat"',
                        wrapper)
    delays = dict(re.findall(r"(?m)^[ \t]*(\w+)[ \t]+delay[ \t]+\1,[ \t]*([.\d]+)", wrapper))
    if len(routes) != SPEAKERS[order]:
        raise ValueError(f"Expected {SPEAKERS[order]} legacy HRTF routes for order {order} at {rate} Hz")
    return [(az.strip(), el.strip(), delays[left], delays[right]) for left, right, az, el in routes]


def prepare_bank(csound, rate, order, hrtf_dir, output):
    if rate not in RATES or order not in SPEAKERS:
        raise ValueError(f"Unsupported binaural sample rate or order: {rate}, {order}")
    hrtf_dir = Path(hrtf_dir).resolve()
    for ear in ("left", "right"):
        path = hrtf_dir / f"hrtf-{rate}-{ear}.dat"
        if not path.is_file():
            raise FileNotFoundError(path)
    routes = legacy_routes(rate, order)
    hop = 256 if rate == 96000 else 128
    taps = hop + max(math.floor(float(delay) * rate + 0.5)
                     for route in routes for delay in route[2:])
    frames = 3 * hop
    speakers = len(routes)
    channels = 2 * speakers
    orchestra = []
    for speaker, (az, el, left_delay, right_delay) in enumerate(routes):
        orchestra.extend((
            f'aL, aR hrtfstat aImpulse, {az}, {el}, "hrtf-{rate}-left.dat", "hrtf-{rate}-right.dat"',
            f'aL delay aL, {left_delay}',
            f'aR delay aR, {right_delay}',
            f'outch {speaker + 1}, aL, {speakers + speaker + 1}, aR',
        ))
    body = "\n".join(orchestra)
    source = f"""<CsoundSynthesizer>
<CsOptions>
</CsOptions>
<CsInstruments>
sr = {rate}
ksmps = 1
nchnls = {channels}
0dbfs = 1
instr 1
aImpulse mpulse 1, 0
{body}
endin
</CsInstruments>
<CsScore>
i 1 0 [{frames}/{rate}]
e
</CsScore>
</CsoundSynthesizer>
"""
    with tempfile.TemporaryDirectory(prefix="spatial-hrtf-") as temporary:
        fixture = Path(temporary) / "capture.csd"
        raw = Path(temporary) / "capture.raw"
        fixture.write_text(source)
        env = dict(os.environ, SADIR=str(hrtf_dir), CSOUND7RC="")
        result = subprocess.run([csound, "-d", "-m0", "-h", "--format=double", "-o", str(raw),
                                 str(fixture)], env=env, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, text=True, timeout=60)
        if result.returncode:
            raise RuntimeError(result.stdout)
        samples = array("d", raw.read_bytes())
    if len(samples) != frames * channels or not all(map(math.isfinite, samples)):
        raise ValueError(f"Invalid impulse capture for order {order} at {rate} Hz")
    lines = [f"{rate} {hop} {speakers} {taps}"]
    for channel in range(channels):
        response = samples[channel::channels]
        bank = response[hop:hop + taps]
        outside_bank = max(map(abs, response[:hop] + response[hop + taps:]))
        if max(map(abs, bank)) < 1e-6 or outside_bank > 1e-6:
            raise ValueError(f"Unexpected latency or impulse length on channel {channel + 1}")
        lines.append(" ".join(format(tap, ".17g") for tap in bank))
    Path(output).write_text("\n".join(lines) + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("hrtf_dir", type=Path, help="directory containing the Csound HRTF .dat files")
    parser.add_argument("output_dir", type=Path)
    parser.add_argument("--csound", default="csound")
    parser.add_argument("--rate", type=int, choices=RATES)
    args = parser.parse_args()
    args.output_dir.mkdir(parents=True, exist_ok=True)
    for rate in (args.rate,) if args.rate else RATES:
        for order in SPEAKERS:
            output = bank_path(args.output_dir, rate, order)
            prepare_bank(args.csound, rate, order, args.hrtf_dir, output)
            print(output)


if __name__ == "__main__":
    main()
