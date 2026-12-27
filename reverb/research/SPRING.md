# A stereo spring with adjustable dispersion

Send a click to [springverb](../README.md#springverb). In the
[audition score](../examples/Spring.csd), the straight return at 8 seconds
and the drip at 14 seconds share the same travel time, driver and damping.
Listen for a pitch sweep on the first reflection and a wider sweep on the
next reflection.

## Inside the tank

Two springs share a mono driver. The input passes through the difference
of two lowpasses at 7,200 and 78 Hz, a soft saturator and a 3,750 Hz lowpass.
Drive zero keeps this path linear. Positive drive bends the waveform around
a reference amplitude of 0.1 times the orchestra's full scale. The feedback
path stays linear, so successive reflections can decay to silence.

Each spring has a long line of twice its travel time. The shorter one
uses the requested travel time and the second is 11.7% longer. Each pickup
reads halfway down the line, with 84% of its output from its own spring and
16% from the opposite spring. At the far end, a one-pole filter damps the
wave before reflection. The reflected pair passes through an orthogonal
mixing matrix whose first row is (-0.96, 0.28) and second row is (-0.28,
-0.96). Each new round trip adds another chirp to the existing reflection.

## How the chirp works

Each launch passes through 40 scattering sections. A section takes the
incoming wave and a sample returning from a short internal delay. The
two weights are `g = .82 * kDispersion` and `h = sqrt(1 - g²)`. With
loss disabled the two outputs are `g*x + h*state` and `h*x - g*state`.
Their squared amplitudes sum to the incoming energy plus the old stored
energy even during a change of dispersion.

Each junction stores the second output for K samples. For constant
parameters and unity transmission the group delay per section is

```text
K * (1 - g²) / (1 + g² + 2*g*cos(2*pi*f*K/sr)) samples
```

K is the nearest positive integer to sr/7200 and sr/8400 for the two
springs, respectively. The first delay peak lies at sr/(2 K). At 48 kHz
the two peaks are near 3.43 and 4 kHz. The integer spacing shifts these
frequencies with sample rate. Dispersion zero gives a fixed delay of 40 K
samples on each pass. At high dispersion, bass reaches the pickup closer
to the specified travel time and treble near the peak arrives much later.

A delay of D samples has transmission `0.001^(D/(sr*kRT60))` for both
the long round trip and each short internal delay. This makes a slow
component lose energy in proportion to the time it spends inside each
junction. Damping adds frequency-dependent losses on each round trip.
The controls follow their targets with a time constant around 20 ms.

## Impulse checks

The [native test](../tests/check_spring.py) measures group delay at two
frequencies in successive 100 ms windows on the left return. At 48 kHz,
with a 50 ms travel time, 2.1 s decay, 0.8 dispersion, 0.2 damping and
zero drive, the impulse gave the following arrivals. Later windows
contain contributions from both springs.

| Reflection | 450 Hz | 3,050 Hz | Difference |
| --- | ---: | ---: | ---: |
| First | 50.1 ms | 66.1 ms | 16.0 ms |
| Second | 154.5 ms | 183.1 ms | 28.6 ms |
| Third | 262.9 ms | 301.3 ms | 38.3 ms |

With dispersion at zero, the first pair arrived at 56.1 and 55.7 ms.
For an independent decay check, the test sums stereo wet energy from
0–1 s and 1–2 s. At 48 kHz, 10 ms travel, 1 s RT60 and zero damping
and drive, the energy fell 60.02 dB between windows at zero dispersion
and 59.86 dB at maximum dispersion.

## References and provenance

The [2010 JAES paper by Välimäki, Parker and Abel](https://aes.org/publications/elibrary-page/?id=15511)
describes spring chirps generated through frequency-dependent delay and
feedback. Parker examines efficient delay structures in
[Efficient Dispersion Generation Structures for Spring Reverb Emulation](https://doi.org/10.1155/2011/646134).
The [implementation](../src/spring.c), parameter mappings, coupling and
audition settings are independently written. The model uses no measured
responses, third-party code, factory presets or training data.
