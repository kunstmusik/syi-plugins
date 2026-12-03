#!/usr/bin/env python3
"""Check array DC blocking and peak metering against scalar Csound."""
import argparse
from pathlib import Path
import subprocess
import tempfile

from check_spatial import Csound, at, compare, csd


def output_pairs(pairs):
    return "\n".join(f"outch {2*c + 1}, {reference}, {2*c + 2}, {actual}"
                     for c, (reference, actual) in enumerate(pairs))


def compare_pairs(audio, pairs, tolerance, label):
    return compare(audio[::2], audio[1::2], pairs, tolerance, label)


def dc_block_parity(engine, tolerance):
    peak = 0
    for channels, order, block in ((1, None, 1), (18, 2.9, 10), (64, 19.75, 32)):
        sources, filters, pairs = [], [], []
        arguments = f", {order}" if order is not None else ""
        for c in range(channels):
            sources.extend((f"aTone{c} oscili 0.21, {167 + 83*c}",
                            f"aDry{c} = (aTone{c} + {0.05 + 0.013*(c % 7)}) * aGate + aClick",
                            f"aBus[{c}] = aDry{c}"))
            filters.append(f"aRef{c} dcblock2 aDry{c}{arguments}")
            pairs.append((f"aRef{c}", f"aBus[{c}]"))
        orchestra = "\n".join(("instr 1", f"aBus[] init {channels + 1}",
                               "aGate linseg 1, 0.035, 1, 0.001, 0, 0.04, 0",
                               "aClick mpulse 0.07, 0, 0.014", *sources, *filters,
                               "aPass = 0.53", f"aBus[{channels}] = aPass",
                               f"spatial_dcblock2 aBus, {channels}{arguments}",
                               output_pairs([*pairs, ("aPass", f"aBus[{channels}]")]), "endin"))
        stride = 2*(channels + 1)
        samples = engine.audio(csd(orchestra, f"i1 {at(3)} {at(3651)}", stride, block,
                                   sample_accurate=True))
        assert all(max(map(abs, samples[2*c::stride])) > 0.01 for c in range(channels))
        peak = max(peak, compare_pairs(samples, channels + 1, tolerance,
                                       f"DC block with {channels} channels and order {order}"))
    print(f"PASS DC block for 1, 18, and 64 channels with default and explicit orders, peak error {peak:.3g}")


def dc_block_reinit(engine, tolerance):
    orchestra = f"""instr 1
aBus[] init 2
kPhase init 0
aTone0 oscili 0.15, 843
aTone1 oscili 0.11, 379
aInput0 = aTone0 + 0.3
aInput1 = aTone1 - 0.2
aBus[0] = aInput0
aBus[1] = aInput1
kTick timeinstk
if kTick == 17 || kTick == 37 || kTick == 51 then
    kPhase += 1
    reinit Update
endif
Update:
iPhase = i(kPhase)
iChannels = iPhase == 0 ? 1 : 2
iOrder = iPhase < 3 ? 11 : 23
iRetain = iPhase == 2 ? 0 : 1
iRetainSecond = iPhase <= 1 ? 0 : iRetain
aRef0 dcblock2 aInput0, iOrder, iRetain
aRef1 dcblock2 aInput1, iOrder, iRetainSecond
spatial_dcblock2 aBus, iChannels, iOrder, iRetain
rireturn
if kPhase == 0 then
    aExpected1 = aInput1
else
    aExpected1 = aRef1
endif
{output_pairs([('aRef0', 'aBus[0]'), ('aExpected1', 'aBus[1]')])}
endin"""
    samples = engine.audio(csd(orchestra, f"i1 0 {at(840)}", 4))
    peak = compare_pairs(samples, 2, tolerance, "DC blocker retention, channel growth, and reset")
    print(f"PASS DC block retains history and resets for zero skip or changed order, peak error {peak:.3g}")


