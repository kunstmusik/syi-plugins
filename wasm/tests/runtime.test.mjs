// SPDX-License-Identifier: Apache-2.0
import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { join } from "node:path";
import test from "node:test";
import { fileURLToPath } from "node:url";
import { exampleCode } from "../../site/audio.mjs";
import { algorithms } from "../../site/patches.mjs";

// The browser bundle uses these globals even for its in-process offline API.
globalThis.self = globalThis;
globalThis.window = globalThis;
const { libcsound } = await import("@csound/browser/dist/csound.js");
const directory = process.env.SYI_WASM_DIR ?? fileURLToPath(new URL("../../build-wasm/result/lib/", import.meta.url));
const frames = 12000; // Quarter-second impulse renders at 48 kHz.

async function readPlugin(name) {
  const bytes = await readFile(join(directory, name + ".wasm"));
  const module = await WebAssembly.compile(bytes);
  assert.equal(WebAssembly.Module.customSections(module, "dylink.0").length, 1);
  // Even unresolved imports of math functions can escape the link step. The
  // shared host should supply only its memory, table and relocation globals.
  const imports = WebAssembly.Module.imports(module).map(i => `${i.module}.${i.name}:${i.kind}`);
  assert.deepEqual(imports.sort(), [
    "env.__indirect_function_table:table", "env.__memory_base:global",
    "env.__stack_pointer:global", "env.__table_base:global", "env.memory:memory",
  ], name);
  const exports = new Set(WebAssembly.Module.exports(module).map(e => e.name));
  const entry = name === "juno60vcf" ? ["csound_opcode_init"] : ["csoundModuleCreate", "csoundModuleInit"];
  for (const symbol of [...entry, "csoundModuleInfo", "__wasm_call_ctors", "__wasm_apply_data_relocs",
                        "__wasm_init_tls", "__tls_align", "__tls_size"]) {
    assert.ok(exports.has(symbol), `${name} missing ${symbol}`);
  }
  assert.ok(!exports.has("_start"), name);
  return bytes;
}

async function load(...names) {
  const withPlugins = await Promise.all(names.map(readPlugin));
  const api = await libcsound({ withPlugins });
  assert.ok(api.getMemory().buffer instanceof SharedArrayBuffer);
  return api;
}

function checkRegistration(api, cs, names) {
  const factory = api.csoundUgenFactoryNew(cs);
  assert.ok(factory);
  try {
    const opcodes = new Set(api.csoundUgenListOpcodes(factory).map(op => op.opname));
    for (const name of names) assert.ok(opcodes.has(name), `missing opcode: ${name}`);
  } finally {
    api.csoundUgenFactoryDelete(factory);
  }
}

// Csound writes interleaved audio blocks into the engine's shared memory.
// Copy each block before requesting the next one and release the engine even
// if a plugin throws during initialization or performance.
function render(api, body, { channels = 2, expected = [], globals = "" } = {}) {
  const cs = api.csoundCreate();
  const csd = `<CsoundSynthesizer>
<CsOptions>
-n -d -m0
</CsOptions>
<CsInstruments>
sr = 48000
ksmps = 32
nchnls = ${channels}
0dbfs = 1
giGain = ftgen(1, 0, 128, -7, 0, 128, 0)
giTone = ftgen(2, 0, 128, -7, 1, 128, 1)
${globals}
instr 1
  aHit = mpulse:a(1, 0)
  ${body}
endin
</CsInstruments>
<CsScore>
i1 0 [${frames}/48000]
e
</CsScore>
</CsoundSynthesizer>`;
  try {
    assert.equal(api.csoundCompileCSD(cs, csd), 0, body);
    assert.equal(api.csoundStart(cs), 0, body);
    if (expected.length) checkRegistration(api, cs, expected);
    assert.equal(api.csoundGetSizeOfMYFLT(), 8);
    const audio = new Float64Array(frames * channels);
    const blockSize = api.csoundGetKsmps(cs) * channels;
    for (let offset = 0; offset < audio.length; offset += blockSize) {
      assert.equal(api.csoundPerformKsmps(cs), 0, `${body} ended at frame ${offset / channels}`);
      audio.set(new Float64Array(api.getMemory().buffer, api.csoundGetSpout(cs), blockSize), offset);
    }
    assert.ok(api.csoundPerformKsmps(cs) > 0, "expected end of score");
    assert.ok(audio.every(Number.isFinite), body);
    return Array.from({ length: channels }, (_, c) => audio.filter((_, i) => i % channels === c));
  } finally {
    api.csoundDestroy(cs);
  }
}

