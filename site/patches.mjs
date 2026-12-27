// SPDX-License-Identifier: Apache-2.0

export const sources = [
  { id: "pluck", label: "Pluck" },
  { id: "keys", label: "Keys" },
  { id: "saw", label: "Saw" },
  { id: "percussion", label: "Percussion" },
];

// The player and the wet-level measurements use the same eight-note gesture.
export const phrase = { steps: [0, 7, 12, 15, 19, 14, 7, 10], lead: 250, spacing: 325, gate: 255 };
export const filterControls = [
  { key: "cutoff", label: "Cutoff", min: 40, max: 18000, log: true, step: 1, value: 2400, unit: "Hz" },
  { key: "resonance", label: "Resonance", min: 0, max: .94, step: .01, value: .35 },
  { key: "drive", label: "Drive", min: .1, max: 4, step: .01, value: 1.25, unit: "×" },
];
export const referenceInput = {
  octave: 3, filter: true, ...Object.fromEntries(filterControls.map(c => [c.key, c.value])),
};

function dial(key, label, min = 0, max = 1, step = .01, unit = "", log = false) {
  return { key, label, min, max, step, unit, log };
}

function choice(key, label, options) {
  return { ...dial(key, label, 0, options.length - 1, 1), options };
}

// The first voicing also supplies each knob's initial position.
function patch(id, label, description, controls, rows) {
  const presets = rows.map(([label, ...values]) => ({
    label,
    params: Object.fromEntries(controls.map(({ key }, i) => [key, values[i]])),
  }));
  return {
    id, label, description, presets,
    controls: controls.map(control => ({ ...control, value: presets[0].params[control.key] })),
  };
}

const decay = dial("rt60", "Decay", .15, 60, .01, "s", true);
const depth = dial("depth", "Depth", 0, 5, .01, "ms");
const size = dial("size", "Size", .4, 2);
const color = choice("color", "Color", ["Modern", "1980s", "1970s", "Dark", "Warm"]);
const velvet = [
  dial("seconds", "Length", .1, 10, .01, "s", true),
  dial("density", "Density", 500, 8000, 50, "Hz", true),
];
const seed = dial("seed", "Seed", 1, 999, 1);
const contour = choice("contour", "Envelope", ["Decay", "Bloom", "Reverse", "Gate"]);
const tone = choice("tone", "Brightness", ["Fading", "Bright", "Dark", "Rising"]);

