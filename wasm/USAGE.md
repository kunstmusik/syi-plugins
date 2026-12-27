# Csound 7 browser plugins

These are double-precision side modules for [@csound/browser 7.0.0](https://www.npmjs.com/package/@csound/browser/v/7.0.0).
The host provides the engine, shared memory and function table. Load the
modules your orchestra uses.

**Licensing** — Apache-2.0 covers reverb and juno60vcf. The included spatial
plugin has unresolved redistribution rights and is excluded from the
Apache-2.0 grant. See `LICENSE.md`, `NOTICE` and `BUILD-INFO.json` in the ZIP.

| File | Csound opcodes |
| --- | --- |
| [juno60vcf.wasm](https://github.com/kunstmusik/syi-plugins/tree/main/juno60vcf) | `juno60vcf` |
| [reverb.wasm](https://github.com/kunstmusik/syi-plugins/tree/main/reverb) | `scatterverb`, `dplate`, `lushhall`, `wanderhall`, `bloomverb`, `spectralverb`, `springverb`, `dvnverb`, `edvnverb`, `bdvnverb` |
| [spatial.wasm](https://github.com/kunstmusik/syi-plugins/tree/main/spatial) | `spatial_*` opcodes for Ambisonics, reflections, Doppler, mixing and binaural output |

## Play a filtered noise burst through a plate

Install `npm install --save-exact @csound/browser@7.0.0` in a browser project
that bundles ES modules. This example uses `juno60vcf.wasm` and `reverb.wasm`.
Copy them to the app's static `/plugins/` directory. Serve them from the same origin with MIME type
`application/wasm`. Run the following from a module with a button
`<button id="play">Play</button>` in the page.

```js
import { Csound } from "@csound/browser";

document.querySelector("#play").onclick = async () => {
  const csound = await Csound({
    withPlugins: ["/plugins/juno60vcf.wasm", "/plugins/reverb.wasm"],
  });
  try {
    const context = await csound.getAudioContext();
    await context.resume();
    const csd = `<CsoundSynthesizer>
<CsOptions>
-odac -d -m0
</CsOptions>
<CsInstruments>
sr = ${context.sampleRate}
ksmps = 32
nchnls = 2
0dbfs = 1
instr 1
  aEnv = linseg:a(0, .002, 1, .09, 0, p3-.092, 0)
  aDry = juno60vcf(rand:a(.2) * aEnv, 3200, .45, 1)
  aL, aR = dplate(aDry, .70, .30, .94, .8, .45)
  out(.5*aDry + aL, .5*aDry + aR)
endin
</CsInstruments>
<CsScore>
i1 0 3
</CsScore>
</CsoundSynthesizer>`;
    if (await csound.compileCSD(csd) !== 0) throw new Error("CSD compilation failed");
    const ended = new Promise(resolve => csound.addListener("realtimePerformanceEnded", resolve));
    await csound.start();
    await ended;
  } finally {
    await csound.terminateInstance();
  }
};
```

All ten reverb opcodes return wet stereo audio. Mix the dry signal separately.
Keep the instrument running through the decay, as the example does.

For an orchestra that also uses spatial opcodes, copy `spatial.wasm` to
the same directory and add `"/plugins/spatial.wasm"` to `withPlugins`
when creating the Csound instance.

Use HTTPS or localhost with AudioWorklet, shared WebAssembly memory and
standard Wasm exception handling. The default single-worklet mode needs no
isolation headers. For the shared worker mode (`useWorker: true`, `useSAB: true`),
enable cross-origin isolation, for example with
`Cross-Origin-Opener-Policy: same-origin` and
`Cross-Origin-Embedder-Policy: require-corp`. See the
[Csound browser host guide](https://github.com/csound/csound/blob/67fc4649e57396bebae029249e789911b6483981/platform/wasm-wasi/browser/README.md#realtime-init).

The archive includes `BUILD-INFO.json` with versions and SHA-256 digests,
`LICENSE.md`, `NOTICE`, `LICENSES/`, `THIRD_PARTY.md` and `third-party/`.
Keep the licenses and notices with copies. The host is a separate install.
See the [build and test guide](https://github.com/kunstmusik/syi-plugins/tree/main/wasm)
for SDK compatibility and local rebuilds.
