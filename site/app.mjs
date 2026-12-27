// SPDX-License-Identifier: Apache-2.0
import { createEngine, exampleCode } from "./audio.mjs";
import { algorithms, filterControls, phrase, referenceInput, sources } from "./patches.mjs";
import { trims } from "./trims.mjs";
import { createDisplay } from "./display.mjs";

const $ = id => document.getElementById(id);
let sampleRate = 48000;
const engine = createEngine(rate => { sampleRate = rate; change(); });
const display = createDisplay($("scope"));
const mix = { key: "mix", label: "Mix", min: 0, max: 1, step: .01, value: .35 };
const preDelay = { key: "preDelay", label: "Pre-delay", min: 0, max: 500, step: 1, unit: "ms", value: 0 };
let algorithm = algorithms[0];
const selections = Object.fromEntries(algorithms.map(a => [a.id, {
  algorithm: a.id, params: { ...a.presets[0].params }, trim: 1,
}]));
const state = {
  ...referenceInput,
  source: sources[0].id, volume: .65, reverb: true, mix: mix.value, preDelay: preDelay.value,
  algorithm: algorithm.id, a: selections[algorithm.id], b: selections.reverbsc,
  get params() { return selections[this.algorithm].params; },
  set params(values) {
    selections[this.algorithm].params = values;
    selections[this.algorithm].frozen = false;
  },
};

const measured = new Map();
let worker, pending = [];
function presetIndex(patch, params) {
  return patch.presets.findIndex(p => patch.controls.every(c => p.params[c.key] === params[c.key]));
}

function refreshTrims() {
  const { source, filter, cutoff, resonance, drive, octave } = state;
  const standard = Object.keys(referenceInput).every(key => state[key] === referenceInput[key]);
  const column = sources.findIndex(s => s.id === source);
  const needed = [];
  for (const voice of [state.a, state.b]) {
    if (voice.frozen) continue;
    const { algorithm: id, params } = voice;
    const index = presetIndex(algorithms.find(a => a.id === id), params);
    if (index >= 0 && standard && trims[sampleRate]) {
      voice.trim = trims[sampleRate][id][index][column];
    } else {
      const probe = { algorithm: id, params, source, filter, cutoff, resonance, drive, octave };
      const key = JSON.stringify([sampleRate, probe]);
      if (measured.has(key)) voice.trim = measured.get(key);
      else {
        // Keep the last measured trim during edits. Never follow live note levels.
        if (index >= 0) voice.trim = (trims[sampleRate] ?? trims[48000])[id][index][column];
        needed.push({ key, probe });
      }
    }
  }
  if (worker && (needed.length !== pending.length || needed.some((p, i) => p.key !== pending[i].key))) {
    worker.terminate();
    worker = null;
  }
  pending = needed;
  const matched = !pending.length && !state.a.frozen;
  const button = $("match");
  button.dataset.matched = matched;
  button.textContent = state.a.frozen ? "Level held" : matched ? "Wet matched" : worker ? "Matching…" : "Match wet levels";
  button.disabled = matched || !!worker || !!state.a.frozen;
  button.title = state.a.frozen ? "Release the held spectrum to match the decaying returns"
    : matched ? "Same stereo wet energy for the eight-note phrase" : "Measure this phrase and match the two returns";
}

$("match").onclick = async () => {
  // An audio gesture reveals the actual device rate, including before the first note.
  if (!await startAudio() || !pending.length || worker) return;
  worker = new Worker(new URL("./match-worker.mjs", import.meta.url), { type: "module" });
  worker.onmessage = ({ data }) => {
    if (data.error) return worker.onerror(data);
    for (const [key, trim] of data.result) measured.set(key, trim);
    worker.terminate();
    worker = null;
    change();
  };
  worker.onerror = error => {
    console.error(error.message ?? error.error);
    worker.terminate();
    worker = null;
    refreshTrims();
    $("match").textContent = "Retry match";
  };
  worker.postMessage({ sampleRate, pending });
  refreshTrims();
};

