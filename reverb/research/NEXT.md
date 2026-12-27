# Which reverbs should we try next?

Research update, December 2026

The first two proposals now have working implementations. Try
[spectralverb](SPECTRAL.md) to hold a chord after you release the keys,
or [springverb](SPRING.md) to turn a click into a pitch sweep.
Compare them with `reverbsc` in the
[playground](https://kunstmusik.github.io/syi-plugins/) or use the
[paired audition scores](../README.md#audition-spectral-and-spring).

This pass through DAFx, AES, ICASSP and recent preprints complements the
[earlier survey](README.md). The names, controls and tests below are
proposals for independent Csound 7 implementations. Sound descriptions
are predictions to test. The two DAFx26 contributions below are demos.

| Priority | Experiment | Try it with | Main engineering question |
| --- | --- | --- | --- |
| 1 | Spectral envelope and freeze | Keys, then silence | Can we preserve the attack without a grainy sustained chord? |
| 2 | Dispersive spring | Percussion or Pluck | How few allpasses can produce a convincing chirp? |
| 3 | Room with playable wall absorption | A click near a wall | Do the early reflections and late decay tell the same story? |
| 4 | Two connected spaces | A sustained note, then a moving listener | Can the balance move smoothly through an existing decay? |
| 5 | Moving modal pickups | A short metallic strike | Can we move through resonances without retuning them? |
| 6 | Source-derived convolution | Pluck exciting a kernel derived from Keys | Does the source timbre survive diffusion without sounding like a replay? |

## 1. A chord that can hang in the air

Roth, Kumar, Krebs, Wieland and Studer describe a noise carrier shaped
by the evolving magnitude in each short-time Fourier transform bin. They
include exponential decay, a subtractive release that sounds gated, and
a spectral hold. Their early reflections use sparse convolution.
[DAFx26, A Frequency-Domain Artificial Reverberator Plug-In, section 2](https://dafx26.mit.edu/assets/papers/DAFx26_demo_66.pdf)

**First experiment.** Take one mono send, track the spectrum once and
resynthesize two wet channels with independent seeded noise. Try 1,024
and 2,048 sample windows with fourfold overlap. Compare a short early
diffuser with no early path. Make the hold capture the current spectrum
and reject new notes until released. Expose release time, high-frequency
decay, freeze and stereo coherence. Reuse Csound's real FFT API.

**Listen and measure.** Play a chord, freeze it, play a new bass note and
release the hold. Check the held energy for drift over 30 seconds. Use
a pair of unequal hits to test whether the gate shortens the weaker hit.
Compare with the fixed-age gated envelope in `edvnverb`. Measure onset
latency and listen for roughness on sustained sine tones. Exclude a held
freeze from any finite-energy level calibration.

## 2. A spring with an audible chirp

Välimäki, Parker and Abel show that a frequency-dependent delay in a
feedback path can control the shape of a spring's repeated chirps.
Correlated delay modulation adds movement.
[JAES 58, Parametric Spring Reverberation Effect, 2010](https://aes.org/publications/elibrary-page/?id=15511)

A recent alternative combines gated convolutions and state-space layers.
Janser and colleagues separate the challenges of the level-dependent
transient and the phase of the dispersive tail. Their measurements and
listening test concern a specific physical device.
[ICASSP 2026, Spring Reverb Emulation with Hybrid Gated Convolutional Networks and State Space Models, sections 3–4](https://jantsch.se/AxelJantsch/papers/2026/JonasJanser-ICASSP2026.pdf)

**First experiment.** Start with two slightly different delay loops.
Use cascaded allpasses to control dispersion, a low-pass in each loop
to damp successive passes and stereo pickups with different weights.
Give the player controls for travel time, chirp, decay, damping and
drive. Introduce a saturating input stage only after the linear chirp
works. This design needs no training set or model weights.

**Listen and measure.** Plot the arrival time of each frequency band
over the first three echoes of a click. Compare low and high drive on
the same pluck at matched output energy. Check stability, aliasing and
CPU at 44.1, 48 and 96 kHz. A short `dplate` is a useful second reference
for the attack.

## 3. A room whose surfaces you can play

Scerbo, Das, Friend and De Sena found that selected higher-order paths
could retain similar naturalness at lower cost in their scattering delay
network comparisons.
[DAFx22, Higher-Order Scattering Delay Networks, sections 3–4](https://www.dafx.de/paper-archive/2022/papers/DAFx20in22_paper_15.pdf)
Fontana and colleagues reduced a large set of octave-band absorption
controls to two dimensions. Their expert study had mixed results across
tasks, which argues for retaining fine adjustments as well.
[JAES 74, April 2026, Table 3 and section 6](https://aes.org/publications/elibrary-page/23135.pdf)

**First experiment.** Use six wall junctions, fixed room dimensions and
two receiver positions. Derive the first paths from source and receiver
geometry. Design original absorption curves with a two-axis control for
overall loss and treble absorption. Start with first-order geometry, then
add a small set of second-order paths. This would make the room dimensions
audible through reflection timing as well as decay.

**Listen and measure.** Move the source close to one wall and compare
first arrivals with image-source distances. Check octave-band decay and
late density when changing surface loss. If we later have measurements
of a room we want to emulate, fit filters offline as explored by Ilic Mezza
and colleagues in [Differentiable Scattering Delay Networks, DAFx25](https://dafx25.dii.univpm.it/wp-content/uploads/2025/08/DAFx25_paper_51.pdf).

## Three smaller experiments

- **Walk between rooms.** Götz, Kerimovs, Schlecht and Pulkki render
  coupled spaces by changing the band gains of a small set of decays.
  [AES Audio for Games 2024, paper 5](https://aes.org/publications/elibrary-page/?id=22414)
  Try an orchestra example first. Keep a short `scatterverb` and a long
  `lushhall` running in parallel. Move the output balance in two bands
  during the tail. Listen for a dip at the doorway and measure energy
  versus position. This approximates a change in listening position.
  Physical exchange of energy between rooms is a separate experiment.
- **Move a pickup through a resonator.** Ducceschi and Webb interpolate
  pickup weights and short FIR corrections over a shared set of 6,300
  poles. [DAFx26, Bunkervik Spatial Reverb Demo, sections 2–3](https://dafx26.mit.edu/assets/papers/DAFx26_demo_72.pdf)
  Test a deliberately resonant synthetic bank of 64–256 modes first.
  Interpolate stereo pickup weights while a strike rings. Check for
  clicks and verify that the modal frequencies stay fixed. The small
  bank is an instrument experiment, with no claim to match their room.
- **Make an instrument reverberate through another.** Callery, Abel and
  Spratt derive evolving impulse responses from selected audio segments.
  [AES 151, paper 10539, 2021](https://aes.org/publications/elibrary-page/?id=21503)
  Start with an original synthesized tone in a Csound table. Window,
  taper and normalize two different segments, then crossfade their
  convolved outputs using the existing partitioned FFT engine. Listen
  for the changing spectrum on a dry pluck. Test silence, gain bounds
  and CPU with both kernels active.

## How to decide

Use the same dry phrase and measure stereo wet energy over the full
decay, following the [playground method](../../site/README.md#wet-levels).
Then compare with a click, held chord, bass note and silence. Keep a
separate record of first wet arrival, decay by frequency band, L/R
correlation, mono fold-down, peak and CPU. Averaged power and band energy
decay can show differences that a single total misses, as discussed by
Dal Santo et al. in [Similarity Metrics for Late Reverberation](https://arxiv.org/abs/2408.14836).

Two related ideas are worth keeping for later. An [ICASSP 2026 study
on matching reverberant speech](https://www.audiolabs-erlangen.de/resources/2026-ICASSP-RMS)
separates decay by frequency from direct-to-reverberant ratio. Its speech
results still need checking on music. Franchino and Prawda's [2026
preprint on structured pruning](https://arxiv.org/abs/2610.38768) fits
dense feedback matrices with stages of small orthogonal blocks and
permutations. Revisit it if a high-order dense matrix becomes a measured
bottleneck. Their kernel timings do not predict a speedup over the
current eight-line Hadamard mixer.

## Unresolved

These proposals rely on published techniques. This survey imports no
third-party code, impulse responses, recordings, model weights or material
datasets. Check any such assets and their notices separately before use.
No patent clearance or listening evaluation of the proposed designs has
been performed. The [repository scope](../../LICENSE.md) applies to the
project's original work.
