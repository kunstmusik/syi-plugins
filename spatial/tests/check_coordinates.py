#!/usr/bin/env python3
"""Verify the i-rate and k-rate Cartesian-to-AED conversions."""
import argparse
import math
from pathlib import Path
import re
import tempfile

from check_spatial import (
    Csound, FIXTURES, RATE, at, compare, csd, fixture_settings, instrument, make_score_assets, udo,
)

BLOCK = 10
TOLERANCE = 4e-7
OPCODE = "spatial_xyz2aed"


def boundaries():
    octants = [
        ((x, y, z), (azimuth, z * math.degrees(math.atan(1 / math.sqrt(2))), math.sqrt(3)))
        for x, y, azimuth in ((1, 1, 45), (-1, 1, 135), (-1, -1, 225), (1, -1, 315))
        for z in (1, -1)
    ]
    epsilon = 0.001
    near_pole = 1e-5
    return [
        ((0, 0, 0), (0, 0, 0)),
        ((1, 0, 0), (0, 0, 1)),
        ((-1, 0, 0), (180, 0, 1)),
        ((0, 1, 0), (90, 0, 1)),
        ((0, -1, 0), (270, 0, 1)),
        ((0, 0, 2), (0, 90, 2)),
        ((-0.0, -0.0, -2), (0, -90, 2)),
        *octants,
        ((1, -epsilon, 0), (360 - math.degrees(math.atan(epsilon)), 0, math.sqrt(1 + epsilon**2))),
        ((1, epsilon, 0), (math.degrees(math.atan(epsilon)), 0, math.sqrt(1 + epsilon**2))),
        # Rounding a negative, tiny azimuth up to a full turn still gives zero.
        ((1, -1e-20, 0), (0, 0, 1)),
        ((-2e-4, 1, 0), (90 + math.degrees(math.atan(2e-4)), 0, math.sqrt(1 + (2e-4)**2))),
        ((-near_pole, -near_pole, 1),
         (225, 90 - math.degrees(math.atan(math.sqrt(2) * near_pole)), math.sqrt(1 + 2 * near_pole**2))),
        # The distance is representable even when squaring a component fails.
        *[((s, -s, s), (315, math.degrees(math.atan(1 / math.sqrt(2))), s * math.sqrt(3)))
          for s in (1e-23, 1e20)],
    ]


def emit_outputs(rate, scale):
    return f"""aAz = {rate}Az / 360
aEl = {rate}El / 90
aDist = {rate}Dist / {scale}
aInRange = ({rate}Az >= 0 && {rate}Az < 360 ? 1 : 0)
outc aAz, aEl, aDist, aInRange"""


def render(engine, points, rates, opcode=OPCODE, definition=""):
    renders = []
    # Keep both huge and tiny distances observable in the same floating-point render.
    scales = [2 * max(map(abs, point)) if any(point) else 1 for point in points]
    for rate in rates:
        if rate == "i":
            body = f"""{definition}
instr 1
iAz, iEl, iDist {opcode} p4, p5, p6
{emit_outputs("i", "p7")}
endin"""
            score = "\n".join(
                f"i1 {at(index * BLOCK)} {at(BLOCK)} {x} {y} {z} {scale}"
                for index, ((x, y, z), scale) in enumerate(zip(points, scales))
            )
        else:
            vectors = [*zip(*points), scales]
            controls = "\n".join(
                f"k{axis}[] fillarray {', '.join(map(str, vector))}"
                for axis, vector in zip(("Xs", "Ys", "Zs", "Scales"), vectors)
            )
            body = f"""{definition}
instr 1
{controls}
kIndex = timeinstk() - 1
kAz, kEl, kDist {opcode} kXs[kIndex], kYs[kIndex], kZs[kIndex]
{emit_outputs("k", "kScales[kIndex]")}
endin"""
            score = f"i1 0 {at(BLOCK * len(points))}"
        renders.append(engine.audio(csd(body, score, 4, BLOCK), native=(opcode == OPCODE)))
    return renders, scales


