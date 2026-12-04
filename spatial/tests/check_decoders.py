#!/usr/bin/env python3
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

from check_spatial import Csound, FIXTURES, at, compare, csd, fixture_settings, udo


FUMA = "wxyzrstuvklmnopq"
BLOCK = 10
BASIS_FRAMES = 50
MIXED_FRAMES = 800
BASIS_BLENDS = (0, 1, 0.37)
TOLERANCE = 2e-7


def binaural_projection(source):
    # Compare the 12 speaker feeds before the HRTFs, independently of data files.
    definition = udo(source, "Binaural_Decode_2nd_order")
    lines = definition.splitlines()
    first_hrtf = next(i for i, line in enumerate(lines) if re.match(r"if sr\b", line))
    outputs = ", ".join(f"achnl_{i}" for i in range(1, 13))
    return ("opcode ReferenceBinauralProjection, " + "a" * 12 + ", " + "a" * 9 + "k\n"
            + "\n".join(lines[1:first_hrtf]) + f"\nxout {outputs}\nendop")


def scalar_call(name, outputs, inputs):
    return f"{', '.join(outputs)} {name} {', '.join(inputs)}"


def reference_decoder(source, names, inputs, channels):
    output = [f"aOut{i}" for i in range(channels)]
    decoder_inputs = [f"a{channel}" for channel in inputs]
    if names == ("ReferenceBinauralProjection",):
        return binaural_projection(source), scalar_call(names[0], output, [*decoder_inputs, "kBlend"])
    header = "\n".join(udo(source, name) for name in names)
    if len(names) == 1:
        return header, scalar_call(names[0], output, decoder_inputs)
    co = [f"aCo{i}" for i in range(channels)]
    sh = [f"aSh{i}" for i in range(channels)]
    blend = [f"{out} = {c} * kBlend + {s} * (1 - kBlend)" for out, c, s in zip(output, co, sh)]
    return header, "\n".join((scalar_call(names[0], co, decoder_inputs),
                             scalar_call(names[1], sh, decoder_inputs), *blend))


def basis_score(blends=BASIS_BLENDS):
    cases = [(column, blend) for blend in blends for column in range(len(FUMA))]
    case_duration = at(BASIS_FRAMES)
    notes = [f"i1 {at(i * BASIS_FRAMES)} {case_duration} {column} {blend}"
             for i, (column, blend) in enumerate(cases)]
    # Simultaneously excite the inputs while CO/SH moves through both endpoints.
    notes.append(f"i1 {at(len(cases) * BASIS_FRAMES)} {at(MIXED_FRAMES)} -1 -1")
    return "\n".join(notes)


def basis_input():
    dense = [f"a{channel} oscili {0.03 if i % 2 == 0 else -0.02}, {131 + i * 47}"
             for i, channel in enumerate(FUMA)]
    basis = [f"a{channel} = (p4 == {i} ? 0.25 : 0)" for i, channel in enumerate(FUMA)]
    return "\n".join(("if p4 < 0 then", *dense, "else", *basis, "endif"))


def decoder_score(definitions, decode, outputs):
    orchestra = f"""{definitions}
instr 1
{basis_input()}
if p5 < 0 then
  kBlend linseg 0, p3 * 0.25, 1, p3 * 0.5, 0, p3 * 0.25, 0.6
else
  kBlend = p5
endif
{decode}
outc {', '.join(f'aOut{i}' for i in range(outputs))}
endin"""
    return csd(orchestra, basis_score(), outputs, BLOCK)


def decoder_parity(engine, reference, native):
    cases = (
        (("Stereo_Decode",), "wy", 2),
        (("Square_Decode_2nd_order_CO",), "wxyv", 4),
        (("Cube_Decode_2nd_order_CO", "Cube_Decode_2nd_order_SH"), "wxyzstv", 8),
        (("Octagon1_Decode_2nd_order_CO", "Octagon1_Decode_2nd_order_SH"), "wxyuv", 8),
        (("Octagon1_Decode_3rd_order",), FUMA, 8),
        (("ReferenceBinauralProjection",), FUMA[:9], 12),
    )
    helper = udo(native, "Decode_Matrix")
    peak = 0
    for names, inputs, channels in cases:
        header, decode = reference_decoder(reference, names, inputs, channels)
        ref = engine.audio(decoder_score(header, decode, channels), native=False)
        frames = len(FUMA) * len(BASIS_BLENDS) * BASIS_FRAMES + MIXED_FRAMES
        assert len(ref) == frames * channels, names
        if names == ("ReferenceBinauralProjection",):
            native_name = "Binaural_Speakers_2nd_order"
            header, decode = udo(native, native_name), decode.replace(names[0], native_name)
        else:
            header = "\n".join(udo(native, name) for name in names)
        actual = engine.audio(decoder_score(f"{helper}\n{header}", decode, channels))
        for channel in range(channels):
            assert max(map(abs, ref[channel::channels])) > .01, (names, channel)
        peak = max(peak, compare(ref, actual, channels, TOLERANCE, names))
    print(f"PASS all decoder matrix inputs and outputs, including k-rate CO/SH blend, peak error {peak:.3g}",
          flush=True)


