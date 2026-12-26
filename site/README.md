# Plugin playground

[Open the playground](https://kunstmusik.github.io/syi-plugins/) in a recent
browser with AudioWorklet and shared WebAssembly memory. Choose Pluck, Keys,
Saw or Percussion. Start the loop or play the piano by touch, mouse or
computer keyboard. The lower octave starts at `Z` and the upper at `Q`.

Choose a plugin reverb for **A**. Press **B** for Csound's own
[`reverbsc`](https://csound.com/manual/opcodes/reverbsc/). Both receive
the same notes continuously, so you can switch halfway through a tail.
Each algorithm remembers its settings. The source, filter, Mix, Pre-delay
and master level are shared. Try Scatter's Chamber against the Reference
preset on B, then compare Long tail on both. At 100% Mix you hear only
the returns. The reference starts at feedback 0.80, cutoff 12 kHz and
pitch modulation 1. Its feedback knob stops at 0.99.

The [Juno filter](../juno60vcf/README.md) feeds one of the
[eight stereo reverbs](../reverb/README.md). Switch either effect off to
compare. Drag dials vertically or horizontally, hold Shift for fine control,
or use arrow keys. Double-click a dial to reset it. **Presets** opens the
other reverb controls, including color on the plate, halls and bloom.
**Csound code** gives the effect chain for your own mono input.

To hear a full decay, open the arrow beside **Play loop**, select **Play once**
and press play. Playback and measurement use the same 250 ms lead-in
and align each note's start and release to the nearest 32-sample Csound
block. A fresh one-shot restarts both returns
together when no keys are held. The notes stop automatically while the
reverb keeps ringing. Every reverb has a **Long tail** preset. Try 18 seconds in either
hall, 30 seconds in Bloom or a 9-second velvet noise response. The length
dial for the velvet reverbs now reaches 10 seconds. Long responses take
more memory and processing time.

**Pre-delay** shifts the stereo return by 0–500 ms while the dry signal stays
on time. Try 80 ms with Percussion for a distinct gap. Pre-delay and Mix
stay fixed when you change presets or algorithms. Reset reverb restores
0 ms and 35%. **Csound code** includes the delay when you use it.
See [the native examples](../reverb/README.md#longer-tails-and-pre-delay)
for a side-by-side comparison.

The filter's resonance stops at 0.94 to keep the loop below self-oscillation.
Changing size or velvet noise parameters starts a new return with a short
crossfade. Notes are synthesized locally. The first play gesture loads
`@csound/browser` 7.0.0 from jsDelivr and the two plugin binaries from
the site. No audio input or microphone permission is required.

## Wet levels

**Wet matched** means the same total wet energy for the eight-note phrase.
The measurement sums squared samples across both channels before pre-delay,
Mix and output saturation. Each trim sets that energy to half the energy
of the filtered dry phrase. Gain stays fixed as the notes decay. The
same measurement also works with the filter off. A bright short tail and
a soft long one can still differ in perceived loudness, and individual
notes or repeated loops can produce different levels.

The 40 presets have [measured trims](trims.mjs) for each of the four
sources at 44.1 and 48 kHz, octave 3, with the initial Juno settings.
After changing the octave, filter or reverb controls, press **Match wet
levels**. A background worker renders the phrase locally for each side
that needs measuring. This also works at other device sample rates.
The active trim appears as `iWetTrim` in **Csound code**. For a different
input in your own orchestra, adjust this value by ear.

The [measurement](match.mjs) includes the tail until an additional second
contributes less than one millionth of the accumulated wet energy, with
a 65-second limit. For velvet noise it waits through the response length.
After a DSP, preset, source or phrase change, run `npm --prefix wasm run
calibrate` with the rebuilt modules. Run `npm --prefix wasm run test:levels`
to re-render all 320 combinations and check each against the target within
0.05 dB. CI also runs this check before publishing.

## Local preview

From the repository root, use the [WASM build prerequisites](../wasm/README.md#build-from-source).

```sh
npm ci --prefix wasm --ignore-scripts
npm --prefix wasm run build
npm --prefix wasm run site
python3 -m http.server 8000 --bind 127.0.0.1 --directory build-wasm/site
```

Open [localhost:8000](http://localhost:8000/). After changing HTML, CSS or
JavaScript, repeat the site step and refresh. Rebuild WASM after DSP changes.

## Verification and publishing

Run `node wasm/tests/site.test.mjs` with Chrome installed. Set `CHROME_BIN`
to its executable if it is outside `/usr/bin/google-chrome`. The test serves
the staged files under the project subdirectory. It uses the matching npm
host locally, measures Web Audio output and checks the requested plugin URLs.
Set `SITE_URL=https://kunstmusik.github.io/syi-plugins/` to exercise the
deployed site and CDN instead.

The [WASM workflow](../.github/workflows/build-wasm.yml) builds all three
plugins and keeps the original CI archive. The separate [site build](../wasm/site.py)
copies only the listed web assets, Juno, reverb and dependency notices to
`build-wasm/site/`. The browser test runs before deployment. Pushes to
`main` and manual workflow runs on `main` publish to GitHub Pages.
Pull requests exercise the build and tests without publishing.
