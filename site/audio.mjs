// SPDX-License-Identifier: Apache-2.0

import { algorithms, phrase, sources } from "./patches.mjs";

export const runtime = "https://cdn.jsdelivr.net/npm/@csound/browser@7.0.0/dist/csound.js";
export const plugins = ["juno60vcf", "reverb"].map(name => new URL(`./plugins/${name}.wasm`, import.meta.url).href);
const maxVoices = 16;
const ksmps = 32;

// Argument order follows the plugin APIs. An asterisk marks values read at
// init time, which require a new return instance when the setting changes.
const effects = {
  lushhall: { args: ["rt60", "bass", "high", "rate", "depth", "*size", "color"] },
  wanderhall: { args: ["rt60", "damping", "spin", "wander", "shape", "spread", "*size", "color"] },
  dplate: { args: ["decay", "damping", "bandwidth", "diffusion", "depth", "color"], mono: true },
  bloomverb: { args: ["rt60", "attack", "diffusion", "rate", "depth", "color"] },
  spectralverb: { args: ["rt60", "high", "width", "freeze", "gate", "*fft", "*seed"], mono: true },
  springverb: { args: ["rt60", "dispersion", "damping", "drive", "*travel"], mono: true },
  scatterverb: { args: ["rt60", "high", "motion", "*size"] },
  dvnverb: { args: ["*seconds", "*density", "*brightness", "*seed"], mono: true },
  edvnverb: { args: ["*seconds", "gainTable", "toneTable", "*density", "*seed"], mono: true },
  bdvnverb: { args: ["*seconds", "gainTable", "toneTable", "*density", "*seed", "*width", "*mode"], mono: true },
  reverbsc: { args: ["feedback", "cutoff", "sr", "*pitch"] },
};

const returns = algorithms.map((patch, index) => {
  const effect = effects[patch.id];
  const init = effect.args.filter(key => key.startsWith("*")).map(key => key.slice(1));
  if (effect.args.includes("gainTable")) init.push("contour", "tone");
  const live = effect.args.filter(key => key !== "sr" && !key.startsWith("*") && !key.endsWith("Table"));
  const channel = key => `${patch.id}_${key}`;
  const call = effect.args.map(key => {
    if (key === "sr") return key;
    if (key === "cutoff") return "min(kcutoff, sr * .49)";
    return live.includes(key) ? `k${key}` : `i${key.replace(/^\*/, "")}`;
  });
  const bus = patch.id === "reverbsc" ? "gaRef" : "gaWet";
  const inputs = effect.mono ? "(gaSendL + gaSendR) * .5" : "gaSendL, gaSendR";
  return {
    ...patch, effect, number: index + 30, init, live, channel, bus,
    instrument: `instr ${index + 30}
  ${init.map((key, i) => `i${key} = p${i + 5}`).join("\n  ")}
  ${live.map(key => `k${key} = chnget:k("${channel(key)}")`).join("\n  ")}
  ${init.includes("contour") ? "igainTable = 100 + icontour\n  itoneTable = 110 + itone" : ""}
  aLeft, aRight = ${patch.id}(${inputs}, ${call.join(", ")})
  aFade = linsegr:a(0, .065, 1, .09, 0)
  kTrim = portk:k(chnget:k("${channel("trim")}"), .02, p4)
  ${bus}L += aLeft * aFade * kTrim
  ${bus}R += aRight * aFade * kTrim
endin`,
  };
});

const tables = [
  "giDecay = ftgen(100, 0, 128, -7, 0, 128, -60)",
  "giBloom = ftgen(101, 0, 128, -7, -38, 24, 0, 104, -60)",
  "giReverse = ftgen(102, 0, 128, -7, -60, 120, 0, 8, -60)",
  "giGate = ftgen(103, 0, 128, -7, 0, 104, 0, 24, -60)",
  "giFading = ftgen(110, 0, 128, -7, .85, 128, .2)",
  "giBright = ftgen(111, 0, 128, -7, 1, 128, .85)",
  "giDark = ftgen(112, 0, 128, -7, .25, 128, .1)",
  "giRising = ftgen(113, 0, 128, -7, .15, 128, .95)",
];