function showFreeze() {
  const button = $("freeze");
  button.hidden = state.algorithm !== "spectralverb" && !state.a.frozen;
  button.disabled = !state.reverb || !engine.analyser;
  button.setAttribute("aria-pressed", Boolean(state.a.frozen));
  button.textContent = state.a.frozen ? "Release" : "Freeze";
  button.title = state.a.frozen ? "Resume the decay and admit new notes" : "Play a note, then hold its ringing spectrum";
}

$("freeze").onclick = () => {
  state.a.frozen = !state.a.frozen;
  change();
};

function change() {
  showFreeze();
  refreshTrims();
  engine.update(state);
  display.update(state);
}

function options(select, items) {
  select.replaceChildren(...items.map(({ id, label }) => new Option(label, id)));
}
options($("source"), sources);
$("source").onchange = e => { state.source = e.target.value; change(); };
options($("algorithm"), algorithms);
function listen(id) {
  algorithm = algorithms.find(a => a.id === id);
  const reference = id === "reverbsc";
  if (!reference) {
    if (state.a.algorithm !== id) state.a.frozen = false;
    state.a = selections[id];
    $("listen-a").querySelector("span").textContent = algorithm.label;
  }
  $("listen-a").setAttribute("aria-pressed", !reference);
  $("listen-b").setAttribute("aria-pressed", reference);
  $("algorithm").value = id;
  state.algorithm = algorithm.id;
  renderReverb();
  change();
}
$("algorithm").onchange = e => listen(e.target.value);
$("listen-a").onclick = () => listen(state.a.algorithm);
$("listen-b").onclick = () => listen("reverbsc");

for (const name of ["filter", "reverb"]) {
  const toggle = $(`${name}-on`);
  toggle.onclick = () => {
    state[name] = !state[name];
    if (!state.reverb) state.a.frozen = false;
    toggle.setAttribute("aria-checked", state[name]);
    toggle.title = `${state[name] ? "Bypass" : "Enable"} ${name}`;
    $(name).classList.toggle("bypassed", !state[name]);
    change();
  };
}

function format(control, value) {
  if (control.options) return control.options[value];
  if (control.unit === "Hz" && value >= 1000) return `${(value / 1000).toFixed(2)} kHz`;
  if (!control.unit && control.max === 1) return `${Math.round(value * 100)}%`;
  return `${value.toFixed(control.step === 1 ? 0 : 2)}${control.unit ? " " + control.unit : ""}`;
}

function fraction({ min, max, log }, value) {
  return log ? Math.log(value / min) / Math.log(max / min) : (value - min) / (max - min);
}

function quantize({ min, max, step }, value) {
  const nearest = min + Math.round((value - min) / step) * step;
  return Math.max(min, Math.min(max, Number(nearest.toFixed(4))));
}

function fromFraction(control, f) {
  const { log, min, max } = control;
  return quantize(control, log ? min * (max / min) ** f : min + f * (max - min));
}

// One 270-degree scale for all dials. Each represents a native parameter,
// with a logarithmic drag curve for pitch, density and long decays.
const ticks = Array.from({ length: 31 }, (_, i) =>
  `<path transform="rotate(${i * 9 - 135} 50 50)" d="M50 2v${i % 5 ? 2 : 4}"/>`).join("");