def coordinate_parity(engine, baseline):
    points, bearings = zip(*boundaries())
    (at_init, changing), scales = render(engine, points, ("i", "k"))
    expected = [
        value for (azimuth, elevation, distance), scale in zip(bearings, scales)
        for _ in range(BLOCK)
        for value in (azimuth / 360, elevation / 90, distance / scale, 1)
    ]
    compare(expected, at_init, 4, TOLERANCE, "i-rate canonical XYZ to AED")
    compare(expected, changing, 4, TOLERANCE, "k-rate canonical XYZ to AED")
    compare(at_init, changing, 4, 0, "matching i-rate and k-rate outputs")

    # The legacy UDO offsets X near zero and uses 360 for +X. Compare its
    # off-axis results only, where the geometric conventions coincide.
    off_axis = [point for point in points if all(abs(axis) >= 0.01 for axis in point)
                and max(map(abs, point)) < 10]
    actual, _ = render(engine, off_axis, ("i", "k"))
    names = ("XYZ_Conversion_i_time", "XYZ_Conversion_k_time")
    peak = 0
    for index, (rate, name) in enumerate(zip(("i", "k"), names)):
        (reference,), _ = render(engine, off_axis, (rate,), name, udo(baseline, name))
        peak = max(peak, compare(reference, actual[index], 4, TOLERANCE, f"{rate}-rate legacy parity"))
    print(f"PASS i-rate and changing k-rate axes, poles, azimuth wrap, and scale, legacy error {peak:.3g}",
          flush=True)


def invalid_input(engine):
    for rate in ("i", "k"):
        for expression, reason in (("sqrt(-1)", "coordinates must be finite"),
                                   ("exp(1000)", "coordinates must be finite"),
                                   ("exp(709.5)", "distance exceeds the numeric range")):
            # On float builds the last argument can become infinite before
            # reaching the converter. Use a finite float near its own limit.
            if expression == "exp(709.5)":
                expression = "(exp(100) - exp(100) == 0 ? exp(709.5) : exp(88.5))"
            if rate == "k":
                value = f"(timeinstk() > 1 ? {expression} : 1)"
            else:
                value = expression
            body = f"""instr 1
{rate}Bad = {value}
{rate}Az, {rate}El, {rate}Dist {OPCODE} {rate}Bad, {rate}Bad, {rate}Bad
aOut = {rate}Dist
out aOut
endin"""
            engine.run(csd(body, "i1 0 0.01"), ["-m0", "-n"], error=reason)
    print("PASS nonfinite coordinates and out-of-range distances at both rates", flush=True)


def fixture_origin(engine):
    source = (FIXTURES / "native.csd").read_text()
    voice = instrument(source, 201)
    origin, count = re.subn(r"(?m)^([ik][XYZ]_centre)[^\n]*$", r"\1 = 0", voice)
    assert count == 6
    source = source.replace(voice, origin)
    source = fixture_settings(source, {"gidurprolong": 0, "gilocalrev": 0, "gimethod": 2})
    source = source.replace("[10.0 + 6]", "0.2")
    source, count = re.subn(r"(?m)^i101\t0.0\t10\t", "i201\t0.0\t0.1\t", source)
    assert count == 1
    make_score_assets(engine.directory)
    audio = engine.audio(source)
    assert len(audio) == 2 * RATE // 5 and all(map(math.isfinite, audio))
    assert all(max(map(abs, audio[channel::2])) > 0.01 for channel in (0, 1))
    print("PASS complex XYZ fixture source at the exact listener position", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plugin", type=Path)
    parser.add_argument("csound", nargs="?", default="csound")
    args = parser.parse_args()
    baseline = (FIXTURES / "baseline.csd").read_text()
    with tempfile.TemporaryDirectory(prefix="spatial-coordinates-") as temp:
        engine = Csound(args.csound, args.plugin.resolve(), Path(temp))
        coordinate_parity(engine, baseline)
        invalid_input(engine)
        fixture_origin(engine)


if __name__ == "__main__":
    main()
