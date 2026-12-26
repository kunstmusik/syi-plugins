# Plugin playground

[Open the playground](https://kunstmusik.github.io/syi-plugins/) in a recent
browser with AudioWorklet and shared WebAssembly memory. Choose Pluck, Keys,
Saw or Percussion. Start the loop or play the piano by touch, mouse or
computer keyboard. The lower octave starts at `Z` and the upper at `Q`.

The [Juno filter](../juno60vcf/README.md) feeds one of the
[eight stereo reverbs](../reverb/README.md). Switch either effect off to
compare. Drag dials vertically or horizontally, hold Shift for fine control,
or use arrow keys. Double-click a dial to reset it. **Presets** opens the
other reverb controls, including color on the plate, halls and bloom.
**Csound code** gives the effect chain for your own mono input.

The filter's resonance stops at 0.94 to keep the loop below self-oscillation.
Changing size or velvet noise parameters starts a new return with a short
crossfade. Notes are synthesized locally. The first play gesture loads
`@csound/browser` 7.0.0 from jsDelivr and the two plugin binaries from
the site. No audio input or microphone permission is required.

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