function energy(audio) {
  return audio.reduce((total, x) => total + x * x, 0);
}

function checkStereo(left, right, name) {
  assert.ok(energy(left) > 1e-8 && energy(right) > 1e-8, `${name}: silent channel`);
  const difference = energy(left.map((x, i) => x - right[i]));
  assert.ok(difference > 0.01 * (energy(left) + energy(right)), `${name}: stereo field collapsed`);
}

test("juno60vcf registers alone and renders the four-pole impulse response", async () => {
  const api = await load("juno60vcf");
  const [left, right] = render(api, `
    aLinear = juno60vcf(aHit, 2000, 0, 1, 1, 1)
    aResonant = juno60vcf(aHit, 2000, .75, 1)
    out(aLinear, aResonant)`);
  checkStereo(left, right, "juno60vcf");
  // At unity drive with resonance off, all four TPT sections have unity DC gain.
  const t = Math.tan(Math.PI * 2000 / 48000);
  assert.ok(Math.abs(left[0] - (t / (1 + t)) ** 4) < 1e-10);
  assert.ok(Math.abs(left.reduce((a, b) => a + b) - 1) < 1e-8);
});

// Each row gives a call and [first audible frame, energy] per ear from the
// same score in native Csound 7.0, double precision. Zero dB extended and
// binaural DVN responses have exactly .5 energy per ear by construction.
const reverbs = [
  ["scatterverb(aHit, aHit, 1, .6, .5)", [508, .61174], [508, .61038]],
  ["dplate(aHit, .6, .3, .94, .8, .45)", [418, .09331], [627, .09336]],
  ["lushhall(aHit, aHit, 1.5, 1.15, .55, .38, 1.2, 1)", [352, .10707], [1221, .10703]],
  ["wanderhall(aHit, aHit, 1.5, .4, 1.1, 1.8, .68, 160, 1)", [252, .09201], [252, .08987]],
  ["bloomverb(aHit, aHit, 1.5, .1, .82, .3, .4)", [1907, .09771], [1907, .09709]],
  ["spectralverb(aHit, 1.5, .6, 1, 0, 0, 2048, 101)", [512, .475046], [512, .475058]],
  ["springverb(aHit, 2.1, .85, .24, .16, 35)", [1680, .076920], [1680, .078852]],
  ["dvnverb(aHit, .125, 4000, .5, 101)", [264, .37350], [269, .36701]],
  ["edvnverb(aHit, .125, giGain, giTone, 4000, 101)", [260, .5], [265, .5]],
  ["bdvnverb(aHit, .125, giGain, giTone, 4000, 101, 1.7, 1)", [256, .5], [256, .5]],
];

test("reverb registers alone and renders all ten wet returns", async t => {
  const api = await load("reverb");
  for (const [call, expectedL, expectedR] of reverbs) {
    const name = call.split("(")[0];
    await t.test(name, () => {
      const [left, right] = render(api, `aL, aR = ${call}\n  out(aL, aR)`);
      checkStereo(left, right, name);
      for (const [channel, [onset, power]] of [[left, expectedL], [right, expectedR]]) {
        const first = channel.findIndex(x => Math.abs(x) > 1e-8);
        assert.equal(first, onset, "first wet frame");
        const total = energy(channel);
        assert.ok(Math.abs(total - power) < 1e-5, `expected energy ${power}, got ${total}`);
        if (name === "edvnverb" || name === "bdvnverb") {
          // Programmed impulse lasts .125 s after a single 256-frame hop.
          assert.ok(energy(channel.subarray(0, 256)) < 1e-12);
          assert.ok(energy(channel.subarray(256 + 6000)) < 1e-12);
        }
      }
    });
  }
});

