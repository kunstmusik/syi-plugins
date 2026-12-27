# Spectral reverb

[Opcode and examples](../README.md#spectralverb) · [C implementation](../src/spectral.c) · [Impulse tests](../tests/check_spectral.py)

The starting point was the noise-carrier idea in Roth, Kumar, Krebs,
Wieland and Studer, [A Frequency-Domain Artificial Reverberator Plug-In,
DAFx26 demo, §2.2](https://dafx26.mit.edu/assets/papers/DAFx26_demo_66.pdf).
This implementation uses an energy accumulator, phase offsets for width
and a hold that rejects new notes. It generates just the diffuse stereo
return. There is no additional early-reflection path or pitch shifter.
The code and test signals were written for this project.

## Analysis and release

Csound's real FFT analyzes a sine-windowed buffer every N/4 samples.
For each positive-frequency bin other than Nyquist, let X be the current
complex input, A the previous envelope amplitude, h the hop duration
in seconds, and f the frequency in Hz. The high-frequency multiplier
scales RT60 via a smooth change of decay rate.

```text
t = f² / (f² + 2200²)
g = 10^(-3 h (1 + t (1/high - 1)) / RT60)
T = 0.1 sqrt(N) 0dBFS gate²
A_next² = max(0, g A - (1-g) T)² + (1-g²) |X|²
```

With gate zero, the weights on old energy and new energy sum to one.
A sustained sinusoid approaches the same per-bin energy at any decay
setting. Longer decays build more slowly. In silence the amplitude falls
by 60 dB per local RT60. With a positive gate, every hop removes an
additional amount of amplitude from the existing envelope. Weak
partials disappear sooner than strong ones. The reference level scales
with the square root of the window length to account for noise energy
per bin, and with the orchestra's full-scale amplitude.

## Hold and stereo synthesis

At freeze, stop updating the envelopes. Keep advancing the input ring
with zeros and keep synthesizing new phases. This lets a player audition
a chord indefinitely while playing other notes dry. The new notes never
enter the capture. Releasing admits input again on the next analysis hop.
The output window smooths the transition.

The left side draws one phase per bin per frame from a seeded generator.
The right side adds a uniform offset spanning approximately ±π times
width. Both ears retain the bin magnitude. Expected correlation varies
roughly as sin(π width)/(π width), with identical channels at zero width.
DC and Nyquist are omitted. Four overlapping sine windows have a summed
squared gain of two. The synthesis scale splits the expected return
energy between the two channels. Phase randomness still causes local
fluctuations. The [playground](../../site/README.md#wet-levels) measures
the released response for each source and setting.

## Measurements

At 48 kHz in double precision, using a unit impulse, 2,048 samples,
seed 101, RT60 1 s, high ratio 1 and gate off, the first output arrived
at sample 512. Over the first second, left/right correlation was 1.000,
0.656 and 0.031 at widths 0, 0.5 and 1. At full width the energy
difference between equal windows starting 500 ms apart was −29.99 dB.

Freezing at 126 ms held the spectrum for 30 seconds. The first and last
full measurement windows differed by less than 0.01 dB. The samples kept
changing, and adding a second impulse during a shorter freeze gave
sample-identical output through release. These checks measure one
excitation and seed. They do not predict perceived loudness on a chord.
