# Designing a stereo reverb for Csound

December 2026

The first target was a reverb that takes a sharp attack, quickly builds a
dense stereo return and lets a composer specify the decay in seconds.
`scatterverb` combines a filter feedback delay network (FDN) with slowly
varying mixing. The [dark velvet noise series](DVN.md) lets a composer
shape the envelope, timbre and width of each tail. The [plate and bloom](TANK.md)
and [two hall designs](HALLS.md) explore diffusion and motion in feedback loops.
The [follow-up survey](NEXT.md) ranks six experiments from DAFx, AES
and ICASSP. The first two are now playable as [spectralverb](SPECTRAL.md)
and [springverb](SPRING.md).

## The reference sound

[Csound's reverbsc](https://csound.com/manual/opcodes/reverbsc/) comes from
Sean Costello's 1999 orchestra. Istvan Varga wrote the
[C version](https://github.com/csound/csound/blob/develop/Opcodes/reverbsc.c)
in 2005. Eight modulated delay lines meet at a scattering junction. A scalar
feedback control and a low-pass cutoff shape the decay. The different line
lengths make it hard to predict the tail duration from the feedback knob.
[reverbsc2](https://csound.com/manual/opcodes/reverbsc2/) changes how those
delays are read. This repo's [spatial library](../../spatial/README.md)
already offers 22 individual returns for spatial projection.

The [ValhallaFutureVerb guide, pp. 9–12](https://val-media-offload.s3.amazonaws.com/wp-content/uploads/2025/11/19234817/ValhallaFutureVerb-User-Guide-v1.2.pdf)
makes a useful listening distinction between size, early/late balance,
initial echo density and modulation. Try a short transient to assess buildup
and a sustained pitch to assess motion. The guide describes what the controls
do. The network below is an independent design based on published research.

## What the literature changes

| Question | Evidence and design choice |
| --- | --- |
| How can a small network fill in the gaps between echoes? | Schlecht and Habets, [Scattering in Feedback Delay Networks](https://arxiv.org/abs/1912.08888) (2020), put filters in the feedback matrix. A cascade of orthogonal mixers and staggered delays scatters one arrival into many paths while preserving energy before damping. This is the central idea in `scatterverb`. |
| Can a tail move while pitch stays relatively steady? | Schlecht and Habets, [Reverberation Enhancement Systems with Time-Varying Mixing Matrices](https://aes.org/publications/elibrary/elibrary-page/?id=17831) (2015), describe unitary time-varying feedback mixing. We vary four pairwise rotation angles. This avoids delay-length pitch sweeps, though time variation can still produce sidebands. |
| Does dense mean free of ringing? | Dal Santo et al., [Optimizing tiny colorless feedback delay networks](https://doi.org/10.1186/s13636-025-00401-w) (2025), optimize spectral flatness and penalize sparsity together. A flatness objective alone can sacrifice echo density. Our delays, signs and stereo vectors are hand chosen. Spectral optimization and blind listening remain open work. |
| How accurately can we shape decay? | [Differentiable Attenuation Filters for Feedback Delay Networks](https://dafx25.dii.univpm.it/wp-content/uploads/2025/09/DAFx25_paper_54.pdf) (DAFx25) shares filter parameters across branches and adjusts gains for path length. Our simpler shelf has two targets. Matching measured octave-band curves would justify a fitted bank of biquads. |
| How would we model connected rooms? | Das et al., [Differentiable Grouped Feedback Delay Networks](https://arxiv.org/abs/2508.06686) (2025, revised 2026), fit coupled volumes using groups of delay lines. This is a promising route for moving sources in `spatial` when measurements are available. |
| Can a reverb follow a designed envelope? | Fagerström et al., [Non-Exponential Reverberation Modeling Using Dark Velvet Noise](https://arxiv.org/abs/2403.20090) (2024), distribute sparse signed pulses among coloration filters. Varying the pulse weights and routing over time separates the energy envelope from the evolution of timbre. |
| What is new for creative effects? | Dal Santo et al., [Shimmer Reverberation with Nonlinear Feedback Delay Networks](https://research.spa.aalto.fi/publications/papers/dafx26-shimmer/) (DAFx26), demonstrate five nonlinear approaches. Harmonic generation is useful for a separate effect, but changes the source timbre and needs tests for aliasing and level dependence. |

Two 2026 tools make offline optimization practical. St-Onge and Scavone's
[FDN Sandbox](https://dafx26.mit.edu/assets/papers/DAFx26_demo_68.pdf)
supports interactive comparisons of filter feedback matrices, velvet-noise
decorrelation and equalization. The [pyFDN preprint](https://arxiv.org/abs/2610.27217)
describes a Python design and analysis workflow with exportable presets.
A useful next experiment would optimize the input/output vectors for lower
coloration across several sizes, holding early density and stereo separation
constant. Either tool can stay outside the Csound audio thread.

## What runs in the opcode

1. Read the eight long delays and project them onto two orthogonal sign
   patterns for the wet outputs. This tap precedes the long-delay damping.
2. Apply each long delay's attenuation, flip selected signs and mix with an
   eight-point Hadamard transform scaled by `1/sqrt(8)`. Rotate adjacent
   pairs with independent slow oscillators. Inject the stereo input through
   alternating sums and differences, so a side-only signal survives.
3. Pass through three more banks of eight staggered delays, each followed
   by length-dependent attenuation and a signed normalized Hadamard mix.
   At size 1 the three banks span roughly 0.07–1.8, 0.29–5.2 and 1–12 ms.
   Write the result into the long bank (9–47 ms). Even the first pass
   traverses all three scattering banks.
4. Repeat with per-instance state. The delay memory is allocated once at
   initialization, about 104 KiB at 48 kHz, size 1 and double precision.
   Integer lengths are rounded at the local sample rate.

For each leg of duration `d` seconds the two amplitude gains are
`g = exp(log(0.001) * d / RT60)`. With equal targets and fixed controls,
gains multiply along a path according to elapsed delay time, including the
short scattering legs. With different targets, a complementary one-pole
split produces `gHigh * x + (gLow - gHigh) * lowpass(x)`. This interpolates
the endpoint gains, so the decay at 3 kHz need not equal the mean of the
two times. The input trim uses the expected loss over the mean loop time
in the longer-lived band. It approximates constant return energy for flat decays.
It cannot normalize perceived loudness for every spectrum or setting.

## Reproducible comparison

Run [compare.py](compare.py) as described in the [build instructions](../README.md#listen-and-test).
These results use Csound 7.1 double precision on macOS, 48 kHz, ksmps 32,
five seconds of wet output and a unit impulse in each input.
The first two settings were chosen for similar broadband decay. Their
spectral decay and wet onset differ. The first row and last five rows
use the settings in [ReverbCompare.csd](../examples/ReverbCompare.csd).

| Settings | First wet (ms) | Broadband (s) | 250 Hz (s) | 15 kHz (s) | L/R correlation |
| --- | ---: | ---: | ---: | ---: | ---: |
| `reverbsc(aSend, aSend, .8, 12000)` | 44.08 | 1.908 | 2.156 | 1.089 | 0.041 |
| `scatterverb(aSend, aSend, 2.6, 1.3, .5)` | 10.58 | 1.884 | 2.554 | 1.323 | 0.006 |
| `scatterverb(aSend, aSend, 1.9, 1.9, 0)` | 10.58 | 1.895 | 1.861 | 1.894 | 0.019 |
| `scatterverb(aSend, aSend, 3, 1.7, .45)` | 10.58 | 2.219 | 2.966 | 1.723 | 0.006 |
| `dplate` | 8.71 | 2.811 | 3.354 | 1.685 | −0.005 |
| `lushhall` | 7.33 | 2.555 | 3.217 | 1.528 | −0.010 |
| `wanderhall` | 5.25 | 2.596 | 3.078 | 1.562 | 0.007 |
| `bloomverb` | 39.71 | 2.630 | 3.006 | 1.505 | 0.002 |

Decay estimates double the time between the −5 and −35 dB crossings of the
backward-integrated stereo energy. The band probes use Q=2 bandpasses. L/R
is a normalized zero-lag dot product. These are engineering checks for
one input and starting phase. They cannot establish perceived width or
predict the sound of every time-varying realization.

| Normalized echo density after first wet sample | 0–50 ms | 50–100 ms | 150–200 ms | 300–350 ms |
| --- | ---: | ---: | ---: | ---: |
| `reverbsc(aSend, aSend, .8, 12000)` | 0.021 | 0.093 | 0.440 | 0.757 |
| `scatterverb(aSend, aSend, 2.6, 1.3, .5)` | 0.839 | 1.021 | 0.993 | 1.004 |
| `scatterverb(aSend, aSend, 1.9, 1.9, 0)` | 0.810 | 1.007 | 0.993 | 0.995 |
| `scatterverb(aSend, aSend, 3, 1.7, .45)` | 0.810 | 1.024 | 0.980 | 0.997 |
| `dplate` | 0.299 | 0.519 | 0.815 | 0.855 |
| `lushhall` | 0.563 | 0.882 | 0.981 | 0.994 |
| `wanderhall` | 0.654 | 0.947 | 0.976 | 1.010 |
| `bloomverb` | 0.237 | 0.599 | 0.844 | 0.933 |

Following [Abel and Huang](https://aes.org/publications/elibrary/elibrary-page/?id=13819),
count the fraction of samples more than one standard deviation from the
window mean and divide by the Gaussian expectation (about 0.3173).
The script averages the two channels' results in rectangular 50 ms windows.
One means Gaussian-like density on this measure. Values can exceed one.
Aligning to each onset separates the rate of buildup from the initial wait.

`scatterverb` fills in earlier even with motion off. The more exposed early
echoes of `reverbsc` may suit material that needs a gap after the attack.
To isolate the difference in texture, try delaying `scatterverb` by about
33.5 ms. The extra scattering and filtering also cost CPU. In a local
60-second offline noise render with `csound -n`, median elapsed time over
five runs was 0.45 s with `scatterverb` versus 0.22 s with `reverbsc`
and 0.13 s for the source alone. These include process startup and apply
only to this machine and test.

## Dark velvet noise

[DVN design and measurements](DVN.md) compares the existing Csound UDOs
and the native `dvnverb` and `edvnverb` implementations. It also measures
the frequency-dependent interaural coherence of both `bdvnverb` methods.

## Plate, halls and gradual attacks

[Plate and bloom](TANK.md) documents the scaled plate topology, a separate
feedback network with a shaped attack and impulse measurements.
[The hall designs](HALLS.md) contrast asynchronous pitch modulation with
seeded drift and crossfaded pickups. The [auditions](../README.md#compare-the-plate-halls-and-bloom)
use synthetic inputs and compare whole wet cues at equal stereo energy.