test("spatial registers alone and mixes array channels with known AmbiX gains", async () => {
  const api = await load("spatial");
  const [left, right] = render(api, `
    iAz, iEl, iRadius = spatial_xyz2aed(0, 1, 0)
    iAzimuths[] = fillarray(iAz)
    iElevations[] = fillarray(iEl)
    iGains[][] = spatial_ambix_matrix(iAzimuths, iElevations, 1)
    aMono[] = fillarray(.5*aHit)
    aBus[] = init(4)
    spatial_matrix_mix(aBus, aMono, iGains)
    aField[] = spatial_ambix_enc(.25*aHit, 270, 0, 1, 0, 0, 1)
    spatial_bus_mix(aBus, aField)
    out(aBus[0], aBus[1])
    clear(aBus)`);
  // SN3D W adds both impulses, Y changes sign between +90 and +270 degrees.
  assert.equal(left[0], .75);
  assert.equal(right[0], .25);
  assert.equal(energy(left.subarray(1)) + energy(right.subarray(1)), 0);
});

const filteredTail = `
    aFiltered = juno60vcf(aHit, 3000, .45, 1)
    aL, aR = bdvnverb(aFiltered, .125, giGain, giTone, 4000, 101, 1.7, 1)`;
const nonSpatialOpcodes = ["juno60vcf", ...reverbs.map(([call]) => call.split("(")[0])];

test("Juno and reverb register eleven opcodes and render a filtered stereo tail", async () => {
  const api = await load("juno60vcf", "reverb");
  const [left, right] = render(api, `${filteredTail}\n  out(aL, aR)`, { expected: nonSpatialOpcodes });
  checkStereo(left, right, "Juno and reverb");
  for (const channel of [left, right]) {
    // The four-times oversampled filter reduces the impulse energy before convolution.
    const total = energy(channel);
    assert.ok(total > .04 && total < .06, `filtered energy: ${total}`);
  }
});

test("playground long-tail exports shift both wet channels by 80 ms", async () => {
  const api = await load("reverb");
  const shift = 3840;
  for (const { id, presets } of algorithms) {
    const { params } = presets.find(p => p.label === "Long tail");
    function audition(preDelay) {
      const code = exampleCode({ algorithm: id, params, preDelay, reverb: true, mix: 1 });
      const blocks = code.split("\n\n");
      return render(api, `aIn = aHit\n${blocks.pop()}`, { globals: blocks.join("\n\n") });
    }
    const direct = audition(0);
    const delayed = audition(80);
    for (const ear of [0, 1]) {
      const target = direct[ear].subarray(0, frames - shift);
      assert.ok(energy(target) > 1e-10, id);
      assert.equal(energy(delayed[ear].subarray(0, shift)), 0, id);
      assert.deepEqual(delayed[ear].subarray(shift), target, id);
    }
  }
});

test("all three plugins register and run together through two FFT engines", async () => {
  const api = await load("juno60vcf", "reverb", "spatial");
  const spatialOpcodes = [
    "spatial_ambix_enc", "spatial_ambix_enc_mix", "spatial_ambix_matrix",
    "spatial_global_reverb", "spatial_matrix_mix", "spatial_bus_mix", "spatial_thread_count",
    "spatial_early_ref_mix", "spatial_early_ref_taps", "spatial_xyz2aed.i", "spatial_xyz2aed.k",
    "spatial_doppler", "spatial_vdelayxw", "spatial_distance_filter", "spatial_dcblock2",
    "spatial_peak", "spatial_binaural",
  ];
  const [left, right, earL, earR] = render(api, `${filteredTail}
    aSend[] = fillarray(aL, aR)
    iFIR[][] = init(4, 150)
    iFIR[0][0] = .5
    iFIR[3][145] = -.25
    aEars[] = spatial_binaural(aSend, iFIR, 128)
    out(aL, aR, aEars[0], aEars[1])`, { channels: 4, expected: [...nonSpatialOpcodes, ...spatialOpcodes] });
  checkStereo(left, right, "filtered velvet noise");
  checkStereo(earL, earR, "binaural output");
  // Compare every sample to direct convolution. The 145-frame right-ear
  // delay also exercises the second partition of the synthetic FIR.
  for (const [send, ear, gain, delay] of [[left, earL, .5, 128], [right, earR, -.25, 128 + 145]]) {
    for (let i = 0; i < ear.length; i++) {
      const expected = i < delay ? 0 : gain * send[i - delay];
      assert.ok(Math.abs(ear[i] - expected) < 1e-8, `wrong binaural sample at frame ${i}`);
    }
  }
});