function dial(control, values) {
  const { key, label, min, max, step } = control;
  const group = document.createElement("div");
  group.className = "control";
  group.innerHTML = `
    <div class="dial" role="slider" tabindex="0" aria-label="${label}" aria-valuemin="${min}" aria-valuemax="${max}">
      <svg class="arc" aria-hidden="true" viewBox="0 0 100 100">
        <g class="ticks">${ticks}</g>
        <path d="M21 79a41 41 0 1 1 58 0"/>
        <path d="M21 79a41 41 0 1 1 58 0" class="amount" pathLength="100"/>
      </svg>
      <div class="cap"><span class="needle"></span></div>
    </div>
    <span class="name">${label}</span><output></output>`;
  const knob = group.querySelector(".dial");
  const arc = group.querySelector(".amount");
  const readout = group.querySelector("output");
  knob.title = `${label} · Drag to adjust, double-click to reset`;
  function paint() {
    const value = values[key];
    const f = fraction(control, value);
    arc.style.strokeDasharray = `${100 * f} 100`;
    knob.style.setProperty("--angle", `${270 * f - 135}deg`);
    readout.textContent = format(control, value);
    knob.setAttribute("aria-valuenow", value);
    knob.setAttribute("aria-valuetext", readout.textContent);
  }
  function set(value) {
    values[key] = value;
    paint();
    change();
  }
  let start;
  knob.onpointerdown = e => {
    if (e.button !== 0 || !e.isPrimary) return;
    knob.setPointerCapture(e.pointerId);
    start = { x: e.clientX, y: e.clientY, f: fraction(control, values[key]), fine: e.shiftKey };
    knob.focus({ preventScroll: true });
  };
  knob.onpointermove = e => {
    if (!knob.hasPointerCapture(e.pointerId)) return;
    const distance = start.y - e.clientY + e.clientX - start.x;
    set(fromFraction(control, start.f + distance / (start.fine ? 700 : 155)));
  };
  knob.ondblclick = () => set(control.value);
  knob.onkeydown = e => {
    const dir = { ArrowUp: 1, ArrowRight: 1, ArrowDown: -1, ArrowLeft: -1, PageUp: 10, PageDown: -10 }[e.key];
    if (e.key === "Home") set(min);
    else if (e.key === "End") set(max);
    else if (dir) {
      const inc = e.shiftKey ? step : Math.max(step, control.log ? values[key] * .04 : (max - min) / 100);
      set(quantize(control, values[key] + dir * inc));
    } else return;
    e.preventDefault();
  };
  paint();
  return group;
}

function renderFilter() {
  $("filter-dials").replaceChildren(...filterControls.map(c => dial(c, state)));
}
function renderReverb() {
  $("reverb-dials").replaceChildren(
    ...algorithm.controls.slice(0, 3).map(c => dial(c, state.params)), dial(preDelay, state), dial(mix, state));
}
$("reset-filter").onclick = () => {
  for (const c of filterControls) state[c.key] = c.value;
  renderFilter();
  change();
};
$("reset-verb").onclick = () => {
  state.params = { ...algorithm.presets[0].params };
  state.mix = mix.value;
  state.preDelay = preDelay.value;
  renderReverb();
  change();
};
renderFilter();
renderReverb();
change();

let previousLevel = state.volume;
function level(value) {
  if (state.volume) previousLevel = state.volume;
  state.volume = value;
  $("level").value = Math.round(value * 100);
  $("level").style.setProperty("--pct", `${$("level").value}%`);
  $("mute-toggle").querySelector("use").setAttribute("href", value ? "#volume" : "#mute");
  $("mute-toggle").title = value ? "Mute" : "Unmute";
  $("mute-toggle").setAttribute("aria-label", $("mute-toggle").title);
  change();
}
$("level").oninput = e => level(Number(e.target.value) / 100);
$("mute-toggle").onclick = () => level(state.volume ? 0 : previousLevel);
level(state.volume);

// Multiple pointers, typing keys and the loop can hold the same note.
const held = new Map();
const keys = [];
const shortcuts = "zsxdcvgbhnjmq2w3er5t6y7ui";
const names = ["C", "C♯", "D", "D♯", "E", "F", "F♯", "G", "G♯", "A", "A♯", "B"];
let starting;
function pitch(index) {
  return 12 * (state.octave + 1) + index;
}
function sound(index) {
  engine.noteOn(pitch(index));
  keys[index].classList.add("active");
  display.play(engine.analyser);
}
function release(id) {
  const index = held.get(id);
  if (index === undefined) return;
  held.delete(id);
  if (![...held.values()].includes(index)) {
    keys[index].classList.remove("active");
    engine.noteOff(pitch(index));
  }
}

