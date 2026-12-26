// SPDX-License-Identifier: Apache-2.0
import { plugins, runtime } from "./audio.mjs";
import { measure } from "./match.mjs";

// The pinned browser bundle also reads window in its offline entry point.
globalThis.window = self;

// Offline only. The live AudioWorklet continues playing while we measure.
async function match({ pending, sampleRate }) {
  const { libcsound } = await import(runtime);
  const withPlugins = await Promise.all(plugins.map(async url => {
    const response = await fetch(url);
    if (!response.ok) throw new Error(`Cannot load ${url}`);
    return new Uint8Array(await response.arrayBuffer());
  }));
  const api = await libcsound({ withPlugins });
  return pending.map(({ key, probe }) => {
    const { gain } = measure(api, probe, sampleRate);
    return [key, Number(gain.toFixed(7))];
  });
}

self.onmessage = ({ data }) => match(data).then(
  result => self.postMessage({ result }),
  error => self.postMessage({ error: error.message || String(error) }),
);