// Each return owns its pre-delay buffer so switching A/B is immediate
// even when the gap before the first reflection is half a second.
function delayed(bus) {
  return `vdelay3:a(${bus}, kA, 501) * (1-aBlend) + vdelay3:a(${bus}, kB, 501) * aBlend`;
}

function orchestra(sampleRate, measurement) {
  return `<CsoundSynthesizer>
<CsOptions>
${measurement ? "-n" : "-odac"} -d -m0
</CsOptions>
<CsInstruments>
sr = ${sampleRate}
ksmps = ${ksmps}
nchnls = ${measurement ? 4 : 2}
nchnls_i = 0
0dbfs = 1
gaVoiceL = init(0)
gaVoiceR = init(0)
gaSendL = init(0)
gaSendR = init(0)
gaWetL = init(0)
gaWetR = init(0)
gaRefL = init(0)
gaRefR = init(0)

; EDVN and BDVN shapes span the full response age.
${tables.join("\n")}

instr 10
  iHz = cpsmidinn(p4)
  iSource = chnget:i("source")
  ; Manual notes use token zero. Stop also silences notes queued for later.
  kTransport = chnget:k("transport")
  if p5 != 0 && p5 != kTransport then
    turnoff()
  endif
  iPan = .5 + ((p4 % 11) - 5) * .035
  if iSource == 0 then
    aShape = expon:a(1, .74, .003)
    aBody = poscil:a(.18, iHz) + poscil:a(.095, 2 * iHz) + poscil:a(.051, 3 * iHz)
    aBody += poscil:a(.021, 5 * iHz) + poscil:a(.018, 7 * iHz)
    aBody *= aShape
  elseif iSource == 1 then
    aIndex = linseg:a(.22, .12, .07)
    aMod = oscili:a(aIndex, iHz * 2.001)
    aBody = .235 * sin(phasor:a(iHz) * 6.283185 + aMod * 6.283185) + poscil:a(.025, iHz * 2)
  elseif iSource == 2 then
    aBody = vco2:a(.155, iHz)
  else
    aShape = expon:a(1, .22, .002)
    aNoise = rand:a(.3)
    aBody = (butbp:a(aNoise, min(iHz * 7, sr * .38), iHz * 4) + poscil:a(.2, iHz)
      + poscil:a(.12, iHz * 1.64) + poscil:a(.08, min(iHz * 3.42, sr * .43))) * aShape
  endif
  aGate = linsegr:a(0, .008, 1, .13, 0)
  gaVoiceL += aBody * aGate * sqrt(1 - iPan)
  gaVoiceR += aBody * aGate * sqrt(iPan)
endin

instr 20
  kCutoff = portk:k(chnget:k("cutoff"), .02, 2400)
  kResonance = portk:k(chnget:k("resonance"), .02, .35)
  kDrive = portk:k(chnget:k("drive"), .02, 1.25)
  kFilter = portk:k(chnget:k("filter"), .018)
  aPreL = tanh(gaVoiceL * .82)
  aPreR = tanh(gaVoiceR * .82)
  aFilteredL = juno60vcf(aPreL, kCutoff, kResonance, kDrive)
  aFilteredR = juno60vcf(aPreR, kCutoff, kResonance, kDrive)
  gaSendL = aPreL + (aFilteredL - aPreL) * kFilter
  gaSendR = aPreR + (aFilteredR - aPreR) * kFilter
  clear(gaVoiceL, gaVoiceR)
endin

${returns.map(verb => verb.instrument).join("\n\n")}

instr 90
  kWet = portk:k(chnget:k("mix") * chnget:k("reverb"), .02, p4)
  kLevel = portk:k(chnget:k("volume"), .02)
  ; Move only the silent tap, then crossfade over 12 ms while the tail rings.
  kPreDelay = chnget:k("preDelay")
  kA = init(p5)
  kB = init(p5)
  kBlend = init(0)
  kDirection = init(-1)
  if kBlend == 0 && kPreDelay != kA then
    kB = kPreDelay
    kDirection = 1
  elseif kBlend == 1 && kPreDelay != kB then
    kA = kPreDelay
    kDirection = -1
  endif
  kBlend = limit:k(kBlend + kDirection / (.012 * kr), 0, 1)
  aBlend = interp:a(kBlend)
  ; Leave a guard millisecond so a 500 ms tap cannot wrap to zero.
  aWetL = ${delayed("gaWetL")}
  aWetR = ${delayed("gaWetR")}
  aRefL = ${delayed("gaRefL")}
  aRefR = ${delayed("gaRefR")}
  aReference = interp:a(portk:k(chnget:k("reference"), .008, p6))
  aReturnL = aWetL + (aRefL - aWetL) * aReference
  aReturnR = aWetR + (aRefR - aWetR) * aReference
  aLeft = gaSendL * sqrt(1 - kWet) + aReturnL * sqrt(kWet)
  aRight = gaSendR * sqrt(1 - kWet) + aReturnR * sqrt(kWet)
  out(.85 * tanh(aLeft * kLevel), .85 * tanh(aRight * kLevel))
  clear(gaWetL, gaWetR, gaRefL, gaRefR)
endin
${measurement?.output ?? ""}
</CsInstruments>
<CsScore>
i20 0 -1
${measurement?.score ?? "f0 z"}
</CsScore>
</CsoundSynthesizer>`;
}

