// SPDX-License-Identifier: Apache-2.0
import assert from "node:assert/strict";
import { once } from "node:events";
import { readFile } from "node:fs/promises";
import { createServer } from "node:http";
import { extname } from "node:path";
import test from "node:test";
import { fileURLToPath } from "node:url";
import { chromium } from "playwright-core";
import { measurementScore } from "../../site/audio.mjs";
import { algorithms, phrase, referenceInput } from "../../site/patches.mjs";

const runtime = "https://cdn.jsdelivr.net/npm/@csound/browser@7.0.0/dist/csound.js";
const types = {
  ".html": "text/html",
  ".css": "text/css",
  ".mjs": "text/javascript",
  ".svg": "image/svg+xml",
  ".woff2": "font/woff2",
  ".wasm": "application/wasm",
};

// Match project Pages hosting, including the subdirectory and absence of COOP/COEP.
async function serveSite(t) {
  const prefix = "/syi-plugins/";
  const root = new URL("../../build-wasm/site/", import.meta.url);
  const server = createServer(async (request, response) => {
    const { pathname } = new URL(request.url, "http://127.0.0.1");
    const file = pathname === prefix ? "index.html" : pathname.slice(prefix.length);
    if (!pathname.startsWith(prefix) || !/^[\w.-]+(?:\/[\w.-]+)*$/.test(file) || file.includes("..")) {
      return response.writeHead(404).end();
    }
    try {
      const bytes = await readFile(new URL(file, root));
      response.writeHead(200, { "Content-Type": types[extname(file)] ?? "text/plain" }).end(bytes);
    } catch {
      response.writeHead(404).end();
    }
  });
  server.listen(0, "127.0.0.1");
  await once(server, "listening");
  t.after(() => server.close());
  return `http://127.0.0.1:${server.address().port}${prefix}`;
}

// Observe the scope's real time-domain samples without replacing the audio graph.
function observeAudio() {
  const create = AudioContext.prototype.createAnalyser;
  AudioContext.prototype.createAnalyser = function () {
    const analyser = create.call(this);
    const start = this.currentTime;
    window.audioSeconds = () => this.currentTime - start;
    window.hasSignal = () => {
      const samples = new Float32Array(analyser.fftSize);
      analyser.getFloatTimeDomainData(samples);
      return samples.every(Number.isFinite) && samples.some(value => Math.abs(value) > .0001);
    };
    return analyser;
  };
}

test("the comparison phrase puts each note edge on the nearest Csound block", () => {
  const state = { ...referenceInput, algorithm: "reverbsc", source: "pluck" };
  for (const rate of [44100, 48000, 96000]) {
    const { csd } = measurementScore(state, rate);
    const block = Number(csd.match(/^ksmps = (\d+)/m)[1]) / rate;
    const notes = csd.match(/^i10 .+$/gm);
    assert.equal(notes.length, phrase.steps.length);
    for (const [i, note] of notes.entries()) {
      const [, start, duration] = note.split(" ").map(Number);
      const ms = phrase.lead + i * phrase.spacing;
      for (const [time, target] of [[start, ms], [start + duration, ms + phrase.gate]]) {
        const nearest = Math.round(time / block) * block;
        assert.ok(Math.abs(time - nearest) < 1e-9, `${rate} Hz, note ${i + 1} falls between blocks`);
        assert.ok(Math.abs(time - target / 1000) <= block / 2 + 1e-9, `${rate} Hz, note ${i + 1} drifted`);
      }
    }
  }
});

