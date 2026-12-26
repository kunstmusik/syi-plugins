# Dark velvet noise reverbs for Csound 7

**Implemented, December 2026.** The [native generators](../src/dvn.c) share
a [partitioned FFT convolver](../../common/stereo_convolution.c) with
`spatial_binaural`. The [audition examples](../README.md#audition-the-velvet-noise-variations)
demonstrate the 2022 sound, six extended DVN envelopes and two ways of
controlling interaural coherence. A feedback hybrid remains an experiment.

## What the existing project gives us

Review of `~/work/csound/dvn-reverb`, commit `9d463de` plus the local changes
to `orc/dvn_reverb.orc` and its README. The project contains three working
designs and a planned fourth.

| Existing instrument | What to carry forward |
| --- | --- |
| `fvn_reverb` | Segments of filtered velvet noise and allpass smoothing. Useful for comparing how smoothly the spectrum changes between segments. |
| `vn_fdn_reverb` | Short velvet-noise filters around a 16-line feedback network. Useful as a comparison for the hybrid below. Both this and FVN predate dark velvet noise. |
| `dvn_reverb` | A mono send, two deterministic pulse patterns, widening pulses and declining density. The checked-in version builds impulse responses for `ftconv`. The working copy computes sparse convolution directly and shares a leaky running sum across all pulses of the same width. |
| Planned `nonexp_dvn_reverb` | The unfinished 2024 milestone. The archive includes Fagerström's [MATLAB model](https://github.com/Ion3rik/dark-velvet-noise-reverb/tree/42b0d481314ada82cdbaa1428160fd5b40caf0ba/matlab) with mono and binaural fitting examples. We can design envelopes by hand before adding offline fitting. |

The working UDO snapshots density, length and brightness at initialization.
Only mix changes during performance. Length maps to a 0.90–2.20 s impulse
response. Its envelope advances by pulse number while the pulses get farther
apart. Treat length as duration, since it does not specify a measured RT60.
Width is in samples, so the same brightness setting changes character with
sample rate. The first reference test should use 48 kHz. For new presets,
scale widths with sample rate and retain the grid-spacing limit.

### Can we keep the sound and change how it runs?

Yes for the fixed schedule tested. On macOS with Csound 7.1 double precision,
48 kHz and ksmps 32, both versions passed `csound -n tests/dvn_syntax.csd`.
The 0.75 s harness took 35.65 s with the working UDO and 2.14 s with the
committed version. Its nominal tail lasts 2.044 s, so it ends too soon to
verify a full decay.

For a separate one-second test I replaced the excitation with a unit impulse
and used `dvn_reverb(aClick, 1, .5, 0, .5)` in temporary copies. This gives a
0.9 s schedule. I captured stereo raw doubles and compared the overlapping
samples after dropping the first 256 frames from the partitioned render.

| Comparison | Peak absolute error L | Peak absolute error R |
| --- | ---: | ---: |
| Committed output scaled by 500/540 against working output | 1.11e−16 | 0.415 |
| Committed generator with the working gain and right-channel densities | 8.33e−17 | 1.11e−16 |

The committed right channel multiplies the start and end densities by 0.98
and 1.03. The working copy uses the same density schedule on both channels
and separate seeds (101 and 211). Matching those settings explains the
difference. For a fixed schedule, each running sum produces a short, slightly
decaying rectangle. Adding those rectangles into a table once is a simple
way to build the response. Check the last pulse explicitly when it extends
past the nominal table length.

The unmodified DSP paths took 0.85 s for partitioned rendering and 20.80 s
for streaming in that impulse test, including startup and initialization.
These are single UDO measurements. A 256-sample partition adds about
5.33 ms at 48 kHz.

### Native reference check

In a separate one-second render, the native equivalent was
`dvnverb(aClick, .9, 1950, .5, 101)`. The maximum difference from the
working UDO across the aligned stereo samples was 1.39e−16. This includes
the original DC blocker. The native implementation took about 0.11 s
including process startup and file output, compared with 20.85 s for
the streaming UDO in that run. This does not measure worst-case live
initialization time. The [integration test](../tests/check_dvn.py)
retains reference samples from the render.

For the original density and length controls, use
`iDensity = 2000 * (.8 + .35 * iDensityCtl)` and
`iSeconds = .9 + 1.3 * iLengthCtl`. The native generator rounds the
duration to the nearest sample, scales pulse widths and leakage for
sample rate and keeps the final rectangle and DC-blocking tail intact.

## Implemented variations

### 1. Classic DVN — a compact reference

Follow [Dark Velvet Noise, Figs. 6, 8 and 9](https://research.aalto.fi/en/publications/dark-velvet-noise/).
Start with narrow signed pulses. Widen them progressively and lower their
density so the high end falls away. Keep the original UDO's controls and
seeds in a test fixture. Expose seconds, density, brightness and seed on a
wet-only native return. Try a snare or a short noise burst to hear when a
low density starts to sound like separate grains.

### 2. Extended DVN — the main compositional instrument

Follow [Non-Exponential Reverberation Modeling Using Dark Velvet Noise](https://doi.org/10.17743/jaes.2022.0138),
especially the [routing and envelope examples](https://arxiv.org/abs/2403.20090).
Each signed pulse gets a gain and one filter from a small bank. Normalize
filter energy and favor filters that have gone unused for longer, weighted
by the current spectral target. This reduces clumping. Begin with a bank
of low-pass colors, including an unfiltered choice. A brightness curve can
interpolate the routing weights. More complex spectra can come from fitted
presets later.

The implementation uses eight double-pole low-pass impulse responses
and one unfiltered pulse. The brightness value selects weights for two
adjacent choices. The filters are a small hand-designed dictionary for
synthesis. Fitting measured rooms is outside the current implementation.

Use two Csound function tables sampled over **elapsed time in the response**.
Every incoming sound gets its own envelope through convolution, even when
notes overlap. The following are presets for one opcode.

| Preset | Gain over time | Brightness over time | Musical use |
| --- | --- | --- | --- |
| Coupled rooms | Fall 18 dB in 300 ms, then another 42 dB over 3 s | Darken quickly, then level out | A short apparent room with a hall audible behind it |
| Bloom | Rise from −40 dB to 0 dB in 400 ms, then fade over 3 s | Darken throughout | Let an attack come through before the return swells |
| Reverse | Rise for 750 ms and cut off with a short taper | Keep darkening or brighten toward the cut | A causal swell after each attack. Pre-echo before a note requires scheduling ahead. |
| Gated | Hold for 300 ms, then fade in 10 ms | Stay bright | A fixed-length percussion tail that does not retrigger a shared gate |
| Brightening | Fall steadily for 3 s | Move from muffled to open | Reveal high partials as the sound recedes |
| Double bloom | Two peaks separated by a trough | Dark first peak, bright second peak | Two overlapping spaces from one excitation |

The two opcodes have these signatures.

```csound
; Mono send, stereo wet return. The seed fixes the pulse pattern.
aL, aR = dvnverb(aSend, iSeconds, iDensity, iBrightness, iSeed)
aL, aR = edvnverb(aSend, iSeconds, iGainDbTable, iBrightnessTable, iDensity, iSeed)
```

Use pulses/second for density (initial density in the classic model),
0–1 for brightness, and dB for the amplitude curve. Read the tables at
initialization. For live morphing, prepare two returns and crossfade.
Changing a running return also changes previously excited tails. For
natural spillover, crossfade the sends and let the old return finish.

### 3. Binaural DVN — width by frequency and response age

Jon Fagerström, Nils Meyer-Kahlen, Sebastian J. Schlecht and Vesa Välimäki,
[Binaural Dark Velvet Noise Reverberator](https://research.aalto.fi/en/publications/binaural-dark-velvet-noise-reverberator/)
(DAFx24, §§2.2, 3 and 4.4) describe interaural timing jitter and
frequency-dependent mixing. This implementation uses the same parametric
width target for both. It synthesizes a diffuse stereo field. There is no
HRTF, head tracking, direction model or fitted room measurement.

```csound
aL, aR = bdvnverb(aSend, iSeconds, iGainDbTable, iBrightnessTable, iDensity, iSeed, iWidthMs, iMode, iWidthTable)
```

`iMode` and `iWidthTable` are optional and default to 0.
`iWidthMs` gives the largest allowed positive or negative displacement.
A width table multiplies it by a value from zero to one over the response.
The interaural coherence at a frequency depends on how large the jitter
is relative to one cycle there. Increasing width moves decorrelation down
the spectrum. At zero width both channels reproduce the left EDVN kernel.

- **Mode 0, paired jitter.** At each pulse, keep the filter, level and
  polarity. Draw a right-channel offset from a symmetric Hann density.
  For radius R in samples, the probability of an absolute offset at most
  k after rounding is `x + sin(πx)/π`, where `x = min(1, (k + .5)/R)`.
  Invert this cumulative distribution by binary search. Reflect displaced
  onsets at the ends of the response and sum collisions.
- **Mode 1, filtered cross-mixing.** The mid and side sequences share
  onset times and colors. An independent sequence of sign changes makes
  their cross spectrum close to zero in expectation. Let r be the
  magnitude of the Fourier transform of the same discrete offset
  distribution. Apply gains `sqrt((1+r)/2)` and `sqrt((1-r)/2)` to mid
  and side, then add and subtract them. With equal input spectra this
  gives normalized cross spectrum r and magnitude-squared coherence r².
  This construction targets magnitude and does not preserve negative
  sidelobes of the jitter cross spectrum.

The second mode uses zero-phase FFT filtering at initialization. At 48 kHz
the FFT length is 4096, with a 2048-sample Hann window, 1024-sample steps
and zero padding on both sides. Each frame uses the width at its center.
This smooths abrupt width changes over tens of milliseconds. Jitter samples
the curve per pulse. Both use the EDVN ending taper and channel balancing.
Their performance path and latency are identical.

#### Measured magnitude-squared coherence

The [coherence test](../tests/check_bdvn.py) excites both constructions with
an impulse at 48 kHz. The response lasts 2 s, with 4,000 unfiltered pulses/s,
flat 0 dB gain and seed 101. Discard 50 ms at each end. For left and right
Fourier coefficients X and Y over 32 ms Hann windows with 50% overlap,
estimate `|Σ X conj(Y)|² / (Σ |X|² Σ |Y|²)`. Window averaging matters
because a single pair of Fourier coefficients always gives unity when
both are nonzero.

| Mode | Radius (ms) | 125 Hz | 500 Hz | 4 kHz |
| --- | ---: | ---: | ---: | ---: |
| Jitter | 0.4 | 0.985 | 0.789 | 0.008 |
| Cross-mixing | 0.4 | 0.987 | 0.767 | 0.002 |
| Jitter | 1.7 | 0.773 | 0.002 | 0.002 |
| Cross-mixing | 1.7 | 0.792 | 0.004 | 0.002 |
| Jitter | 6.7 | 0.006 | 0.020 | 0.0004 |
| Cross-mixing | 6.7 | 0.019 | 0.017 | 0.002 |

These results are from one deterministic realization with Csound 7.1
double precision. Differences between the methods at a single frequency
also reflect finite-window and seed variation. Try [BDVN.csd](../examples/BDVN.csd)
for the fixed-width comparison and [BDVNWidth.csd](../examples/BDVNWidth.csd)
for growing, shrinking and oscillating widths.

## Future experiments

### DVN plus scatterverb — an experimental hybrid

Use a short DVN response for the first 100–250 ms. Feed a delayed,
gradually introduced `scatterverb` return in parallel for a long, moving
decay. Try this as a Csound patch first. Compare against `scatterverb` alone
and the old VN-FDN at matched energy. The test is whether shaping the first
few hundred milliseconds adds audible control without a second attack,
a level bump or a gap. Its recursive tail would defeat an exact gate.

## Further validation

1. Measure initialization and sustained cost separately. Benchmark a native
   direct path if low latency or frequent updates justify it.
2. Audition the six curves on varied material and check mono fold-down.
3. Try the feedback hybrid as a patch. Keep measured-room fitting offline and separate
   from real-time processing. The archived MATLAB code is GPL-3.0. Use the
   papers for an independent implementation and the examples for comparison.
