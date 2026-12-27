#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Check the chirp, reflections and driver of springverb in Csound 7."""
import argparse
from cmath import exp
from functools import partial
from math import log10, pi
from pathlib import Path
import tempfile

from check_dvn import RATE, close, energy, render


def group_delay(left, rate, frequency, echo):
    # A 50 ms spring gives packets spaced about 100 ms apart.
    # Group delay is real(FFT[n*h]/FFT[h]) in samples for each packet.
    start = round((.045 + echo * .1) * rate)
    end = start + rate // 10
    phase = exp(-2j * pi * frequency / rate)
    spectrum = moment = 0j
    z = 1
    for i in range(start, end):
        value = left[i] * z
        spectrum += value
        moment += i * value
        z *= phase
    assert abs(spectrum) > .02, (rate, frequency, echo)
    return (moment / spectrum).real / rate


def check(audio):
    call = "springverb aSend, 2.1, .8, .2, 0"
    base = audio(call)
    assert base == audio(call + ", 35") == audio(call + ", 0", block=1)
    assert 0 < energy(base) < 1
    left, right = base[::2], base[1::2]
    assert energy(a-b for a, b in zip(left, right)) > .3 * energy(base)
    for bad in ("-1", "9.99", "100.1"):
        audio(f"{call}, {bad}", reject="itravelms")

    # Dispersion delays the upper midrange. The difference accumulates
    # each time the wave crosses the scattering sections again.
    for rate in (44100, 48000, 96000):
        def arrivals(dispersion):
            ir = audio(f"springverb aSend, 2.1, {dispersion}, .2, 0, 50",
                       rate=rate, frames=rate//2, block=1)
            assert not any(ir[:2*round(.05*rate)])
            left = ir[::2]
            return [(group_delay(left, rate, 450, e), group_delay(left, rate, 3050, e))
                    for e in range(3)]

        low, high = arrivals(0)[0]
        assert abs(high-low) < .002, (rate, low, high)
        echoes = arrivals(.8)
        assert .047 < echoes[0][0] < .053, (rate, echoes)
        gaps = [high-low for low, high in echoes]
        # Later packets contain both springs, so allow for interference.
        assert .006 < gaps[0] and min(gaps[1:]) > 1.3 * gaps[0], (rate, echoes)

    # At minimum travel the resonant bands can spend more time inside
    # the allpasses than the long lines. Both paths must follow kRT60.
    for dispersion in (0, 1):
        ir = audio(f"springverb aSend, 1, {dispersion}, 0, 0, 10", frames=2*RATE)
        tail_db = 10 * log10(energy(ir[2*RATE:]) / energy(ir[:2*RATE]))
        assert -62 < tail_db < -58, (dispersion, tail_db)

    def brightness(damping):
        ir = audio(f"springverb aSend, 2.1, .8, {damping}, 0", frames=RATE)
        tail = ir[RATE//2:]
        return energy(x-y for x, y in zip(tail[2:], tail)) / energy(tail)

    assert brightness(1) < .1 * brightness(0)

    # Two overlapping input impulses add exactly until the driver saturates.
    def combined(wet):
        return [0, 0] + [a-.5*b for a, b in zip(wet[2:], wet)]

    close(audio(call, delay=1), combined(base))
    driven = "springverb aSend, 2.1, .8, .2, 1"
    summed = combined(audio(driven))
    actual = audio(driven, delay=1)
    assert energy(a-b for a, b in zip(summed, actual)) > .01 * energy(summed)

    # A new note between block boundaries must start with empty delay lines.
    start, length = 4613, 4057
    score = f"i1 0 [3999/{RATE}]\ni1 [{start}/{RATE}] [{length}/{RATE}]"
    expected = [0] * len(base)
    expected[:2*3999] = base[:2*3999]
    expected[2*start:2*(start+length)] = base[:2*length]
    close(audio(call, score=score), expected)

    sweep = "linseg:k(0, .1, 1, .1, 0)"
    dynamic = audio(f"springverb aSend, 15*{sweep}, {sweep}, 1-{sweep}, {sweep}, 10",
                    delay=5003, frames=RATE)
    assert 0 < max(map(abs, dynamic)) < 1


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plugin", type=Path)
    parser.add_argument("csound", nargs="?", default="csound")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="spring-") as temp:
        check(partial(render, args.plugin.resolve(), args.csound, Path(temp)))
    print("All spring checks passed.")


if __name__ == "__main__":
    main()