export const algorithms = [
  // Hall settings from reverb/examples/LushHall.csd and WanderHall.csd.
  patch("lushhall", "Lush Hall", "A slow-building hall with eight independent chorus voices.", [
    decay, dial("bass", "Bass", .25, 3, .01, "×"), dial("high", "Treble", .05, 1, .01, "×"),
    dial("rate", "Rate", 0, 3, .01, "Hz"), depth, size, color,
  ], [
    ["Modern", 3.2, 1.15, .85, .33, .75, 1, 0],
    ["Small wood", 1.5, 1.2, .5, .19, .25, .62, 2],
    ["Wide chorus", 3.6, 1.05, .8, .6, 2.5, 1.1, 1],
    ["Deep bass", 4.6, 1.6, .39, .17, 1.1, 1.45, 2],
    ["Bright concert", 7, 1.02, .9, .29, 1.9, 1.7, 1],
    ["Long tail", 18, 1.1, .67, .16, 1.45, 1.65, 0],
  ]),
  patch("wanderhall", "Wander Hall", "Drifting reflections with a sculptable rise into the tail.", [
    decay, dial("damping", "Damping"), dial("spin", "Spin", 0, 3, .01, "Hz"),
    { ...depth, key: "wander", label: "Wander" }, dial("shape", "Shape"),
    dial("spread", "Spread", 0, 400, 1, "ms"), size, color,
  ], [
    ["Modern", 3.2, .15, .65, 1.3, .61, 105, 1, 0],
    ["Front row", 1.5, .5, .2, .45, .08, 32, .65, 2],
    ["Fast drift", 3.6, .2, 2.2, 4, .45, 115, 1.1, 1],
    ["Late swell", 5.2, .48, .48, 1.8, .96, 380, 1.4, 2],
    ["Slow drift", 7.2, .21, .68, 3.4, .78, 260, 1.7, 1],
    ["Long tail", 18, .22, .38, 2.4, .74, 220, 1.65, 0],
  ]),
  patch("dplate", "D Plate", "Dense, bright reflections from two intertwined delay tanks.", [
    dial("decay", "Decay"), dial("damping", "Damping"), dial("diffusion", "Diffusion"),
    dial("bandwidth", "Bandwidth"), dial("depth", "Depth"), color,
  ], [
    ["Polished", .78, .35, .75, .98, .35, 0],
    ["Brushed", .57, .48, .85, .74, .16, 4],
    ["Silver", .91, .19, .93, 1, .62, 1],
    ["Long tail", .97, .27, .88, .96, .45, 0],
  ]),
  patch("bloomverb", "Bloom", "Each note swells into a long, diffuse wash.", [
    { ...decay, min: .5 }, dial("attack", "Attack", 0, 4, .01, "s"), dial("diffusion", "Diffusion"),
    dial("rate", "Rate", 0, 2, .01, "Hz"), dial("depth", "Depth"), color,
  ], [
    ["Cloud", 9, .65, .78, .17, .45, 0],
    ["Mist", 3, .15, .9, .35, .25, 4],
    ["Glacier", 16, 1.7, .85, .09, .6, 3],
    ["Long tail", 30, 2, .9, .12, .7, 0],
  ]),
  patch("spectralverb", "Spectral", "Freeze a ringing chord, play over it and release. Larger FFT windows bring out individual pitches. Gate shortens quiet partials first.", [
    decay, dial("high", "Treble", .05, 1.5, .01, "×"), dial("width", "Width"),
    dial("gate", "Gate"), choice("window", "FFT size", ["512", "1024", "2048", "4096", "8192"]), seed,
  ], [
    ["Open", 2.8, .7, 1, 0, 2, 101],
    ["Short window", 2.8, .7, 1, 0, 0, 101],
    ["Long window", 2.8, .7, 1, 0, 4, 101],
    ["Dark center", 4, .1, .1, 0, 3, 101],
    ["Gated", 2, .7, 1, 1, 2, 101],
    ["Long tail", 18, .8, 1, 0, 3, 101],
  ]),
  patch("springverb", "Spring", "Two coupled springs. Raise dispersion for a chirping attack, travel time for more space between echoes and drive for input saturation.", [
    { ...decay, max: 15 }, dial("dispersion", "Dispersion"), dial("damping", "Damping"),
    dial("drive", "Drive"), dial("travel", "Travel", 10, 100, 1, "ms"),
  ], [
    ["Drip", 2.5, .96, .15, 0, 40],
    ["Straight", 2.5, 0, .15, 0, 40],
    ["Long travel", 2.5, .96, .15, 0, 85],
    ["Damped", 2.5, .96, .93, 0, 40],
    ["Driven", 2.5, .96, .15, 1, 40],
    ["Small amp", .95, .36, .48, .28, 22],
    ["Long tail", 10, .68, .4, .17, 42],
  ]),
  patch("scatterverb", "Scatter", "Moving feedback paths with independent low and high decay.", [
    { ...decay, min: .1 }, { ...decay, key: "high", label: "Treble", min: .1 },
    dial("motion", "Motion"), { ...size, min: .25 },
  ], [
    ["Chamber", 2.6, 1.3, .5, 1],
    ["Closet", .55, .3, .12, .35],
    ["Vortex", 8, 5, .9, 1.6],
    ["Long tail", 18, 11, .5, 1.55],
  ]),
  patch("dvnverb", "DVN", "Velvet noise grows sparser and darker as the sound fades.", [
    ...velvet, dial("brightness", "Brightness"), seed,
  ], [
    ["Velvet", 1.8, 2000, .5, 101],
    ["Grain", .75, 850, .2, 54],
    ["Glass", 2.5, 5000, .93, 198],
    ["Long tail", 9, 3200, .68, 101],
  ]),
  patch("edvnverb", "EDVN", "Separate gain and brightness curves shape each reflection train.", [
    ...velvet, seed, contour, tone,
  ], [
    ["Soft rise", 2, 2200, 101, 1, 0],
    ["Reverse", 1, 3500, 111, 2, 3],
    ["Gated", .5, 4200, 94, 3, 1],
    ["Long tail", 9, 2200, 101, 0, 0],
  ]),
  patch("bdvnverb", "BDVN", "Paired velvet pulses spread the highs first as width increases.", [
    ...velvet, dial("width", "Width", 0, 10, .01, "ms"), seed, contour, tone,
    choice("mode", "Method", ["Offset", "Mid / side"]),
  ], [
    ["Open", 1.8, 2200, 1.7, 101, 0, 0, 0],
    ["Focused", 1, 3200, .4, 53, 0, 1, 1],
    ["Panorama", 2.4, 2600, 6.7, 34, 1, 3, 1],
    ["Long tail", 9, 2200, 1.7, 101, 0, 0, 0],
  ]),
  patch("reverbsc", "reverbsc", "Csound’s built-in eight-delay reverb. Feedback sets the length, cutoff darkens the repeats and pitch controls the random delay modulation.", [
    dial("feedback", "Feedback", .1, .99), dial("cutoff", "Hi-cut", 200, 20000, 1, "Hz", true),
    dial("pitch", "Pitch", 0, 4, .01, "×"),
  ], [
    ["Reference", .8, 12000, 1],
    ["Small room", .6, 8500, .25],
    ["Dark hall", .9, 4300, .6],
    ["Long tail", .97, 11000, 1],
  ]),
];