function startAudio() {
  if (starting) return starting;
  $("error").hidden = true;
  if (!engine.analyser) $("engine-status").textContent = "Loading audio…";
  starting = engine.start(state).then(() => {
    $("engine-status").textContent = "";
    showFreeze();
    return true;
  }).catch(error => {
    console.error(error);
    $("engine-status").textContent = "";
    $("error").textContent = "Audio could not start. Check your connection and try again in a current browser with Web Audio enabled.";
    $("error").hidden = false;
    stopAll();
    return false;
  }).finally(() => { starting = undefined; });
  return starting;
}

let firstTap;
async function press(id, index) {
  if (held.get(id) === index) return;
  release(id);
  held.set(id, index);
  keys[index].classList.add("active");
  const pending = !engine.analyser;
  const tap = { id, index };
  if (pending) firstTap = tap;
  if (!await startAudio()) return;
  if (held.get(id) === index) sound(index);
  else if (pending && firstTap === tap && !held.size && !document.hidden) {
    // A quick first tap should still sound after the host finishes loading.
    firstTap = undefined;
    held.set(tap, index);
    sound(index);
    setTimeout(() => release(tap), 230);
  }
}

const keybed = $("keybed");
function keyboard() {
  const { octave } = state;
  $("octave").textContent = octave;
  $("up").disabled = octave === 5;
  $("down").disabled = octave === 1;
  let white = 0;
  for (let i = 0; i < shortcuts.length; i++) {
    const key = document.createElement("button");
    const name = names[i % 12] + (octave + Math.floor(i / 12));
    key.setAttribute("aria-label", `${name} (${shortcuts[i].toUpperCase()})`);
    key.className = "key";
    key.dataset.index = i;
    key.textContent = shortcuts[i].toUpperCase();
    if (i > 12) key.classList.add("extra-key");
    if (name.includes("♯")) {
      key.classList.add("black");
      key.style.setProperty("--place", white);
    } else white++;
    if (i % 12 === 0) {
      const small = document.createElement("small");
      small.textContent = name;
      key.append(small);
    }
    key.onkeydown = e => {
      if (e.key === " " || e.key === "Enter") {
        e.preventDefault();
        if (!e.repeat) press("focused", i);
      }
    };
    key.onkeyup = e => {
      if (e.key === " " || e.key === "Enter") release("focused");
    };
    key.onblur = () => release("focused");
    key.onclick = e => {
      if (e.detail === 0) {
        press("assist", i);
        setTimeout(() => release("assist"), 400);
      }
    };
    keys[i] = key;
  }
  keybed.replaceChildren(...keys);
}
keyboard();
function shiftOctave(by) {
  stopAll();
  state.octave = Math.min(5, Math.max(1, state.octave + by));
  keyboard();
  change();
}
$("down").onclick = () => shiftOctave(-1);
$("up").onclick = () => shiftOctave(1);

keybed.onpointerdown = e => {
  const key = e.target.closest(".key");
  if (!key || e.button !== 0) return;
  e.preventDefault();
  keybed.setPointerCapture(e.pointerId);
  press(e.pointerId, Number(key.dataset.index));
};
keybed.onpointermove = e => {
  if (!keybed.hasPointerCapture(e.pointerId)) return;
  const key = document.elementFromPoint(e.clientX, e.clientY)?.closest(".key");
  if (key) press(e.pointerId, Number(key.dataset.index));
  else release(e.pointerId);
};
keybed.onlostpointercapture = keybed.onpointercancel = keybed.onpointerup = e => release(e.pointerId);
window.addEventListener("keydown", e => {
  if (e.metaKey || e.altKey || e.ctrlKey || e.repeat || e.defaultPrevented ||
      e.target.closest("select, input, dialog")) return;
  const index = shortcuts.indexOf(e.key.toLowerCase());
  if (index >= 0) {
    e.preventDefault();
    press(e.code, index);
  }
});
window.addEventListener("keyup", e => release(e.code));

