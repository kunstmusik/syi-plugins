# Two stereo hall designs

Both opcodes return only the reverberated stereo pair. To use a mono source,
send it to both inputs. Allow time after the input for the buildup and tail.
The examples below are original starting points.

```csound
aWetL, aWetR = lushhall(aL, aR, 3.8, 1.35, 0.55, 0.38, 1.2, 1)
aWetL, aWetR = wanderhall(aL, aR, 4.5, 0.40, 1.1, 1.8, 0.68, 160, 1)
```

## Lushhall

```csound
aWetL, aWetR = lushhall(aL, aR, kRT60, kBassMult, kHighDecay, kModRate, kModDepth, iSize, kColor)
```

- **kRT60** sets the nominal midband 60 dB decay time in seconds (0.15–60).
- **kBassMult** multiplies the decay time at low frequencies (0.25–3).
  The low shelf turns over near 310 Hz.
- **kHighDecay** multiplies the decay time at high frequencies (0.05–1).
  Unity gives the brightest tail. The high shelf turns over near 4.2 kHz,
  limited to 35% of sample rate.
- **kModRate** sets a base frequency in Hz (0–3). Eight sine oscillators run
  between 0.49 and 1.47 times that rate. **kModDepth** sets the peak delay
  excursion per line in milliseconds (0–5). Try 0.2–0.5 Hz and 0.5–1.5 ms
  for gentle detuning. Zero rate holds the current phases. Zero depth removes
  the delay offsets.

A stereo cascade of short allpasses feeds a rising train of reflections
spanning approximately 81 ms at unit size. An eight-way normalized Hadamard
transform redistributes the returns after each trip. Independent allpasses
inside the loops break up the spacing between recurrences. Each output
combines a different signed set of eight taps from the long delay lines.

## Wanderhall

```csound
aWetL, aWetR = wanderhall(aL, aR, kRT60, kDamping, kSpin, kWander, kShape, kSpread, iSize, kColor)
```

- **kRT60** targets the low and middle bands together (0.15–60 seconds).
  **kDamping** shortens the high band (0–1). Its target ratio is
  `1 - 0.95 * kDamping`.
- **kSpin** is the base number of new random positions per second (0–3),
  with independent speed factors as above. Zero holds the current position.
  **kWander** scales movement (0–5 ms). Each millisecond allows up to
  0.22 ms of delay excursion inside the loop and increases movement between
  pairs of fixed output taps. At zero, both effects stop.
- **kShape** (0–1) shifts the excitation from front-loaded to back-loaded.
  Try 0.1 for an immediate response and 0.9 for a swell.
- **kSpread** sets the extra duration of the reflection train (0–400 ms).
  At zero, a short stagger of 30 samples remains. A large change while
  sound is passing through moves the reflections and can bend pitch.

The shorter input diffusers feed 16 staggered reflections. Each pair of
reflections excites one path. Interpolating between falling and rising
quadratic weights changes the attack without changing reflection times.
The weights have unit sum of squares. A Householder reflection followed
by a cyclic permutation couples the eight paths. Each path uses its own
repeatable random sequence, with cubic easing between destinations.
A small modulation inside the tank changes its resonances. Most of the motion
comes from rotating two output taps per path with an energy-preserving
crossfade outside feedback. This keeps the audible movement less periodic
than the sine chorus.

## Shared controls and limits

**iSize** scales delay geometry at initialization (0.4–2, with 1 nominal).
The opcodes accept 8–384 kHz. The optional **kColor** defaults to 0 for modern output.
Choose 1 for 1980s, 2 for 1970s, 3 for dark, or 4 for warm. These are
creative output treatments. All control changes except size can be made
during performance.

The feedback target for each band is `0.001^(meanLoopSeconds / bandRT60)`.
The mean includes the late allpasses, whose average group delay equals
their delay length. Two first-order shelving sections interpolate between
band gains. The decay times are approximate. Unequal path lengths, overlapping
shelves, delay interpolation and modulation affect the measured slopes.
The gain compensation follows midband decay. A long bass tail can have
substantially more energy. The initial reflection train also delays the start
of the free decay, especially at long spread settings.

## Sources and provenance

- [Universal Audio's 480L manual, Reverb and Random parameter descriptions](https://help.uaudio.com/hc/en-us/articles/33194625601044-Lexicon-480L-Digital-Reverb-and-Effects-Manual)
  informed the independent control of onset contour, duration and spectral
  decay. Here the reflection timing and weighting are explicit design choices.
- [Sean Costello's December 6, 2015 forum discussion](https://www.kvraudio.com/forum/viewtopic.php?start=45&t=451787)
  distinguishes moving delay lines from crossfading taps. That distinction
  motivated the two different motion strategies and the hybrid experiment.

The networks, delay tables, control laws, seeds and example settings were
designed for these opcodes. The references supplied listening and parameter
concepts. No firmware, source code, impulse responses or preset data were
imported. The references do not establish patent clearance.
