# juno60vcf

The [Apache-2.0 grant](../LICENSE.md) covers the native library, example
and tests. The [research collection](research/README.md) is excluded.

Csound 7 native opcode implementing a reduced Juno-60 VCF model: four buffered
linear OTA stages, TPT integrators, and saturating nonlinear resonance feedback.
Each instance owns its state and uses an internal polyphase half-band FIR
resampler for 2x and 4x oversampling. No UDO, external library, or call-site
interpolation is needed.

The independent UDO and its circuit/derivation references are
retained in [tests/reference/juno60_filter.udo](tests/reference/juno60_filter.udo).

The [research notes](research/README.md) collect circuit derivations, calibration
studies, measurement scripts/results and standalone reference voice fixtures.

## Opcode

The last three arguments are optional. Cutoff, resonance and drive each
accept audio- or control-rate signals. This call uses an audio-rate cutoff
and control-rate resonance and drive.

```csound
aOut = juno60vcf(aIn, aCutoff, kResonance, kDrive, iFeedbackScale, iOversample, iWarmStart)
```

- `aIn` supplies the audio. Saturation levels follow the orchestra's `0dbfs`.
- `aCutoff` or `kCutoff` sets the frequency in Hz. Pass the full cutoff
  command. The opcode clamps it to `0.1 .. 0.49*sr*iOversample` at the
  caller's sample rate to protect its internal Nyquist limit.
- `kResonance` or `aResonance` spans `0 .. 1`. Self-oscillation
  starts near 0.952 with the model's provisional feedback calibration.
- `kDrive` or `aDrive` sets the input gain. Negative values clamp to zero.
- `iFeedbackScale` multiplies the saturation level and defaults to 1.
- `iOversample` selects 1×, 2× or 4× oversampling. Omitting it or passing
  0 selects 4×. Use 2 to reduce CPU cost with
  more aliasing at high cutoff, or 1 to disable internal oversampling.
- `iWarmStart` defaults to 1. This initializes an unexcited filter above
  oscillation onset near its settled oscillation state. Use 0 for a cold start.

For a cutoff sweep with the default oversampling and warm start, use the
following inside an instrument. The [full example](examples/Juno60Native.csd)
also exercises resonance, drive and self-oscillation.

```csound
aSource = vco2(0.15, 110)
aCutoff = expseg:a(80, p3/2, 30000, p3/2, 80)
aFiltered = juno60vcf(aSource, aCutoff, 0.55, 1)
aOut = aFiltered * linen:a(0.35, 0.02, p3, 0.05)
out(aOut, aOut)
```

K-rate controls are interpolated over each host block, and audio-rate controls
are evaluated at the caller rate and held across the 2 or 4 oversampled
sub-samples. Warm initialization uses harmonic balance and introduces no ongoing
noise or per-note pre-roll. Below onset, an unexcited filter remains silent;
cold mode retains zero state until excited. Retain the instance and gate a VCA
after the filter to preserve oscillation between notes.

The 2x and 4x polyphase half-band FIR paths have 24 and 29 caller samples of
impulse delay, respectively (23 and 28 samples of pure converter delay). For an
external VCA, align its control with `delay(aVca, 29/sr)` (or `24/sr` at 2x) and
keep the voice alive to flush the delay and control tail. At 1x, converter delay
is zero.

The model assumes ideal buffers and linear filter-stage OTAs. Driven input and
output feedback mix inside the same saturation:
`u = x - K*L*tanh((y - c*x)/L)`, with `c ≈ 0.307762`. At panel maximum `K=4.2`,
the default `L=2.217661865*0dbfs` sets nominal settled oscillation amplitude to
`0dbfs`, matching a pulse of +/-`0dbfs` under Roland's relative TP4 service
calibration. This is a common relative scale, not an input limiter. Hardware
recordings are still needed to validate the full model and startup behavior.
Oversampling reduces nonlinear aliasing; ultrasonic oscillation is removed by
the output converter, and higher nonlinear harmonics can still alias.

## Build and verify

