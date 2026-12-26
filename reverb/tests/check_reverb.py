#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Render scatterverb impulses with Csound and check the wet stereo response."""
import argparse
from array import array
from functools import partial
import math
import os
from pathlib import Path
import subprocess
import tempfile


def render(plugin, csound, directory, controls="1, 1", rate=48000, block=32,
           right="aClick", score=None, reject=False, opcode="scatterverb", duration=1.2):
    source = directory / "check.csd"
    source.write_text(f"""<CsoundSynthesizer>
<CsOptions>
--sample-accurate
</CsOptions>
<CsInstruments>
sr = {rate}
ksmps = {block}
nchnls = 2
0dbfs = 1
gaLeft init 0
gaRight init 0
instr 1
  aClick mpulse 1, 0
  gaLeft, gaRight {opcode} aClick, {right}, {controls}
endin
instr 2
  out gaLeft, gaRight
  clear gaLeft, gaRight
endin
</CsInstruments>
<CsScore>
{score or f"i1 0 {duration}"}
i2 0 {duration}
e
</CsScore>
</CsoundSynthesizer>
""")
    raw = directory / "wet.raw"
    env = dict(os.environ, CSOUND7RC="", OPCODE7DIR=str(directory),
               OPCODE7DIR64=str(directory), CS_USER_PLUGINDIR=str(directory))
    result = subprocess.run([csound, f"--opcode-lib={plugin}", "-d", "-m0", "-h",
                             "--format=double", "-o", str(raw), str(source)],
                            cwd=directory, env=env, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True, timeout=30)
    if reject:
        assert result.returncode > 0 and "size" in result.stdout.lower(), result.stdout
        return
    assert result.returncode == 0, result.stdout
    audio = array("d", raw.read_bytes())
    assert len(audio) >= 2 * (int(duration * rate) - block) and all(map(math.isfinite, audio))
    return audio


def arrival(audio):
    return next(i // 2 for i, x in enumerate(audio) if abs(x) > 1e-8)


def decay(audio, rate):
    # Extrapolate the -5 to -35 dB interval of the integrated energy curve.
    energy = [l*l + r*r for l, r in zip(audio[::2], audio[1::2])]
    remaining = 0
    for i in reversed(range(len(energy))):
        remaining += energy[i]
        energy[i] = remaining
    start, end = (next(i for i, value in enumerate(energy)
                       if value <= remaining * 10**(-db/10)) for db in (5, 35))
    return 2 * (end - start) / rate


def band_decay(audio, rate, hz):
    # Q=2 bandpass. In interleaved stereo, two slots equal one sample.
    w = 2 * math.pi * hz / rate
    alpha, b = math.sin(w) / 4, 2 * math.cos(w)
    y = array("d", [0]) * len(audio)
    for i in range(4, len(audio)):
        y[i] = (alpha * (audio[i] - audio[i-4]) + b*y[i-2] -
                (1-alpha)*y[i-4]) / (1+alpha)
    return decay(y, rate)


def density(window):
    # Abel and Huang's normalized echo density using a rectangular window.
    mean = sum(window) / len(window)
    sigma = math.sqrt(sum((x - mean)**2 for x in window) / len(window))
    count = sum(abs(x - mean) > sigma for x in window)
    return count / (len(window) * math.erfc(1 / math.sqrt(2)))


def check(audio):
    for rate in (44100, 48000, 96000):
        flat = audio(rate=rate)
        first = arrival(flat)
        rt = decay(flat, rate)
        print(f"{rate} Hz, first arrival {first/rate*1000:.2f} ms, RT60 {rt:.3f} s")
        assert .007 < first / rate < .014
        assert .9 < rt < 1.1

    flat = audio()
    assert flat == audio("1, 1, 0, 1", block=1)
    damped = audio("1, .25")
    assert .8 < band_decay(damped, 48000, 250) < 1.1
    assert .2 < band_decay(damped, 48000, 15000) < .35
    left, right = flat[::2], flat[1::2]
    # The second 50 ms after arrival should already be diffuse.
    start = arrival(flat) + 2400
    for channel in (left, right):
        assert .85 < density(channel[start:start+2400]) < 1.15
    correlation = sum(l*r for l, r in zip(left, right)) / math.sqrt(
        sum(x*x for x in left) * sum(x*x for x in right))
    assert abs(correlation) < .3, correlation
    anti = audio(right="-aClick")
    assert anti != flat and all(any(anti[c::2]) for c in (0, 1))

    moving = audio("1, 1, 1")
    assert moving != flat and moving == audio("1, 1, 2")
    automated = audio("linseg:k(1, .1, 1, .01, .1), 1, line:k(0, 1.2, 1)")
    assert automated != flat and max(map(abs, automated)) < 1
    bright = audio(".1, 60, 0")
    assert max(abs(a-b) for a, b in zip(audio("0, 70, -1"), bright)) < 1e-6
    # Shortening the low band must not boost a very long high tail.
    assert sum(x*x for x in bright) < sum(x*x for x in flat)
    for size in (.25, 2):
        assert abs(arrival(audio(f"1, 1, 0, {size}")) - size * arrival(flat)) < 12
    for size in (.24, 2.01):
        audio(f"1, 1, 0, {size}", reject=True)

    # A full-length bus reader exposes stale output after a partial final block.
    score = "i1 [3/48000] [7002/48000]"
    partial = audio(score=score)
    assert partial == audio(block=1, score=score)
    assert arrival(partial) == 3 + arrival(flat) and not any(partial[2*7005:])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plugin", type=Path)
    parser.add_argument("csound", nargs="?", default="csound")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="scatterverb-") as temp:
        check(partial(render, args.plugin.resolve(), args.csound, Path(temp)))
    print("All scatterverb checks passed.")


if __name__ == "__main__":
    main()