function clamp(value, min, max, fallback) {
  return Number.isFinite(value) ? Math.min(max, Math.max(min, value)) : fallback;
}

function settings(state) {
  const verb = returns.find(item => item.id === state.algorithm) ?? returns[0];
  const params = Object.fromEntries(verb.controls.map(control => {
    const value = clamp(state.params?.[control.key], control.min, control.max, control.value);
    return [control.key, control.step === 1 ? Math.round(value) : value];
  }));
  if (verb.id === "spectralverb") {
    params.fft = 512 * 2 ** params.window;
    params.freeze = Number(Boolean(state.frozen));
  }
  return { verb, params };
}

function phraseEvents(baseNote, token, sampleRate) {
  // Score events and live messages can round a half-block differently.
  // Snap both edges on the absolute timeline so errors never accumulate.
  const blocks = ms => Math.round(ms * sampleRate / (1000 * ksmps));
  const seconds = n => n * ksmps / sampleRate;
  return phrase.steps.map((offset, i) => {
    const ms = phrase.lead + i * phrase.spacing;
    const start = blocks(ms);
    const duration = blocks(ms + phrase.gate) - start;
    return `i10 ${seconds(start)} ${seconds(duration)} ${baseNote + offset} ${token}`;
  });
}

// Render one complete phrase with a preroll, measuring both sides before
// pre-delay, mix, master gain or the output saturator. No user audio is read.
export function measurementScore(state, sampleRate) {
  // A held spectrum has no finite tail. Measure the released sound only.
  const { verb, params } = settings({ ...state, frozen: false });
  const source = sources.findIndex(s => s.id === state.source);
  const channels = {
    source, cutoff: state.cutoff, resonance: state.resonance, drive: state.drive, filter: Number(state.filter),
    [verb.channel("trim")]: state.trim ?? 1,
  };
  for (const key of verb.live) channels[verb.channel(key)] = params[key];
  const args = verb.init.map(key => params[key]);
  const events = phraseEvents(12 * (state.octave + 1), 0, sampleRate);
  const score = [`i${verb.number} 0 -1 ${state.trim ?? 1} ${args.join(" ")}`, "i91 0 -1", ...events, "f0 z"].join("\n");
  const output = `instr 91
  out(${verb.bus}L, ${verb.bus}R, gaSendL, gaSendR)
  clear(${verb.bus}L, ${verb.bus}R)
endin`;
  return { csd: orchestra(sampleRate, { score, output }), channels };
}

