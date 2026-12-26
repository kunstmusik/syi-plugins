// SPDX-License-Identifier: Apache-2.0
import { measurementScore } from "./audio.mjs";

// Stereo energy in one-second windows. Count the entire attack, and stop
// when the last window contributes less than one millionth of the total.
export function measure(api, state, sampleRate) {
  const { csd, channels } = measurementScore(state, sampleRate);
  const cs = api.csoundCreate();
  try {
    if (api.csoundCompileCSD(cs, csd) || api.csoundStart(cs)) throw new Error("Cannot start wet measurement");
    for (const [key, value] of Object.entries(channels)) api.csoundSetControlChannel(cs, key, value);
    const frames = api.csoundGetKsmps(cs);
    const address = api.csoundGetSpout(cs);
    const memory = api.getMemory();
    let wet = 0, dry = 0, peak = 0;
    const seconds = Math.ceil(4 + (state.params.seconds ?? 0));
    for (let t = 1; t <= 65; t++) {
      const previous = wet;
      for (let block = 0; block < Math.ceil(sampleRate / frames); block++) {
        if (api.csoundPerformKsmps(cs)) throw new Error("Wet measurement stopped early");
        const samples = new Float64Array(memory.buffer, address, frames * 4);
        for (let i = 0; i < samples.length; i += 4) {
          wet += samples[i] ** 2 + samples[i + 1] ** 2;
          dry += samples[i + 2] ** 2 + samples[i + 3] ** 2;
          peak = Math.max(peak, Math.abs(samples[i]), Math.abs(samples[i + 1]));
        }
      }
      if (t >= seconds && wet - previous <= wet * 1e-6) break;
    }
    if (!(wet > 0 && dry > 0 && Number.isFinite(wet + dry))) throw new Error("Invalid wet measurement");
    // Half the dry energy gives roughly the previous reference level and
    // leaves headroom when a player combines both signals.
    return { wet, dry, peak, gain: Math.sqrt(.5 * dry / wet) };
  } finally {
    api.csoundDestroy(cs);
  }
}