// Repeat a broken chord with a rest for the end of the reverb tail.
let loopTimer, gateTimer;
let looping = false;
function playbackLabel() {
  const once = $("mode").value === "once";
  $("loop").querySelector("span").textContent = looping
    ? (once ? "Stop" : "Stop loop") : (once ? "Play once" : "Play loop");
}
$("mode").onchange = playbackLabel;
function setLoop(on) {
  looping = on;
  $("loop").setAttribute("aria-pressed", on);
  $("loop").querySelector("use").setAttribute("href", on ? "#stop" : "#play");
  playbackLabel();
  if (!on) {
    clearTimeout(loopTimer);
    clearTimeout(gateTimer);
    engine.stopPhrase();
    release("loop");
  }
}
let loopGeneration = 0;
$("loop").onclick = async () => {
  const generation = ++loopGeneration;
  setLoop(!looping);
  if (!looping || !await startAudio() || !looping || generation !== loopGeneration) return;
  const { steps, spacing, gate, lead } = phrase;
  function playPass(once = false) {
    engine.playPhrase(pitch(0), once);
    loopTimer = setTimeout(() => step(0), lead);
  }
  // Csound times the notes. Browser timers only light the keys and
  // request another pass during the rest at the end of the phrase.
  function step(i) {
    if (!looping) return;
    const index = steps[i];
    held.set("loop", index);
    keys[index].classList.add("active");
    display.play(engine.analyser);
    const last = i === steps.length - 1;
    gateTimer = setTimeout(() => {
      release("loop");
      if (last && $("mode").value === "once") setLoop(false);
    }, gate);
    loopTimer = last ? setTimeout(playPass, 1575 - lead) : setTimeout(() => step(i + 1), spacing);
  }
  playPass($("mode").value === "once");
};
function stopAll() {
  setLoop(false);
  if (state.a.frozen) {
    state.a.frozen = false;
    change();
  }
  firstTap = undefined;
  for (const id of held.keys()) release(id);
  engine.silence();
}
window.addEventListener("blur", () => {
  firstTap = undefined;
  for (const id of held.keys()) if (id !== "loop") release(id);
});
document.addEventListener("visibilitychange", () => { if (document.hidden) stopAll(); });
window.addEventListener("pagehide", () => { stopAll(); engine.destroy(); });

const panel = $("panel");
const content = $("panel-content");
function showPanel(title, html) {
  $("panel-title").textContent = title;
  content.innerHTML = html;
  panel.showModal();
}
$("close-panel").onclick = () => panel.close();
panel.onclick = e => {
  if (e.target === panel) {
    const rect = panel.getBoundingClientRect();
    if (e.clientX < rect.left || e.clientX > rect.right || e.clientY < rect.top || e.clientY > rect.bottom) panel.close();
  }
};
$("guide").onclick = () => showPanel("How to play", `
  <p>Choose a sound beside <strong>Play loop</strong>. Use its arrow to select <strong>Play once</strong> and let the tail ring out. You can also tap the piano or use your computer keyboard. The lower octave starts at <kbd>Z</kbd>, the upper at <kbd>Q</kbd>.</p>
  <p>Drag a knob up or right to turn it up. Hold Shift for fine adjustments. You can also focus a dial and press the arrow keys. Double-click to reset it.</p>
  <p>The sound passes through the <strong>Juno-60 filter</strong> first, then into the stereo reverb. Switch either one off to compare it with the original.</p>
  <p>Choose a reverb for <strong>A</strong> and switch to <strong>B</strong> for Csound’s built-in <strong>reverbsc</strong>. Both hear the same notes and keep ringing. Turn Mix to 100% to isolate the two returns.</p>
  <p><strong>Wet matched</strong> means the eight-note phrase has the same total wet energy on both sides. After editing a sound, choose <strong>Match wet levels</strong> to measure it again. Short and long tails can still differ in perceived loudness.</p>
  <p>Try <strong>Spectral</strong> with Keys. Press <strong>Freeze</strong> while a chord rings, play over it, then press <strong>Release</strong>. The held sound keeps its last gain. For <strong>Spring</strong>, compare Straight and Drip with Percussion to hear the chirp.</p>
  <p>Open <strong>Presets</strong> with the sliders icon and try <strong>Long tail</strong> or the 1970s and 1980s hall colors. <strong>Pre-delay</strong> separates the return from the dry sound by up to 500 ms. Changing room size, FFT size, seed, spring travel or velvet noise parameters rebuilds the tail.</p>
  <p><a href="https://github.com/kunstmusik/syi-plugins/tree/main/juno60vcf" target="_blank" rel="noopener">Filter reference</a> · <a href="https://github.com/kunstmusik/syi-plugins/tree/main/reverb" target="_blank" rel="noopener">Reverb reference</a></p>`);