def peak_parity(engine):
    for channels, offset in ((1, 0), (18, 1), (64, 2)):
        size = channels + offset + 1
        seeds, resets, reseeds, sources, measurements, pairs = [], [], [], [], [], []
        for c in range(channels):
            slot = c + offset
            seeds.extend((f"kRef{c} = 0.27", f"kPeaks[{slot}] = 0.27"))
            resets.extend((f"kRef{c} = 0", f"kPeaks[{slot}] = 0"))
            reseeds.extend((f"kRef{c} = 0.67", f"kPeaks[{slot}] = 0.67"))
            sources.append(f"aBus[{c}] = aLevel * {0.41 + 0.008*c}")
            measurements.extend((f"kRef{c} peak aBus[{c}]", f"aRef{c} = kRef{c}",
                                 f"aFound{c} = kPeaks[{slot}]"))
            pairs.append((f"aRef{c}", f"aFound{c}"))
        for c in (*range(offset), size - 1):
            sentinel = 0.73 + c * 0.001
            seeds.append(f"kPeaks[{c}] = {sentinel}")
            measurements.extend((f"aExpectedExtra{c} = {sentinel}", f"aGotExtra{c} = kPeaks[{c}]"))
            pairs.append((f"aExpectedExtra{c}", f"aGotExtra{c}"))
        offset_argument = f", {offset}" if offset else ""
        orchestra = "\n".join(("instr 1", f"aBus[] init {channels}", f"kPeaks[] init {size}",
                               "kTick timeinstk", "if kTick == 1 then", *seeds,
                               "elseif kTick == 5 then", *resets, "elseif kTick == 9 then", *reseeds,
                               "endif", "kLevel = (kTick <= 3 ? -0.64 : (kTick < 8 ? 0 : 0.15))",
                               "aLevel = kLevel", *sources,
                               f"spatial_peak kPeaks, aBus, {channels}{offset_argument}",
                               *measurements, output_pairs(pairs), "endin"))
        samples = engine.audio(csd(orchestra, f"i1 0 {at(120)}", 2*len(pairs)))
        compare_pairs(samples, len(pairs), 0, f"peak for {channels} channels at offset {offset}")
    print("PASS peak metering follows caller resets and seeds, preserves leading and trailing slots")


def partial_block(engine, tolerance):
    orchestra = """gaBus[] init 2
gaExpected init 0
gkPeaks[] init 1
instr 1
aBefore mpulse 0.6, 0
aAfter mpulse 0.5, 0, 8/sr
aInput = aBefore + aAfter + 0.2
gaBus[0] = aInput
gaBus[1] = aInput
endin
instr 2
spatial_peak gkPeaks, gaBus, 1
gaExpected dcblock2 gaBus[0], 4
spatial_dcblock2 gaBus, 1, 4
endin
instr 3
aLevel = gkPeaks[0]
outc gaExpected, gaBus[0], gaBus[1], aLevel
endin"""
    score = f"i1 0 {at(10)}\ni2 {at(3)} {at(5)}\ni3 0 {at(10)}"
    samples = engine.audio(csd(orchestra, score, 4, sample_accurate=True))
    expected, filtered, dry, meter = (samples[c::4] for c in range(4))
    compare(expected, filtered, 1, tolerance, "partial block DC filter")
    assert all(expected[n] == filtered[n] == 0 for n in (0, 1, 2, 8, 9))
    assert max(map(abs, filtered[3:8])) > 0.01
    assert abs(dry[0] - 0.8) < tolerance and abs(dry[8] - 0.7) < tolerance
    assert all(abs(value - 0.2) < tolerance for value in meter)
    print("PASS sample-accurate peak skips inactive frames and DC block clears them")


def guard_checks(engine):
    for call, error in (
        ("spatial_dcblock2 aBus, 0", "channel count must be an integer"),
        ("spatial_dcblock2 aBus, 1.5", "channel count must be an integer"),
        ("spatial_dcblock2 aBus, 3", "fit the local audio bus"),
        ("spatial_dcblock2 aBus, 1, 1e30", "invalid order"),
        ("spatial_peak kPeaks, aBus, 65", "channel count must be an integer"),
        ("spatial_peak kPeaks, aBus, 1, -1", "destination offset must be a nonnegative integer"),
        ("spatial_peak kPeaks, aBus, 1, 0.5", "destination offset must be a nonnegative integer"),
        ("spatial_peak kPeaks, aBus, 2, 1", "exceeds the local arrays"),
    ):
        orchestra = f"instr 1\naBus[] init 2\nkPeaks[] init 2\n{call}\nendin"
        engine.run(csd(orchestra, f"i1 0 {at(20)}"), ["-m0", "-n"], error=error)
    print("PASS array output bounds validation")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plugin", type=Path)
    parser.add_argument("csound", nargs="?", default="csound")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="spatial-output-parity-") as temp:
        engine = Csound(args.csound, args.plugin.resolve(), Path(temp))
        version = subprocess.check_output([engine.executable, "--version"], stderr=subprocess.STDOUT,
                                          text=True, env=engine.env)
        tolerance = 2e-10 if "double samples" in version else 4e-6
        dc_block_parity(engine, tolerance)
        dc_block_reinit(engine, tolerance)
        peak_parity(engine)
        partial_block(engine, tolerance)
        guard_checks(engine)


if __name__ == "__main__":
    main()
