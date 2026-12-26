#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Measure interaural coherence in the native BDVN impulse responses."""
from functools import partial
import cmath
import math
from pathlib import Path
import sys
import tempfile

from check_dvn import LATENCY, RATE, close, energy, render


def coherence(ir, hz):
    """Welch magnitude-squared coherence using a 32 ms Hann, 50% overlap."""
    n = 1536
    weights = [(.5 - .5*math.cos(math.tau*i/n)) * cmath.exp(-1j*math.tau*hz*i/RATE)
               for i in range(n)]
    xy, xx, yy = 0j, 0., 0.
    for start in range(0, len(ir) - 2*n + 1, n):
        x = sum(w*v for w, v in zip(weights, ir[start:start+2*n:2]))
        y = sum(w*v for w, v in zip(weights, ir[start+1:start+2*n:2]))
        xy += x * y.conjugate()
        xx += abs(x)**2
        yy += abs(y)**2
    return abs(xy)**2 / (xx * yy)


def check(audio):
    call = "bdvnverb aSend, 2, 1, 2, 4000, 101, "
    for mode in (0, 1):
        def impulse(width, table=0):
            out = audio(f"{call}{width}, {mode}, {table}", frames=2*RATE+2400)
            assert max(map(abs, out[2*(LATENCY+2*RATE):])) < 1e-6
            ir = out[2*LATENCY:2*(LATENCY+2*RATE)]
            for ear in (ir[::2], ir[1::2]):
                assert math.isclose(energy(ear), .5, rel_tol=1e-5)
            return ir

        mono = impulse(0)
        close(mono[::2], mono[1::2])
        close(mono, impulse(10, 1))
        for width in (.4, 1.7, 6.7):
            ir = impulse(width)
            # Omit the two end regions with reflected pulses or tapering.
            center = ir[4800:-4800]
            bass, mid, high = [coherence(center, f) for f in (125, 500, 4000)]
            print(f"mode={mode} width={width} ms MSC={bass:.4f} {mid:.4f} {high:.4f}")
            assert high < .12
            if width == .4:
                assert bass > .95 and mid > .7
            elif width == 1.7:
                assert bass > .6 and mid < .12
            else:
                assert bass < .12 and mid < .12
        sweep = impulse(1.7, 5)
        assert coherence(sweep[:RATE], 4000) > .999
        assert coherence(sweep[-RATE:], 4000) < .2

        # Maximum displacement and shortest IR exercise boundary reflection,
        # partial FFT frames and the taper at both sample-rate extremes.
        for rate in (8000, 384000):
            tiny = audio(f"bdvnverb aSend, .02, 1, 2, 4000, 101, 10, {mode}", rate=rate)
            assert math.isclose(energy(tiny), 1, rel_tol=1e-5)
            assert max(map(abs, tiny[2*(LATENCY + rate//50):])) < 1e-6

    close(audio(call + "1"), audio(call + "1, 0, 0"))
    for args, error in [("-1", "width"), ("10.1", "width"), ("1, .5", "mode"),
                        ("1, 2", "mode"), ("1, 1, 3", "width table"),
                        ("1, 0, 99", "width table")]:
        audio(call + args, reject=error)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="bdvn-") as directory:
        check(partial(render, Path(sys.argv[1]).resolve(), sys.argv[2], Path(directory)))
