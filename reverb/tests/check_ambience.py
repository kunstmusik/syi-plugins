#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Exercise the wet-only plate, hall and bloom returns in Csound 7."""
import argparse
from functools import partial
from pathlib import Path
import tempfile

from check_dvn import RATE, energy, render


def check(audio):
    plate = "dplate aSend, .55, .3, .94, .8, .45"
    lush = "lushhall aSend, 0*aSend, 1.5, 1.15, .55, .38, 1.2, 1"
    wander = "wanderhall aSend, 0*aSend, 1.5, .4, 1.1, 1.8, .68, 160, 1"
    bloom = "bloomverb aSend, 0*aSend, 1.5, .24, .82, .3, .4"

    for call in (plate, lush, wander, bloom):
        ir = audio(call, frames=2*RATE)
        assert ir[0] == ir[1] == 0, call
        assert 0 < energy(ir) < 10, call
        assert energy(ir[-RATE:]) < .01 * energy(ir), call
        left, right = ir[::2], ir[1::2]
        assert energy(left) > 0 and energy(right) > 0, call
        assert energy(a-b for a, b in zip(left, right)) > .1 * energy(ir), call
        if call != plate:
            other = audio(call.replace("aSend, 0*aSend", "0*aSend, aSend"))
            assert energy(other) > 0 and other != ir[:len(other)], call

        # Fixed controls and seeded movement should be block independent.
        base = audio(call, block=1)
        assert base == ir[:len(base)], call
        for rate in (8000, 44100, 96000):
            wet = audio(call, rate=rate, frames=(rate//256)*128, block=128)
            assert wet[0] == wet[1] == 0 and 0 < energy(wet) < 10, call

        assert base == audio(call + ", 0"), call
        for mode in range(1, 5):
            colored = audio(f"{call}, {mode}")
            assert 0 < energy(colored) < energy(base), (call, mode)
            if mode in (1, 2):
                steps = 32768 if mode == 1 else 2048
                assert all(x*steps == round(x*steps) for x in colored), mode

    # Compare free decay after the input reflections have passed.
    for call in (lush, wander, bloom):
        short = audio(call, frames=RATE)
        long = audio(call.replace(", 1.5,", ", 6,"), frames=RATE)
        assert energy(long[-RATE//2:]) > 3 * energy(short[-RATE//2:]), call

    # Increasing damping should preferentially remove high-frequency energy.
    def brightness(ir):
        tail = ir[RATE//2:]
        return energy(x-y for x, y in zip(tail[2:], tail)) / energy(tail)

    for bright, dark in (
        (lush.replace(".55,", "1,"), lush.replace(".55,", ".05,")),
        (wander.replace(".4,", "0,"), wander.replace(".4,", "1,")),
    ):
        assert brightness(audio(dark, frames=RATE)) < brightness(audio(bright, frames=RATE))

    # A delayed concentration of energy should follow a longer buildup.
    slow = audio(bloom.replace("1.5, .24", "1.5, .6"), frames=RATE)
    fast = audio(bloom.replace("1.5, .24", "1.5, 0"), frames=RATE)
    assert energy(slow[:RATE//2]) < .2 * energy(fast[:RATE//2])
    assert energy(slow[RATE:]) > 2 * energy(fast[RATE:])

    rising = audio(wander.replace(".68, 160", "1, 300"), frames=RATE)
    falling = audio(wander.replace(".68, 160", "0, 300"), frames=RATE)
    compact = audio(wander.replace(".68, 160", "1, 0"), frames=RATE)
    early = RATE//4  # first 125 ms of interleaved audio
    assert energy(rising[:early]) < .25 * energy(falling[:early])
    assert energy(rising[:early]) < .25 * energy(compact[:early])
    assert energy(rising[2*early:]) > energy(falling[2*early:])

    for hall in (lush, wander):
        audio(hall[:-1] + ".39", reject="isize")
        audio(hall[:-1] + "2.01", reject="isize")

    # Traverse extreme controls during a tail and send a second impulse.
    ramp = "linseg:k(0, .15, 1, .15, 0)"
    for call in (
        f"dplate aSend, {ramp}, 1, 1, {ramp}, 1, 4*{ramp}",
        f"lushhall aSend, aSend, 60*{ramp}, 3, 1, 3, 5, .4, 4*{ramp}",
        f"wanderhall aSend, aSend, 60, {ramp}, 3, 5, {ramp}, 400*{ramp}, 2, 1",
        f"bloomverb aSend, aSend, 60, 4*{ramp}, {ramp}, 2, 1, 4*{ramp}",
    ):
        dynamic = audio(call, delay=7001, frames=RATE)
        assert 0 < max(map(abs, dynamic)) < 2, call


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plugin", type=Path)
    parser.add_argument("csound", nargs="?", default="csound")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="ambience-") as temp:
        check(partial(render, args.plugin.resolve(), args.csound, Path(temp)))
    print("All ambience checks passed.")


if __name__ == "__main__":
    main()
