#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Check native DVN wet returns using sample-accurate Csound impulse renders."""
import argparse
from array import array
from functools import partial
import math
import os
from pathlib import Path
import subprocess
import tempfile


RATE = 48000
LATENCY = 256
FRAMES = 12288
CLASSIC = "dvnverb aSend, .125, 4000, .5, 101"
EXTENDED = "edvnverb aSend, .125, 1, 2, 4000, 101"
BINAURAL = "bdvnverb aSend, .125, 1, 2, 4000, 101, 1.7"


def render(plugin, csound, directory, call, block=32, score=None, delay=0,
           reject=None, rate=RATE, frames=FRAMES):
    source = directory / "check.csd"
    raw = directory / "wet.raw"
    duration = f"[{frames}/{rate}]"
    source.write_text(f"""<CsoundSynthesizer>
<CsOptions>
--sample-accurate
</CsOptions>
<CsInstruments>
sr = {rate}
ksmps = {block}
nchnls = 2
0dbfs = 1
giFlat ftgen 1, 0, 128, -7, 0, 128, 0
giOpen ftgen 2, 0, 128, -7, 1, 128, 1
giQuiet ftgen 3, 0, 128, -7, -20, 128, -20
giSwell ftgen 4, 0, 128, -7, -80, 32, -80, 64, 0, 32, 0
giBrighten ftgen 5, 0, -125, -7, 0, 40, 0, 45, 1, 40, 1
gaL init 0
gaR init 0
instr 1
  aSend mpulse 1, 0
  aNext mpulse {-.5 if delay else 0}, 0, {delay}/sr
  aSend += aNext
  gaL, gaR {call}
endin
instr 2
  out gaL, gaR
  clear gaL, gaR
endin
</CsInstruments>
<CsScore>
{score or f"i1 0 {duration}"}
i2 0 {duration}
e
</CsScore>
</CsoundSynthesizer>
""")
    env = dict(os.environ, CSOUND7RC="", OPCODE7DIR=str(directory),
               OPCODE7DIR64=str(directory), CS_USER_PLUGINDIR=str(directory))
    result = subprocess.run([csound, f"--opcode-lib={plugin}", "-d", "-m0", "-h",
                             "--format=double", "-o", str(raw), str(source)],
                            cwd=directory, env=env, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True, timeout=30)
    if reject:
        assert result.returncode > 0 and reject in result.stdout.lower(), result.stdout
        return
    assert result.returncode == 0, result.stdout
    audio = array("d", raw.read_bytes())
    assert len(audio) == 2 * frames and all(map(math.isfinite, audio))
    return audio


def energy(samples):
    return sum(x*x for x in samples)


def close(actual, expected):
    error = max(abs(a-b) for a, b in zip(actual, expected))
    assert error < 1e-6, error


def check(audio):
    # Selected samples of dvn-reverb's streaming UDO at 48 kHz:
    # dvn_reverb(mpulse:a(1, 0), 1, .5, 0, .5), after default dcblock2.
    ref = audio("dvnverb aSend, .9, 1950, .5, 101", frames=RATE)
    for c, samples in enumerate((
        [(263, .25733607346), (10020, -.01566730734), (24085, .00019844708)],
        [(273, .25982423468), (10046, .01569671155), (24254, .00020349690)],
    )):
        for n, value in samples:
            assert abs(ref[(LATENCY+n)*2+c] - value) < 1e-6

    for call in (CLASSIC, EXTENDED, BINAURAL, BINAURAL + ", 1"):
        impulse = audio(call)
        assert max(map(abs, impulse[:2*LATENCY])) < 1e-12
        left, right = impulse[::2], impulse[1::2]
        assert energy(left) > 0 and energy(right) > 0
        assert energy(a-b for a, b in zip(left, right)) > .1 * energy(impulse)
        assert impulse == audio(call, block=1)
        assert impulse != audio(call.replace("101", "102"))
        for rate in (44100, 96000):
            ir = audio(call, rate=rate, frames=24576, block=512)
            assert energy(ir) > 0 and max(map(abs, ir[-512:])) < 1e-6

        # Excite again one sample past the first partition boundary.
        delay = 257
        shifted = array("d", [0]) * (2*delay) + impulse[:-2*delay]
        close(audio(call, delay=delay), (a-.5*b for a, b in zip(impulse, shifted)))

        # Restart the instance three samples into a block and truncate mid-tail.
        start, length = 1027, 3002
        score = f"i1 0 [1001/{RATE}]\ni1 [{start}/{RATE}] [{length}/{RATE}]"
        expected = array("d", [0]) * len(impulse)
        expected[:2*1001] = impulse[:2*1001]
        expected[2*start:2*(start+length)] = impulse[:2*length]
        close(audio(call, score=score), expected)

        audio(call.replace(".125", "0"), reject="seconds")
        audio(call.replace("4000", "0"), reject="density")
        audio(call.replace("101", "-1"), reject="seed")

    flat = audio(EXTENDED)
    end = 2 * (LATENCY + RATE // 8)
    assert max(map(abs, flat[end:])) < 1e-6
    assert math.isclose(energy(flat), 1, rel_tol=1e-5)
    quiet = audio(EXTENDED.replace("1, 2", "3, 2"))
    close(quiet, (.1*x for x in flat))
    swell = audio(EXTENDED.replace("1, 2", "4, 2"))
    assert energy(swell[:end//4]) < .001 * energy(swell[3*end//4:end])

    def difference_energy(signal):
        return energy(x-y for x, y in zip(signal[2:], signal))

    dark = audio(EXTENDED.replace("1, 2", "1, 1"))
    assert difference_energy(dark) < .5 * difference_energy(flat)
    sweep = audio(EXTENDED.replace("1, 2", "1, 5"))[2*LATENCY:end]
    assert difference_energy(sweep[:3000]) < .1 * difference_energy(sweep[-3000:])
    for tables in ("99, 2", "1, 99", "2, 2", "1, 3"):
        audio(EXTENDED.replace("1, 2", tables), reject="table")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plugin", type=Path)
    parser.add_argument("csound", nargs="?", default="csound")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="dvn-") as temp:
        check(partial(render, args.plugin.resolve(), args.csound, Path(temp)))
    print("All DVN checks passed.")


if __name__ == "__main__":
    main()
