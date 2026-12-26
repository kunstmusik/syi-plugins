// SPDX-License-Identifier: Apache-2.0

// A bundle of phase-shifted curves. The two layers follow the filter and
// reverb controls, with motion driven by the measured output envelope.
export function createDisplay(canvas) {
  const ctx = canvas.getContext("2d");
  const reduced = matchMedia("(prefers-reduced-motion: reduce)");
  const samples = new Float32Array(2048);
  let state, width, height, frame, analyser;
  let level = 0, phase = 0, previous = 0;

  function draw() {
    if (!width || !state) return;
    ctx.clearRect(0, 0, width, height);
    const origin = width < 570 ? width * .54 : Math.min(width * .52, 425);
    const span = width - origin;
    const pitch = state.filter ? Math.log2(state.cutoff / 2400) * .3 : 0;
    const tail = state.reverb ? state.mix : 0;
    const scale = height * (width < 570 ? .69 : 1);
    for (const wet of [false, true]) {
      const count = wet ? 32 : 48;
      const ink = ctx.createLinearGradient(origin, 0, width, 0);
      const color = wet ? "255,177,121" : "157,225,255";
      ink.addColorStop(0, `rgba(${color},0)`);
      ink.addColorStop(width < 570 ? .43 : .25, `rgba(${color},.35)`);
      ink.addColorStop(.65, wet ? "#ffb485" : "#b4edff");
      ink.addColorStop(1, wet ? "#ffdec1" : "#7ea7ff");
      ctx.strokeStyle = ink;
      ctx.lineWidth = wet ? 1.15 : 1;
      for (let line = 0; line < count; line++) {
        const t = line / (count - 1);
        const twist = t - .5;
        ctx.globalAlpha = (wet ? .6 + .35 * t : .32 + .58 * t) * (wet ? (state.reverb ? .9 : .14) : (state.filter ? 1 : .35));
        ctx.beginPath();
        const steps = Math.ceil(span / 2);
        for (let j = 0; j <= steps; j++) {
          const x = j / steps;
          const center = wet ? .69 : .55;
          const d = x - center - twist * .16;
          const envelope = Math.exp(-d * d * (wet ? 11 - 5 * tail : 10));
          const p = (wet ? 13 : 15) * d + .38 * Math.sin(phase + twist) + pitch;
          const curve = wet
            ? .20 * Math.sin(p - .8 + twist) + .10 * Math.sin(2 * p + t) - .2 * twist + .02
            : -.32 * Math.cos(p - .2 - twist) + .105 * Math.cos(1.9 * p + 1.9 * t) + .2 * twist;
          const ripple = Math.sin((x * 30 + twist * 3) + phase) * level * .04;
          const y = height * .53 + scale * envelope * (curve * (.94 + level * .21) + ripple);
          ctx.lineTo(origin + x * span, y);
        }
        ctx.stroke();
      }
    }
    ctx.globalAlpha = 1;
  }

  function animate(time) {
    frame = undefined;
    if (reduced.matches) return;
    analyser.getFloatTimeDomainData(samples);
    let power = 0;
    for (const x of samples) power += x * x;
    const rms = Math.sqrt(power / samples.length);
    const dt = Math.min(.05, (time - previous) / 1000);
    previous = time;
    level = Math.max(level * Math.exp(-dt * 5), Math.min(1, rms * 23));
    phase += (1 + level * 4) * dt;
    draw();
    if (level > .003) frame = requestAnimationFrame(animate);
  }

  new ResizeObserver(() => {
    const ratio = Math.min(devicePixelRatio, 2);
    width = canvas.clientWidth;
    height = canvas.clientHeight;
    canvas.width = width * ratio;
    canvas.height = height * ratio;
    ctx.setTransform(ratio, 0, 0, ratio, 0, 0);
    draw();
  }).observe(canvas);

  return {
    update(value) { state = value; draw(); },
    play(node) {
      if (!node || reduced.matches) return;
      analyser = node;
      level = Math.max(level, .16);
      if (!frame) frame = requestAnimationFrame(animate);
    },
  };
}