export function exampleCode(state) {
  const { verb, params } = settings(state);
  const { effect } = verb;
  const lines = [];
  if (state.reverb && verb.init.includes("contour")) {
    // Automatic table numbers let the snippet coexist with the user's tables.
    lines.push("; Above the instrument");
    for (const line of [tables[params.contour], tables[4 + params.tone]]) {
      lines.push(line.replace(/ftgen\(\d+,/, "ftgen(0,"));
    }
    lines.push("");
  }
  lines.push("; Inside the instrument, with a mono input aIn and 0dbfs = 1");
  lines.push("aSend = tanh(aIn * .82)");
  if (state.filter) {
    lines.push(`aSend = juno60vcf(aSend, ${state.cutoff}, ${state.resonance}, ${state.drive})`);
  }
  if (state.reverb) {
    if (verb.id === "spectralverb") {
      lines.push("kFreeze = 0  ; Switch to 1 while a note rings, then back to 0 to release");
    }
    const args = effect.args.map(key => {
      if (key === "freeze") return "kFreeze";
      if (key === "sr") return "sr";
      if (key === "cutoff") return `min(${params.cutoff}, sr * .49)`;
      if (key === "gainTable") return tables[params.contour].split(" ")[0];
      if (key === "toneTable") return tables[4 + params.tone].split(" ")[0];
      return params[key.replace(/^\*/, "")];
    });
    const inputs = effect.mono ? "aSend" : "aSend, aSend";
    lines.push(`aWetL, aWetR = ${verb.id}(${inputs}, ${args.join(", ")})`);
    const ms = clamp(state.preDelay, 0, 500, 0);
    if (ms > 0) {
      lines.push(`iPreDelay = ${ms} / 1000`);
      lines.push("aWetL = delay:a(aWetL, iPreDelay)", "aWetR = delay:a(aWetR, iPreDelay)");
    }
    lines.push(`iWetTrim = ${state.trim ?? 1}`, `iMix = ${state.mix}`);
    for (const side of ["L", "R"]) {
      lines.push(`a${side} = aSend * sqrt(1 - iMix) + aWet${side} * iWetTrim * sqrt(iMix)`);
    }
  } else {
    lines.push("aL = aSend", "aR = aSend");
  }
  lines.push("out(aL, aR)");
  return lines.join("\n");
}

export function createEngine(onSampleRate) {
  let csound;
  let context;
  let analyser;
  let starting;
  let ready = false;
  let voiceSequence = 0;
  let verbSequence = 0;
  let phraseSequence = 0;
  const slots = [{}, {}];
  const voices = new Map();
  const controls = new Map();

  function event(message) {
    void csound.inputMessage(message).catch(console.error);
  }

  function setChannel(name, value) {
    if (controls.get(name) !== value) {
      controls.set(name, value);
      void csound.setControlChannel(name, value).catch(console.error);
    }
  }

  function stopNote(id) {
    event(`i -${id} 0 0`);
  }

  function applyReturn(slot, restart = false) {
    const { verb, key, args } = slot.pending;
    if (!restart && slot.active?.key === key) return;
    if (slot.active) stopNote(slot.active.id);
    const id = `${verb.number}.${String(++verbSequence).padStart(8, "0")}`;
    event(`i ${id} 0 -1 ${controls.get(verb.channel("trim"))} ${args.join(" ")}`);
    slot.active = { id, key, verb };
  }

  function update(state) {
    if (!ready) return;
    setChannel("source", Math.max(0, sources.findIndex(source => source.id === state.source)));
    setChannel("cutoff", clamp(state.cutoff, 20, context.sampleRate * .48, 2400));
    setChannel("resonance", clamp(state.resonance, 0, 1, .35));
    setChannel("drive", clamp(state.drive, 0, 4, 1.25));
    setChannel("filter", Number(Boolean(state.filter)));
    setChannel("volume", clamp(state.volume, 0, 1, .65));
    setChannel("reverb", Number(Boolean(state.reverb)));
    setChannel("mix", clamp(state.mix, 0, 1, .35));
    setChannel("preDelay", clamp(state.preDelay, 0, 500, 0));
    setChannel("reference", Number(state.algorithm === "reverbsc"));
    updateReturn(slots[0], state.a);
    updateReturn(slots[1], state.b);
  }

  function updateReturn(slot, state) {
    const { verb, params } = settings(state);
    setChannel(verb.channel("trim"), state.trim);
    verb.live.forEach(key => setChannel(verb.channel(key), params[key]));
    const args = verb.init.map(key => params[key]);
    const key = [verb.id, ...args].join(" ");
    if (slot.pending?.key === key) return;

    slot.pending = { verb, key, args };
    clearTimeout(slot.timer);
    // Convolution and tank size allocate at init. Batch slider events into a
    // single replacement while letting algorithm changes respond immediately.
    if (slot.active?.verb === verb) {
      slot.timer = setTimeout(() => { if (ready) applyReturn(slot); }, 150);
    } else {
      applyReturn(slot);
    }
  }

  async function releaseResources() {
    ready = false;
    for (const slot of slots) {
      clearTimeout(slot.timer);
      slot.active = slot.pending = undefined;
    }
    controls.clear();
    voices.clear();
    analyser?.disconnect();
    analyser = undefined;
    try {
      await csound?.terminateInstance();
    } finally {
      csound = undefined;
      if (context && context.state !== "closed") await context.close();
      context = undefined;
    }
  }

  async function initialize(state) {
    const AudioContextClass = globalThis.AudioContext ?? globalThis.webkitAudioContext;
    if (!AudioContextClass) throw new Error("Web Audio is unavailable in this browser.");
    try {
      context = new AudioContextClass({ latencyHint: "interactive" });
      onSampleRate(context.sampleRate);
      // Resume before importing the host so this call uses the play gesture.
      const resumed = context.resume();
      const [{ Csound }] = await Promise.all([import(runtime), resumed]);
      csound = await Csound({ audioContext: context, autoConnect: false, withPlugins: plugins });
      if (!csound) throw new Error("Csound could not load the instrument plugins.");
      const result = await csound.compileCSD(orchestra(context.sampleRate));
      if (result !== 0) throw new Error("Csound could not compile the instrument.");
      analyser = context.createAnalyser();
      analyser.fftSize = 2048;
      const node = await csound.getNode();
      node.connect(analyser);
      analyser.connect(context.destination);
      if ((await csound.start()) !== 0) throw new Error("Csound could not start audio.");
      ready = true;
      update(state);
      // Seed the mixer after its control channels are ready. A cold start at
      // 100% wet must stay silent until the first delayed reflections arrive.
      event(`i 90 0 -1 ${controls.get("mix") * controls.get("reverb")} ${controls.get("preDelay")} ${controls.get("reference")}`);
    } catch (error) {
      await releaseResources().catch(console.error);
      throw error;
    }
  }

  function noteOff(midi) {
    const id = voices.get(midi);
    if (id !== undefined) {
      stopNote(id);
      voices.delete(midi);
    }
  }

  return {
    start(state) {
      if (ready) {
        update(state);
        return context.resume();
      }
      if (!starting) starting = initialize(state).finally(() => { starting = undefined; });
      return starting;
    },
    update,
    playPhrase(baseNote, once) {
      // A new one-shot starts the modulation phases together. Repeats of
      // the loop and A/B changes always leave both returns ringing.
      if (once && (phraseSequence || voiceSequence) && !voices.size) {
        for (const slot of slots) {
          if (slot.active?.verb.id === "spectralverb" && controls.get("spectralverb_freeze")) continue;
          applyReturn(slot, true);
        }
      }
      setChannel("transport", ++phraseSequence);
      for (const line of phraseEvents(baseNote, phraseSequence, context.sampleRate)) event(line);
    },
    stopPhrase() {
      if (ready) setChannel("transport", 0);
    },
    noteOn(midi) {
      if (!ready || !Number.isInteger(midi) || midi < 0 || midi > 127) return;
      noteOff(midi);
      if (voices.size >= maxVoices) noteOff(voices.keys().next().value);
      const id = `10.${String(++voiceSequence).padStart(8, "0")}`;
      voices.set(midi, id);
      event(`i ${id} 0 -1 ${midi} 0`);
    },
    noteOff,
    silence() {
      for (const id of voices.values()) stopNote(id);
      voices.clear();
    },
    get analyser() {
      return analyser;
    },
    async destroy() {
      await starting?.catch(() => {});
      await releaseResources();
    },
  };
}