test("play the Csound instrument under a project URL", async t => {
  const url = process.env.SITE_URL || await serveSite(t);
  const browser = await chromium.launch({ executablePath: process.env.CHROME_BIN || "/usr/bin/google-chrome" });
  t.after(() => browser.close());
  const page = await browser.newPage();
  page.setDefaultTimeout(15000);
  const errors = [];
  const modules = new Set();
  page.on("pageerror", error => errors.push(error.message));
  page.on("console", message => {
    if (message.type() === "error") console.error(message.text());
  });
  page.on("request", request => {
    if (new URL(request.url()).pathname.endsWith(".wasm")) modules.add(request.url());
  });
  if (!process.env.SITE_URL) {
    const bundle = new URL("../node_modules/@csound/browser/dist/csound.js", import.meta.url);
    await page.route(runtime, route => route.fulfill({
      path: fileURLToPath(bundle),
      contentType: "text/javascript",
      headers: { "Access-Control-Allow-Origin": "*" },
    }));
  }
  await page.addInitScript(observeAudio);
  await page.goto(url);
  assert.equal(await page.evaluate(() => crossOriginIsolated), false);
  const base = page.url();
  await page.selectOption("#source", "saw");
  assert.equal(await page.inputValue("#source"), "saw");
  const preDelay = page.getByRole("slider", { name: "Pre-delay" });
  const mix = page.getByRole("slider", { name: "Mix" });
  await preDelay.press("End");
  await mix.press("End");
  await page.locator("#keybed button").first().hover();
  await page.mouse.down();
  await page.waitForFunction(() => window.hasSignal?.() || !document.querySelector("#error").hidden);
  assert.equal(await page.locator("#error").isVisible(), false, await page.textContent("#error"));
  assert.ok(await page.evaluate(() => window.audioSeconds() >= .5), "dry signal leaked through on startup");
  await page.mouse.up();
  await page.click("#reset-verb");

  // Check that a released key eventually goes quiet with the reverb bypassed.
  await page.click("#reverb-on");
  await page.waitForFunction(() => !window.hasSignal());
  await page.keyboard.down("z");
  await page.waitForFunction(() => window.hasSignal());
  await page.keyboard.up("z");
  await page.waitForFunction(() => !window.hasSignal());
  // Stop halfway through the first note. No queued note should retrigger
  // during the following three beats with the reverb bypassed.
  await page.click("#loop");
  await page.waitForFunction(() => window.hasSignal());
  await page.click("#loop");
  await page.waitForFunction(() => !window.hasSignal());
  assert.ok(await page.evaluate(async () => {
    const end = window.audioSeconds() + 1;
    while (window.audioSeconds() < end) {
      if (window.hasSignal()) return false;
      await new Promise(requestAnimationFrame);
    }
    return true;
  }), "queued note played after Stop");
  await page.click("#reverb-on");

  const cutoff = page.getByRole("slider", { name: "Cutoff" });
  await cutoff.press("ArrowRight");
  assert.ok(Number(await cutoff.getAttribute("aria-valuenow")) > 2400);
  await page.click("#reset-filter");
  assert.equal(await cutoff.getAttribute("aria-valuenow"), "2400");

  await page.click("#loop");
  await page.waitForSelector('#loop[aria-pressed="true"]');
  // Keep the chosen patch sounding on A, and independently edit B.
  await page.getByRole("slider", { name: "Decay" }).press("ArrowRight");
  const edited = await page.getByRole("slider", { name: "Decay" }).getAttribute("aria-valuenow");
  await page.click("#listen-b");
  assert.equal(await page.inputValue("#algorithm"), "reverbsc");
  const feedback = page.getByRole("slider", { name: "Feedback" });
  await feedback.press("ArrowRight");
  assert.equal(await feedback.getAttribute("aria-valuenow"), "0.81");
  await page.click("#match");
  await page.waitForSelector('#match[data-matched="true"]');
  await page.click("#show-code");
  const reference = await page.locator("dialog[open] pre").innerText();
  assert.match(reference, /reverbsc\(aSend, aSend, 0\.81, min\(12000, sr \* \.49\), sr, 1\)/);
  assert.match(reference, /iWetTrim = 0\.\d+/);
  await page.click("#close-panel");
  await page.click("#listen-a");
  assert.equal(await page.inputValue("#algorithm"), "lushhall");
  assert.equal(await page.getByRole("slider", { name: "Decay" }).getAttribute("aria-valuenow"), edited);
  await page.click("#listen-b");
  assert.equal(await feedback.getAttribute("aria-valuenow"), "0.81");
  assert.equal(await page.getAttribute("#match", "data-matched"), "true");
  await page.click("#reset-verb");
  await page.click("#listen-a");
  await page.click("#reset-verb");
  for (const { id } of algorithms) {
    await page.selectOption("#algorithm", id);
    assert.equal(await page.inputValue("#algorithm"), id);
    assert.equal(await page.getAttribute("#match", "data-matched"), "true");
  }
  for (const id of ["filter-on", "reverb-on"]) {
    const toggle = page.locator(`#${id}[role=switch]`);
    for (const checked of ["false", "true"]) {
      await toggle.click();
      assert.equal(await toggle.getAttribute("aria-checked"), checked);
    }
  }
  await page.selectOption("#algorithm", "dplate");
  await page.click("#settings");
  await page.selectOption("#preset", { index: 1 });
  await page.click("#close-panel");
  await page.click("#show-code");
  const code = await page.locator("dialog[open] pre").innerText();
  assert.match(code, /aSend = juno60vcf\(aSend,/);
  assert.match(code, /aWetL, aWetR = dplate\(aSend, 0\.57, 0\.48,/);
  await page.click("#close-panel");
  await page.waitForFunction(() => window.hasSignal());
  await page.click("#loop");
  await page.waitForSelector('#loop[aria-pressed="false"]');

  // A short gate should fall silent quickly, except during an explicit hold.
  await page.selectOption("#algorithm", "spectralverb");
  await page.click("#settings");
  await page.selectOption("#preset", { label: "Gated" });
  await page.click("#close-panel");
  await mix.press("End");
  await page.keyboard.down("z");
  const now = () => page.evaluate(() => window.audioSeconds());
  await page.waitForFunction(t => window.audioSeconds() > t && window.hasSignal(), (await now()) + .4);
  await page.click("#freeze");
  await page.keyboard.up("z");
  assert.equal(await page.getAttribute("#freeze", "aria-pressed"), "true");
  assert.equal(await page.getAttribute("#match", "data-matched"), "false");
  assert.ok(await page.isDisabled("#match"));
  const captured = await now();
  await page.click("#listen-b");
  await page.click("#listen-a");
  await page.waitForFunction(t => window.audioSeconds() > t, captured + 2.2);
  assert.ok(await page.evaluate(() => window.hasSignal()), "lost held spectrum");
  await page.setViewportSize({ width: 320, height: 800 });
  assert.ok(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth));
  await page.click("#freeze");
  await page.waitForFunction(() => !window.hasSignal());
  assert.equal(await page.getAttribute("#match", "data-matched"), "true");
  await page.setViewportSize({ width: 1280, height: 900 });
  await page.getByRole("slider", { name: "Width" }).press("Home");
  await page.click("#match");
  await page.waitForSelector('#match[data-matched="true"]');
  await page.click("#show-code");
  assert.match(await page.locator("dialog[open] pre").innerText(),
    /spectralverb\(aSend, 2, 0\.7, 0, kFreeze, 1, 2048, 101\)/);
  await page.click("#close-panel");
  await page.selectOption("#algorithm", "springverb");
  assert.ok(await page.isHidden("#freeze"));
  await page.getByRole("slider", { name: "Dispersion" }).press("ArrowLeft");
  await page.click("#match");
  await page.waitForSelector('#match[data-matched="true"]');
  await page.click("#show-code");
  assert.match(await page.locator("dialog[open] pre").innerText(),
    /springverb\(aSend, 2\.5, 0\.95, 0\.15, 0, 40\)/);
  await page.click("#close-panel");
  await page.click("#reset-verb");

  // Play a single phrase, then leave the engine running for the return.
  await preDelay.press("End");
  await page.selectOption("#algorithm", "lushhall");
  await page.click("#settings");
  await page.selectOption("#preset", { label: "Long tail" });
  await page.click("#close-panel");
  assert.equal(await preDelay.getAttribute("aria-valuenow"), "500");
  await mix.press("End");
  await page.click("#show-code");
  const delayed = await page.locator("dialog[open] pre").innerText();
  assert.match(delayed, /lushhall\(aSend, aSend, 18,/);
  assert.match(delayed, /iPreDelay = 500 \/ 1000/);
  await page.click("#close-panel");
  await page.selectOption("#mode", "once");
  await page.click("#loop");
  await page.waitForSelector('#loop[aria-pressed="true"]');
  await page.waitForSelector('#loop[aria-pressed="false"]');
  assert.equal(await page.locator("#keybed .active").count(), 0);
  await page.waitForFunction(() => window.hasSignal());
  // Switch after note-off. B should already have a tail of its own.
  await page.click("#listen-b");
  const afterFade = await page.evaluate(() => window.audioSeconds() + .2);
  await page.waitForFunction(t => window.audioSeconds() >= t, afterFade);
  assert.ok(await page.evaluate(() => window.hasSignal()), "missing reverbsc tail");
  await page.click("#listen-a");
  await page.click("#reset-verb");
  assert.equal(await preDelay.getAttribute("aria-valuenow"), "0");

  for (const width of [320, 390, 768]) {
    await page.setViewportSize({ width, height: 812 });
    assert.ok(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth), `overflow at ${width}px`);
  }
  const expected = ["juno60vcf", "reverb"].map(name => new URL(`plugins/${name}.wasm`, base).href);
  assert.deepEqual([...modules].sort(), expected);
  assert.deepEqual(errors, []);
});