From the repository root, follow the [build instructions](../README.md#build):

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target juno60vcf --parallel
ctest --test-dir build -R '^juno60vcf$' --output-on-failure
```

The Csound SDK must match the host's version and precision. Csound is accessed
through the plugin function table and is not linked directly. All filter and
resampler state and calculations use `cs_double`; audio I/O buffers use
`cs_float`.

## Resampling History and Tradeoffs

Earlier versions of `juno60vcf` used `libsamplerate` (`SRC_SINC_MEDIUM_QUALITY`)
to upsample a 4-channel interleaved stream (`aIn`, `xCutoff`, `xResonance`,
`xDrive`) and downsample the filtered output. While accurate, general-purpose
arbitrary-ratio sinc conversion dominated polyphonic CPU usage (~80% of total
voice time at 4x oversampling). It was replaced with a fixed-ratio polyphase
half-band FIR cascade (a 47-tap / 12-pair Stage 1 filter for 1x $\leftrightarrow$ 2x
and a 23-tap / 6-pair Stage 2 filter for 2x $\leftrightarrow$ 4x, Kaiser window
$\beta = 10.0$), reducing total voice CPU time by ~4.8× at both 2x and 4x.

Key tradeoffs and behavioral differences compared to the `libsamplerate` path:

- **Frequency response**: Both resamplers are linear-phase symmetric FIR filters
  with zero phase distortion and ruler-flat audible passbands (`< 0.0002 dB`
  ripple up to $0.3125 f_s$). Deep stopband rejection above $0.68 f_s$ (which
  guards against ultrasonic harmonics folding below $14\text{ kHz}$) is slightly
  stronger in the half-band filter ($100\text{–}129\text{ dB}$ vs
  $\sim 97\text{ dB}$). The half-band filter has a slightly wider transition
  band near Nyquist, rolling off gently above $17.5\text{ kHz}$ (at
  $44.1\text{–}48\text{ kHz}$) to $-6\text{ dB}$ one-way ($-12\text{ dB}$
  round-trip) at $0.5 f_s$, whereas the longer 94-sample sinc filter stayed flat
  closer to $20\text{ kHz}$.
- **Latency and pre-ringing**: Impulse delay drops from 94 caller samples
  ($2.13\text{ ms}$ at $44.1\text{ kHz}$) to 29 samples at 4x ($0.66\text{ ms}$)
  and 24 samples at 2x ($0.54\text{ ms}$), with a proportional $\sim 3.2\times$
  reduction in linear-phase pre-ringing before sharp transients.
- **Control signal handling**: Only `aIn` is passed through the half-band FIR.
  Control signals (`xCutoff`, `xResonance`, `xDrive`) bypass the audio resampler,
  eliminating Gibbs ringing/overshoot on fast envelope steps and avoiding 75% of
  per-subsample `tan()` evaluations at 4x (50% at 2x). Holding audio-rate
  `xCutoff` across the 2 or 4 sub-samples of each caller frame is transparent
  for envelopes and LFOs, with the tradeoff that high-frequency audio-rate
  filter FM is stepped at the 1x caller rate rather than bandlimited at 4x.
- **Precision and note-on overhead**: Replacing `libsamplerate` removes the
  32-bit `float` ABI conversion boundary, keeping the entire signal path in
  64-bit `cs_double` with exact IEEE-754 unity DC gain, and eliminates per-note
  heap allocations (`AuxAlloc` / `src_new`) and 256-frame silence priming on
  note initialization.

The checks compare the native core against the included independent UDO and
analytic responses. They cover oversampling, cutoff bounds, silence,
oscillation, nonlinear drive, block sizes, `0dbfs` scaling, sample-accurate note
boundaries, and invalid arguments. Temporary WAV files and isolated plugin
search paths ensure they exercise the binary passed to the script.

## Audition and benchmark

On macOS, from the repository root:

```sh
CS_USER_PLUGINDIR="$PWD/build/juno60vcf" csound --opcode-lib=build/juno60vcf/juno60vcf.dylib juno60vcf/examples/Juno60Native.csd
python3 juno60vcf/tests/check_juno60vcf.py build/juno60vcf/juno60vcf.dylib --benchmark
```

Use `.so` on Linux or `.dll` on Windows, adjusting for the build configuration
directory when applicable. The example contains cutoff, resonance, drive, and
self-oscillation sweeps. Add `--smacro:LEVEL_REFERENCES=1` to the Csound command
to play the pulse, noise, and resonance level references instead.

An already installed opcode with the same name may shadow a new build.
`CS_USER_PLUGINDIR` above points Csound at the new module. The checks additionally
isolate `OPCODE7DIR` and `OPCODE7DIR64`. To use the library in Blue, run
`make -C build install` from the repository root and restart Blue; see the
[install instructions](../README.md#install). For manual installation on macOS,
copy to a temporary filename and rename it over the destination to avoid stale
code-signature caching. CMake's install target was verified to replace the old
library's inode as well.
