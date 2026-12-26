# Plate and bloom design notes

Both opcodes return two wet audio channels. Set aside mix headroom and allow the
instrument to run through the decay. Arguments after the audio inputs are
k-rate. Color selects the shared return processor (0 modern, 1 1980s, 2 1970s,
3 dark, 4 warm). Both accept an omitted color, defaulting to 0.

## dplate

```csound
aL, aR = dplate(aIn, .78, .35, .98, .75, .35)
```

The five continuous controls are clamped to 0–1 and smoothed over roughly 30 ms.

- **Decay** gives each of four gain stages a multiplier of 0.985 times the
  control. One complete trip has four such factors. This is a sustain control,
  with neither a calibrated decay time nor infinite hold.
- **Damping** is the tank lowpass pole at the reference rate. Increasing it
  shortens high-frequency decay. The maximum effective pole is .999.
- **Bandwidth** sets the input lowpass feed fraction at the reference rate
  (.001 minimum, 1 bypass). Both lowpass poles are raised to the power
  29761/sr to preserve their time constants.
- **Diffusion** scales the magnitude of the four input and four tank allpass
  coefficients together. At zero the stages become delays.
- **ModDepth** spans 0–1 ms peak excursion at 0.83 Hz with quadrature phases.
  Fractional delay interpolation can soften the upper tail.

The reference is Jon Dattorro, [Effect Design Part 1, JAES 45(9), 1997](https://www.convexoptimization.com/TOOLS/EffectDesignPart1.pdf),
Fig. 1, §§1.3.1–1.3.3 and 1.3.5–1.3.7. The delay ratios come from the
diagram at 29,761 Hz. Four serial diffusers feed a figure-eight tank. Each
arm has a moving diffuser with inverted polarity, a long delay, a damped
gain stage, a fixed diffuser and a return delay feeding the other arm.
Seven signed pickups per channel include the state inside the fixed diffusers.
I chose new pickup positions, output scaling, control mappings and oscillator
settings. The caller supplies mono input and any predelay.

## bloomverb

```csound
aL, aR = bloomverb(aInL, aInR, 9, .65, .78, .17, .45, 0)
```

- **RT60** (0.5–60 s) targets low-frequency decay in the eight feedback
  lines. Each gain is 0.001 raised to the ratio of line duration to RT60.
  Loop filtering, modulation, interpolation and diffusion affect measured
  broadband decay. Short settings can be dominated by the initial swell.
- **Attack** (0–4 s) spans a cluster of 20 irregularly spaced reflections
  per input, with progressively greater energy towards the last tap.
  Zero or fewer than 16 samples bypasses the cluster. Each change crossfades
  two stationary tap sets for 40 ms. Rapid changes coalesce. This shapes
  each new transient, so it works with overlapping notes. It adds no fixed
  silence before the first reflection. The longest history at 48 kHz takes
  about 3 MiB for the stereo pair in a double build.
- **Diffusion** (0–1) scales five alternating-sign allpasses per channel.
  Zero still includes their pure delays.
- **ModRate** (0–2 Hz) sets the center rate. Lane frequencies range from
  0.61 to 1.331 times that value. Zero stops the oscillators in place.
- **ModDepth** (0–1) sets 0–3 ms peak delay variation. Zero restores fixed
  nominal lengths. High rates at full depth can create audible pitch bends.

The stereo cascades feed alternate lanes of an eight-line network. At each
sample, subtracting twice the mean from every lane reverses the common
component while preserving the differences and total squared amplitude.
Different signed sums form the two returns. The attack shaping, signs,
times and modulation were designed here. The general allpass and feedback
network concepts are discussed in the paper above, §§1.1–1.3 and 1.5.

## Verification and provenance

A 13 s Csound 7.1 double-precision render at 48 kHz with ksmps 32 and a
unit impulse (both inputs for bloomverb) gave these measurements for the
settings above. Energy is the sum of squared samples, and correlation is
the normalized stereo inner product.

| Opcode | First left sample (ms) | Left energy | Right energy | Correlation |
| --- | ---: | ---: | ---: | ---: |
| dplate | 8.71 | 0.158 | 0.158 | 0.001 |
| bloomverb | 39.71 | 1.057 | 1.034 | −0.020 |

The first 100 ms of bloomverb's left channel measured −47.8 dB energy
relative to the unit impulse, rising to −9.4 dB in the 600–700 ms window.
With attack at zero, those windows measured −15.9 and −12.4 dB.

The C implementations use the published concepts and numerical delay
ratios. They incorporate no third-party source, pseudocode, impulse files
or factory programs. Publication establishes a historical reference for
the topology. It provides no patent clearance for these implementations.
No specific blocking claim was identified in this limited review. Claim
scope, jurisdictions and later patents on variations remain open questions.
The [USPTO patent term guidance](https://www.uspto.gov/patents/laws/patent-term-calculator.html)
explains why a paper's publication year alone cannot establish a patent's
expiration. See the [licensing scope](../../LICENSE.md) and
[provenance review](../../OPEN_SOURCE.md).