def uhj_parity(engine, reference, native):
    old = udo(reference, "UHJ_Decode")
    new = re.search(r"(?ms)^[ \t]*opcode UHJ_Decode\(.*?^[ \t]*endop\b", native)
    assert new, "missing UHJ_Decode fixture UDO"
    version = subprocess.check_output([engine.executable, "--version"], stderr=subprocess.STDOUT,
                                      text=True, env=engine.env)
    tolerance = 1e-12 if "double samples" in version else TOLERANCE
    orchestra = f"""instr 1
{basis_input()}
if p4 < 0 then
    aHigh oscili 0.1, 0.47 * sr
    ax += aHigh
endif
aLeft, aRight UHJ_Decode aw, ax, ay
outc aLeft, aRight
endin"""
    peak = 0.0
    for rate, block in ((32000, 1), (44100, 10), (48000, 10), (96000, 64)):
        # Solo W, X and Y, then mix them. Except at ksmps=1 every note has
        # partial first and last blocks, and extends past the Hilbert latency.
        notes = "\n".join(f"i1 [{4096 * note + 3}/{rate}] [3078/{rate}] {component}"
                          for note, component in enumerate((0, 1, 2, -1)))
        renders = [csd(f"{definition}\n{orchestra}", notes, 2, block,
                       sample_accurate=True, rate=rate) for definition in (old, new[0])]
        expected, actual = (engine.audio(source, native=False) for source in renders)
        first_y = (2 * 4096 + 3) * 2
        y_onset = first_y + 2 * 1024
        assert max(map(abs, actual[first_y:y_onset])) < tolerance, rate
        y_sample = 0.25 * 0.3277
        compare((y_sample, -y_sample), actual[y_onset:y_onset + 2], 2, tolerance,
                f"UHJ 1024-sample in-phase latency at {rate} Hz")
        peak = max(peak, compare(expected, actual, 2, tolerance, f"UHJ {rate} Hz, ksmps={block}"))
    print(f"PASS UHJ stereo parity and 1024-sample in-phase latency, peak error {peak:.3g}", flush=True)


def fixture_score(source, settings, output_channels, native):
    source = fixture_settings(source, settings)
    source = source.replace("nchnls=2", f"nchnls={output_channels}", 1)
    outputs = [f"aField[{i}] = a{channel}" for i, channel in enumerate(FUMA)]
    if native:
        route = "aField[] init 16\n" + "\n".join(outputs) + "\nspatial_bus_mix gaAmbi, aField"
    else:
        route = "\n".join(f"zawm a{channel}, {i}" for i, channel in enumerate(FUMA))
    # Instrument 1 is already defined by the fixture. Drive the bus immediately
    # before the real output instrument instead of scheduling grain generators.
    writer = f"instr 31999\n{basis_input()}\n{route}\nendin\n"
    source = source.replace("</CsInstruments>", writer + "</CsInstruments>", 1)
    notes = re.sub(r"(?m)^i1\b", "i31999", basis_score((0,)))
    duration = at(len(FUMA) * BASIS_FRAMES + MIXED_FRAMES)
    score = f"<CsScore>\ni10 0 {duration}\ni32000 0 {duration}\n{notes}\ne\n</CsScore>"
    source, count = re.subn(r"(?s)<CsScore>.*?</CsScore>", score, source)
    assert count == 1
    return source


def fixture_parity(engine, reference, native):
    peak = 0
    for layout, order, channels in ((2, 2, 2), (4, 2, 4), (8, 2, 8), (8.1, 2, 8), (8.1, 3, 8)):
        settings = {"gimethod": 1, "giorder": order, "gidecchnls": layout, "gkrelcoef": 0.37}
        ref = engine.audio(fixture_score(reference, settings, channels, False), native=False)
        for channel in range(channels):
            assert max(map(abs, ref[channel::channels])) > .01, (layout, order, channel)
        actual = engine.audio(fixture_score(native, settings, channels, True))
        peak = max(peak, compare(ref, actual, channels, TOLERANCE, f"layout {layout}, order {order}"))
    # Include the ACN-to-FuMa conversion with the actual k-rate octagon blend.
    def changing_octagon(source, use_native):
        settings = {"gimethod": 2, "giorder": 2, "gidecchnls": 8.1}
        moving, count = re.subn(r"(?m)^gkrelcoef[ \t]*=[^\n]*",
                                "gkrelcoef linseg 0, p3/2, 1, p3/2, 0", source)
        assert count == 1
        return fixture_score(moving, settings, 8, use_native)

    ref = engine.audio(changing_octagon(reference, False), native=False)
    actual = engine.audio(changing_octagon(native, True))
    peak = max(peak, compare(ref, actual, 8, TOLERANCE, "moving fixture octagon blend"))
    print(f"PASS all speaker channels through the fixture's fixed decoder routes, peak error {peak:.3g}",
          flush=True)


def main():
    parser = argparse.ArgumentParser(description="Compare every decoder channel to the original UDO.")
    parser.add_argument("plugin", type=Path)
    parser.add_argument("csound", nargs="?", default="csound")
    args = parser.parse_args()
    baseline = (FIXTURES / "baseline.csd").read_text()
    native = (FIXTURES / "native.csd").read_text()
    with tempfile.TemporaryDirectory(prefix="spatial-decoders-") as temp:
        engine = Csound(args.csound, args.plugin.resolve(), Path(temp))
        decoder_parity(engine, baseline, native)
        uhj_parity(engine, baseline, native)
        fixture_parity(engine, baseline, native)


if __name__ == "__main__":
    main()
