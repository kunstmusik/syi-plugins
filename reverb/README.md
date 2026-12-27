# Reverb

All ten Csound 7 opcodes return **stereo wet signals**. Use a long-lived
return instrument so the tail can finish after the source stops. To compare
spectral freeze and spring chirps, start with the [paired auditions](#audition-spectral-and-spring).
For stereo width on headphones, start with [BDVN.csd](examples/BDVN.csd). For the
plate and halls, start with [ReverbCompare.csd](examples/ReverbCompare.csd)
or [audition the two halls side by side](#audition-the-halls).
See [render commands](#listen-and-test) and [license](../LICENSE.md).

The Csound 7 signatures show all arguments. You can omit optional trailing
arguments to use the defaults described below.

| Opcode | Input | Use it for |
| --- | --- | --- |
| [dvnverb](#dvnverb) | Mono | A fixed, progressively darker tail |
| [edvnverb](#edvnverb) | Mono | A tail whose gain and brightness follow independent function tables |
| [bdvnverb](#bdvnverb) | Mono | Frequency-dependent stereo width, optionally changing over the tail |
| [scatterverb](#scatterverb) | Stereo | A feedback network with live decay and motion controls |
| [dplate](#dplate) | Mono | A dense, bright plate with modulated tank diffusers |
| [lushhall](#lushhall) | Stereo | A slow-building chorus hall with separate bass and treble decay |
| [wanderhall](#wanderhall) | Stereo | A shaped buildup and smooth, repeatable random movement |
| [bloomverb](#bloomverb) | Stereo | A swell lasting up to four seconds, followed by a long diffuse tail |
| [spectralverb](#spectralverb) | Mono | A diffuse pitched tail with spectral freeze and gated release |
| [springverb](#springverb) | Mono | Chirping echoes from two coupled, dispersive springs |

## Audition Spectral and Spring

[Spectral.csd](examples/Spectral.csd) and [Spring.csd](examples/Spring.csd)
use the same 44-second timeline. Each cue begins with a noise snap, then
a sustained fifth and a higher note. Set `iDry = 0` to hear the wet
returns alone after the dry reference. In the [playground](https://kunstmusik.github.io/syi-plugins/),
try Keys with Spectral or Percussion with Spring.

| Start (s) | Spectral | Spring |
| ---: | --- | --- |
| 0 | Dry reference | Dry reference |
| 2 | Csound `reverbsc` | Csound `reverbsc` |
| 8 | Open, 2,048 samples | Straight, no dispersion |
| 14 | Short window, softer pitch definition | Drip, hear the snap turn into a chirp |
| 20 | Long window, more distinct pitches | Longer travel between echoes |
| 26 | Dark, nearly centered tail | Damped reflections |
| 32 | Gated release | Saturated input |
| 38 | Freeze the fifth, then let the high note in | Short, small-amp sound |

The two scores use a common wet-energy target of half the dry reference
energy. With `--smacro:LONG=1`, the plugin decays stretch by 2.5×,
`reverbsc` feedback goes from 0.8 to 0.94 and each wet cue runs for
17 seconds. Separate trims in p5 and p6 match the two timelines.
`--smacro:PREDELAY=80` adds 80 ms to each stereo return and its allotted
time. See [longer tails and pre-delay](#longer-tails-and-pre-delay).

## spectralverb

```csound
aWetL, aWetR = spectralverb(aSend, kRT60, kHighDecay, kWidth, kFreeze, kGate, iFFTSize, iSeed)
```

Each frequency bin drives a pair of noise carriers. The pitches of a chord
can linger while the stereo texture keeps changing. Try a short window
on drums and a longer window on a held chord.

| Parameter | Range and effect |
| --- | --- |
| `kRT60` | 0.15–60 seconds. Low-frequency decay time with the gate off. |
| `kHighDecay` | 0.05–1.5 times RT60 at high frequencies. The transition centers on 2.2 kHz. Use 1 for uniform decay. |
| `kWidth` | 0–1. Zero gives identical channels, one gives independent phases. |
| `kFreeze` | Optional, default 0. At 0.5 or above, hold the last analyzed spectrum and ignore new input. Below 0.5, resume input and decay. |
| `kGate` | Optional, default 0. Increase toward 1 for a shorter, level-dependent release. Quiet partials disappear first. |
| `iFFTSize` | Optional, default 2,048. Choose 512, 1,024, 2,048, 4,096 or 8,192 samples. Zero selects the default. |
| `iSeed` | Optional integer 1–2,147,483,647. Omit or pass zero for the repeatable seed 101. |

The first wet frame follows one hop, a quarter of the FFT size. With 2,048
samples at 48 kHz this is 10.67 ms. Give the effect a sound to capture
before freezing. Starting frozen holds silence. In this example, send a
chord in the first second and keep the instrument alive through the release.

```csound
kFreeze = linseg:k(0, .999, 0, .001, 1, 2, 1, .001, 0, 1, 0)
aWetL, aWetR = spectralverb(aSend, 2.8, .7, 1, kFreeze, 0, 2048, 101)
```

See [spectral design and measurements](research/SPECTRAL.md).

## springverb

```csound
aWetL, aWetR = springverb(aSend, kRT60, kDispersion, kDamping, kDrive, iTravelMs)
```

The mono driver excites two coupled springs of slightly different lengths.
Each stereo pickup favors one spring. With a short impulse, increase
dispersion to hear the treble arrive later than the bass.

| Parameter | Range and effect |
| --- | --- |
| `kRT60` | 0.15–15 seconds. Nominal decay time before extra damping. |
| `kDispersion` | 0–1. Raises the spread of travel times across frequencies. Zero removes the chirp. |
| `kDamping` | 0–1. Higher settings remove more treble on each round trip. |
| `kDrive` | 0–1. Zero gives a linear driver. Higher settings saturate the band-limited input before the springs. |
| `iTravelMs` | Optional, 10–100 ms. Omit or pass zero for 35 ms. One-way delay of the shorter spring, before dispersion. |

Compare `springverb(aSend, 2.5, 0, .15, 0, 40)` with
`springverb(aSend, 2.5, .96, .15, 0, 40)` on a pluck. Both new opcodes
support sample rates from 8 to 384 kHz. See [spring design and measurements](research/SPRING.md).

## Audition the velvet noise variations

[DVN.csd](examples/DVN.csd) and [EDVN.csd](examples/EDVN.csd) play a dry
noise snap and a short sawtooth tone first. Each variation repeats both sounds.
The score's p7 trims match total wet energy for this excitation. Set
`iDry = 0` in instrument 2 to isolate each return after the dry reference.
See [build and render commands](#listen-and-test) below.

| DVN cue (s) | What changes | EDVN cue (s) | What to listen for |
| ---: | --- | ---: | --- |
| 0 | Dry reference | 0 | Dry reference |
| 2 | Short, 0.9 s | 2 | Coupled rooms, fast drop followed by a long tail |
| 5 | Longer, 2.2 s | 7 | Bloom, rising to a peak at 400 ms |
| 9 | Denser pulse pattern | 12 | Reverse, a causal swell ending in a sharp cut |
| 13 | Darkest width schedule | 14.5 | Gated, a 300 ms hold with a short fade |
| 17 | Brightest width schedule | 16.5 | Brightening as the level falls |
| | | 21.5 | Double bloom, a dark peak followed by a bright one |

## dvnverb

```csound
aWetL, aWetR = dvnverb(aSend, iSeconds, iDensity, iBrightness, iSeed)
```

Each randomized pulse spreads over several samples. As the response unfolds,
pulse density drops toward a quarter of its initial value (minimum 80 pulses/s)
and the maximum width grows. This darkens the late tail. `iBrightness` ranges
from 0 to 1. Higher values limit pulse width, preserving more treble.
Try `dvnverb(aSend, 1.8, 2000, .5, 101)`. The gain follows the original UDO.
Low densities and long durations can produce loud returns. Start with a small
wet trim, such as 0.15.

## edvnverb

```csound
aWetL, aWetR = edvnverb(aSend, iSeconds, iGainDbTable, iBrightnessTable, iDensity, iSeed)
```

Each curve spans the **age of the response**. A new hit starts its own
envelope even when previous hits are still ringing. A reverse envelope
swells after the excitation. To put the swell before a note, send the
excitation early.

```csound
; A 2 s bloom. With 2000 points, one table step is about 1 ms.
; Negative GEN07 preserves the actual dB and brightness values.
giGain = ftgen(0, 0, -2000, -7, -40, 400, 0, 1600, -60)
giTone = ftgen(0, 0, -2000, -7, .9, 2000, .1)

; Inside a return instrument with aSend defined
aL, aR = edvnverb(aSend, 2, giGain, giTone, 2200, 101)
out(.5*aL, .5*aR)
```

- Give positive table numbers. Tables can have different lengths. The opcode
  interpolates from the first to the last stored value, excluding guard points.
- Gain values must be −120 to 0 dB. The maximum sets the overall trim.
  At a 0 dB maximum, the two impulse responses have unit combined energy.
  Lowering the entire curve by 6 dB cuts return amplitude roughly in half.
  A 1 ms taper ends the response.
- Brightness values must be 0 to 1. The engine routes each pulse to one of
  eight energy-normalized low-pass filters or an unfiltered pulse. A rising
  curve opens the spectrum. Density stays constant throughout.

## bdvnverb

```csound
aWetL, aWetR = bdvnverb(aSend, iSeconds, iGainDbTable, iBrightnessTable, iDensity, iSeed, iWidthMs, iMode, iWidthTable)
```

Start with the same tables as `edvnverb`. **Width** is a time in milliseconds
(0–10), the radius of the relative pulse-offset distribution. At zero the two
wet channels are identical. Try **0.4** to keep the lower midrange centered,
**1.7** for coherent bass and wide treble, or **6.7** to spread the bass too.
Check the mono sum when using wide settings. Both `iMode` and `iWidthTable`
are optional and default to 0.

- **Mode 0** (default) shifts the right onset of each paired pulse by a
  random signed offset with a Hann distribution. Polarity and filter match.
- **Mode 1** filters a mid and side pair, then mixes them to target the same
  frequency-dependent coherence. Both modes use a repeatable pattern.
- **Width table** defaults to 0, which holds the width constant. Otherwise
  supply a table of multipliers from 0 to 1. Like gain and brightness, this
  curve starts again for every input sample. Filtering smooths rapid changes
  more than onset jitter. Neither approach requires an HRTF dataset.

```csound
; Start centered, reach full width one second into the two-second bloom above.
giWidth = ftgen(0, 0, -2000, -7, 0, 250, 0, 750, 1, 1000, 1)

; Inside a return instrument with aSend defined
aL, aR = bdvnverb(aSend, 2, giGain, giTone, 2200, 101, 1.7, 0, giWidth)
```

Both examples start with the same dry brush and metallic strike. Set
`iDry = 0` for isolated returns. The score's p5 values match wet energy.

| [BDVN.csd](examples/BDVN.csd) (s) | Fixed width | [BDVNWidth.csd](examples/BDVNWidth.csd) (s) | Width over time |
| ---: | --- | ---: | --- |
| 0 | Dry reference | 0 | Dry reference |
| 2 | Mono return | 2 | Constant 1.7 ms |
| 6.5 | 0.4 ms jitter | 7.5 | Jitter expands from mono |
| 11 | 1.7 ms jitter | 13 | Jitter narrows to mono |
| 15.5 | 1.7 ms filtered cross-mix | 18.5 | Width cycles at 2 Hz |
| 20 | 6.7 ms jitter | 24 | Filtered cross-mix expands from mono |
| 24.5 | Independent `edvnverb` channels | | |

### Parameters and timing for all three velvet noise opcodes

| Parameter | Accepted values |
| --- | --- |
| `iSeconds` | 0.02–30 seconds, up to 4,194,304 samples. This sets response duration. RT60 depends on the envelope. |
| `iDensity` | 100 to the sample rate in pulses/s. Try 1,500–3,000. |
| `iSeed` | Integer 0–2,147,483,647. The independent stereo variants use the seed plus 110 for the right channel. |
| Sample rate | 8–384 kHz |

All three build the response at initialization. Editing tables during
performance leaves the current response unchanged. For live transitions,
crossfade two sends and let the previous return decay.

The shared FFT engine adds 256 samples of latency (5.33 ms at 48 kHz).
Classic DVN also includes the UDO's DC blocker with 254 samples of group
delay. Allow extra time for its last pulse and filter tail. At 48 kHz,
keeping the return alive for `iSeconds + .03` after the last input is
sufficient. Each second of response at 48 kHz takes about 2.2 MiB of
persistent convolution storage in double precision. Longer responses also
require more CPU per block.

See [DVN design and reference measurements](research/DVN.md).

## Compare the plate, halls and bloom

[ReverbCompare.csd](examples/ReverbCompare.csd) plays the same brush and
inharmonic strike through six returns. [Colors.csd](examples/Colors.csd)
keeps the plate settings fixed while changing its output treatment.

| Comparison (s) | Return | Colors (s) | `kColor` | Output treatment |
| ---: | --- | ---: | ---: | --- |
| 0 | Dry reference | 0 | 0 | Modern, unprocessed |
| 2 | Csound `reverbsc` | 5 | 1 | 1980s, 11 kHz low-pass, 16-bit steps |
| 7 | `scatterverb` | 10 | 2 | 1970s, 7.5 kHz low-pass, 12-bit steps |
| 12 | `dplate` | 15 | 3 | Dark, 3.2 kHz low-pass |
| 17 | `lushhall` | 20 | 4 | Warm, 6.8 kHz low-pass and soft saturation |
| 22 | `wanderhall` | | | |
| 27 | `bloomverb` | | | |

These four opcodes share an optional final `kColor` (default 0). It rounds
to the nearest mode, clamps to 0–4 and crossfades with a 10 ms time constant.
Each low-pass is a two-pole Butterworth with cutoff limited to 45% of sample
rate. Quantization uses the orchestra's `0dbfs` and can make quiet tails
fall silent sooner. All coloration happens outside the feedback path.
The period labels refer to original tonal choices.

[SpaceAndMotion.csd](examples/SpaceAndMotion.csd) uses a click and a held
tone. Listen to the tail as the tone cuts off. The dry cue starts at 0 s and
a long plate at 2 s. Compare static and chorused `lushhall` at 10 and 18 s,
front- and back-loaded `wanderhall` at 26 and 34 s, then immediate and
1.35 s `bloomverb` attacks at 42 and 50 s.

All four support 8–384 kHz. Duplicate a mono input to both stereo inputs.
Decay times are design targets. Filtering, modulation and the initial buildup
affect measured broadband decay. Leave headroom for sustained signals.

### Audition the halls

[LushHall.csd](examples/LushHall.csd) and [WanderHall.csd](examples/WanderHall.csd)
use the same 45-second timeline. Each cue plays a bright snap followed by
a held, reed-like tone. Listen to the snap for the onset and high-frequency
detail, then follow the pitch and stereo movement as the tone dies away.
These are original settings inspired by classic Lexicon halls.

After [building the module](#listen-and-test), play either score directly.
Use the plugin extension for your platform.

```sh
csound --opcode-lib=build/reverb/reverb.dylib -odac reverb/examples/LushHall.csd
csound --opcode-lib=build/reverb/reverb.dylib -odac reverb/examples/WanderHall.csd
```

| Start | Color (`p4`) | `lushhall` | `wanderhall` |
| ---: | --- | --- | --- |
| 0 s | Dry | Reference source | Same reference |
| 2 s | Modern (0) | Gentle chorus, 3.2 s decay | Gentle drift, 3.2 s decay |
| 7 s | 1980s (1) | Same hall, 11 kHz and 16-bit steps | Same hall, 11 kHz and 16-bit steps |
| 12 s | 1970s (2) | Same hall, 7.5 kHz and 12-bit steps | Same hall, 7.5 kHz and 12-bit steps |
| 17 s | 1970s (2) | Small wood hall with light modulation | Front row with a quick, 32 ms buildup |
| 21 s | 1980s (1) | Wide chorus with audible detuning | Fast, irregular stereo drift |
| 27 s | 1970s (2) | Deep bass hall with a lingering low end | Late swell with a 380 ms spread |
| 35 s | 1980s (1) | Bright concert hall with a long tail | Slow drift across a large space |

At 2, 7 and 12 s only color and the compensating wet trim change within
each file. Compare 21 s across files to hear periodic chorus against seeded
random motion. Set `iDry = 0` for wet returns after the dry reference.
To try one setting on its own, keep its score row and change the start time
to zero. The score columns after the wet trim follow the opcode arguments
from RT60 through size. Pass `p4` last as `kColor`.

### Longer tails and pre-delay

In the [playground](https://kunstmusik.github.io/syi-plugins/), choose
**Long tail** under **Presets** and turn up **Pre-delay**. Select
**Play once** with the arrow beside **Play loop** to hear the full decay.

Use either score macro or both with the two hall scores, the
[spectral and spring scores](#audition-spectral-and-spring) and
[TailCompare.csd](examples/TailCompare.csd). Edit the `#define` values inside
`<CsScore>` to save the settings in a local copy.

```sh
csound --opcode-lib=build/reverb/reverb.dylib -odac --smacro:LONG=1 --smacro:PREDELAY=80 reverb/examples/TailCompare.csd
```

- `PREDELAY` accepts 0–500 ms and defaults to 0. It shifts both wet channels
  together. Listen for the direct snap before the first reflections.
- In the two hall scores, `LONG=1` doubles each hall's RT60 and adds
  15 seconds per wet cue. The default of 0 uses the times in the table
  above. Each cue also gains the
  selected pre-delay so the next snap stays clear of the previous return.

TailCompare plays the same dry reference, then `dvnverb`, `edvnverb`,
`bdvnverb`, `scatterverb`, `dplate`, `lushhall`, `wanderhall`, `bloomverb`,
`spectralverb` and `springverb`.
The first return starts at 2 s. With zero pre-delay the returns run for 6 s
each, or 18 s each with `LONG=1`. Long mode stretches velvet responses from
3 to 9 s, raises plate feedback from 0.68 to 0.88 and triples the other
decay times. Columns `p5` and `p6` match wet energy across all ten
algorithms for the normal and long settings respectively.

The [level test](tests/check_levels.py) checks the full mixes for clipping
and measures the **sum of squared samples across both channels** for each
complete wet cue. In the default hall scores the `p5` trims match that
energy within 0.1 dB across both files. The test also checks each of
`ReverbCompare`, `Colors`, `SpaceAndMotion`, `BDVN` and `BDVNWidth`
separately. Perceived loudness
also depends on spectrum and timing.

### dplate

```csound
aL, aR = dplate(aIn, kDecay, kDamping, kBandwidth, kDiffusion, kModDepth, kColor)
```

Try `dplate(aIn, .78, .35, .98, .75, .35)`. The five controls span 0–1.
Decay sets feedback strength. Damping removes treble on each pass, bandwidth
opens the input filter and diffusion increases allpass scattering. Modulation
depth spans 0–1 ms. Four input allpasses feed two cross-coupled arms with
signed stereo pickups. [Plate design and delay scaling](research/TANK.md#dplate)

### lushhall

```csound
aL, aR = lushhall(aInL, aInR, kRT60, kBassMult, kHighDecay, kModRate, kModDepth, iSize, kColor)
```

Try `lushhall(aInL, aInR, 3.8, 1.35, .55, .38, 1.2, 1)`.
RT60 sets midrange decay (0.15–60 s). Bass (0.25–3) and high decay
(0.05–1) multiply that time. Rate (0–3 Hz) and depth (0–5 ms) drive
eight asynchronous oscillators. Both halls accept size 0.4–2 at initialization.
[Chorus hall design](research/HALLS.md#lushhall)

### wanderhall

```csound
aL, aR = wanderhall(aInL, aInR, kRT60, kDamping, kSpin, kWander, kShape, kSpread, iSize, kColor)
```

Try `wanderhall(aInL, aInR, 4.5, .4, 1.1, 1.8, .68, 160, 1)`.
RT60 sets decay (0.15–60 s). Damping (0–1) shortens the high end.
Spin (0–3 Hz) and wander (0–5 ms) control seeded changes in delay and
pickup balance. Shape (0–1) shifts energy toward the end of the buildup.
Spread (0–400 ms) sets its duration. Changing spread quickly can bend pitch.
[Wandering hall design](research/HALLS.md#wanderhall)

### bloomverb

```csound
aL, aR = bloomverb(aInL, aInR, kRT60, kAttack, kDiffusion, kModRate, kModDepth, kColor)
```

Try `bloomverb(aInL, aInR, 9, .65, .78, .17, .45)`. RT60 spans 0.5–60 s.
Attack (0–4 s) spreads the excitation across a rising train of reflections
before the allpass cascades. Each new hit has its own swell. Diffusion
spans 0–1. Modulation rate spans 0–2 Hz and depth 0–1 (up to 3 ms).
[Bloom design and impulse measurements](research/TANK.md#bloomverb)

## scatterverb

A stereo Csound 7 reverb for sends and inserts. Short delays in the feedback
mixer spread transients quickly. The delay lengths stay fixed as you turn up
motion, so you can vary the tail without sweeping the delay read positions.
The last two arguments, `kMotion` and `iSize`, are optional.

```csound
aWetL, aWetR = scatterverb(aInL, aInR, kRT60, kHighRT60, kMotion, iSize)
```

| Argument | Range | What you hear |
| --- | --- | --- |
| `aInL`, `aInR` | audio | Both channels feed the network. For mono, pass the same signal twice. |
| `kRT60` | 0.1–60 seconds | Time for the low end to decay by 60 dB. |
| `kHighRT60` | 0.1–60 seconds | Corresponding target at the high end. Set both times equal for a flat decay. |
| `kMotion` | 0–1, default 0 | Zero keeps the mix fixed. Higher values rotate the feedback paths more deeply. |
| `iSize` | 0.25–2, default 1 | Scales all delay lengths at initialization. Larger sizes delay the onset and spread the early echoes over more time. |

The decay times are targets at DC and Nyquist. A gentle shelf centered around
3 kHz connects them. The broadband tail depends on the source spectrum. The
opcode clamps the k-rate controls and smooths changes over about 15 ms.
An out-of-range size or sample rate outside 8–1000 kHz raises an init error.

Both outputs are **wet only**. Keep the instrument running after the source
stops. Each initialization clears the tail. Leave headroom when adding the return.

```csound
; Use inside an instrument with aL and aR already defined.
aWetL, aWetR = scatterverb(aL, aR, 2.6, 1.3, .5)
out(aL + .25*aWetL, aR + .25*aWetR)
```

| Starting point | Low (s) | High (s) | Motion | Size |
| --- | ---: | ---: | ---: | ---: |
| Short room | 0.65 | 0.32 | 0 | 0.5 |
| Medium hall | 2.6 | 1.3 | 0.5 | 1 |
| Long moving tail | 7 | 3.5 | 1 | 1.6 |

## Listen and test

Run from the repository root with the [Csound 7 SDK](../README.md#build).
Use the module extension for your platform in the commands below.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target reverb
ctest --test-dir build -R '^reverb' --output-on-failure
for name in Spectral Spring TailCompare BDVN BDVNWidth ReverbCompare Colors SpaceAndMotion LushHall WanderHall DVN EDVN Compare; do
  csound --opcode-lib=build/reverb/reverb.dylib -W -3 \
    -o "build/reverb/$name.wav" "reverb/examples/$name.csd"
done
python3 reverb/research/compare.py build/reverb/reverb.dylib
```

[Compare.csd](examples/Compare.csd) repeats a short noise burst and a 220 Hz
sawtooth. Listen to the individual echoes after the burst and the pitch and
texture as the tone dies away.

| Time | Return |
| --- | --- |
| 0:00 | `reverbsc` with feedback 0.8 and cutoff 12 kHz |
| 0:04 | `scatterverb` medium hall, similar measured broadband decay |
| 0:08 | `scatterverb` long moving tail |

Set `iDry = 0` in the example to isolate the returns. The wet trims match
total energy for these test sounds, so adjust them for other material.

See the [scatterverb research notes](research/README.md) for the sources,
signal path, measurements and tradeoffs.