$("licenses").onclick = () => showPanel("Licenses", `
  <p>Juno and reverb by Steven Yi. <a href="./licenses/LICENSES/Apache-2.0.txt" target="_blank">Apache License 2.0</a> · <a href="./licenses/NOTICE.txt" target="_blank">Notices</a></p>
  <p><a href="https://github.com/csound/csound/tree/67fc4649e57396bebae029249e789911b6483981/platform/wasm-wasi" target="_blank" rel="noopener">Csound 7.0.0</a> runs in your browser. <a href="./licenses/LICENSES/LGPL-2.1.txt" target="_blank">LGPL 2.1</a></p>
  <p><a href="https://github.com/kunstmusik/syi-plugins/blob/main/wasm/THIRD_PARTY.md" target="_blank" rel="noopener">WASI dependencies</a> · <a href="./licenses/Space-Grotesk.txt" target="_blank">Space Grotesk font license</a></p>`);
$("show-code").onclick = () => {
  showPanel("Csound code", `<p>Use these settings with a mono input named <strong>aIn</strong> in Csound 7. Move any global tables above the instrument.</p>
    <pre></pre><button class="primary">Copy code</button>`);
  const code = content.querySelector("pre");
  code.textContent = exampleCode({ ...state, trim: selections[algorithm.id].trim });
  content.querySelector("button").onclick = async e => {
    const button = e.currentTarget;
    try {
      await navigator.clipboard.writeText(code.textContent);
      button.textContent = "Copied";
    } catch {
      window.getSelection().selectAllChildren(code);
      button.textContent = "Code selected. Copy with your keyboard.";
    }
  };
};

$("settings").onclick = () => {
  showPanel(algorithm.label, `<p><strong>${algorithm.id}</strong> · ${algorithm.description}</p>
    <label class="field"><span>Preset</span><select id="preset"></select></label>`);
  const presets = $("preset");
  options(presets, algorithm.presets.map(({ label }, id) => ({ id, label })));
  const custom = new Option("Custom", "custom");
  custom.disabled = true;
  presets.add(custom);
  const fields = [];
  function refresh() {
    const current = presetIndex(algorithm, state.params);
    presets.value = current === -1 ? "custom" : String(current);
    fields.forEach(f => f());
    renderReverb();
    change();
  }
  presets.onchange = () => {
    state.params = { ...algorithm.presets[presets.selectedIndex].params };
    refresh();
  };
  for (const control of algorithm.controls) {
    const { key, label, options: choices } = control;
    const field = document.createElement("label");
    field.className = "field";
    field.innerHTML = `<span>${label}</span>`;
    const input = document.createElement(choices ? "select" : "input");
    field.append(input);
    if (choices) {
      choices.forEach((choice, i) => input.add(new Option(choice, i)));
      input.onchange = () => {
        if (key === "window") state.a.frozen = false;
        state.params[key] = Number(input.value);
        refresh();
      };
      fields.push(() => { input.value = state.params[key]; });
    } else {
      const output = document.createElement("output");
      field.append(output);
      Object.assign(input, {type: "range", min: 0, max: 1000, step: 1});
      input.oninput = () => {
        if (key === "seed") state.a.frozen = false;
        state.params[key] = fromFraction(control, input.value / 1000);
        refresh();
      };
      fields.push(() => {
        const value = state.params[key];
        input.value = Math.round(fraction(control, value) * 1000);
        input.style.setProperty("--pct", `${Number(input.value) / 10}%`);
        output.textContent = format(control, value);
        input.setAttribute("aria-valuetext", output.textContent);
      });
    }
    content.append(field);
  }
  refresh();
};
