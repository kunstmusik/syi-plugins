# spatial

Native Csound 7 opcodes for Ambisonic encoding, early reflections,
reverberation and multichannel mixing. Audio moves between the opcodes as
one-dimensional `a[]` arrays.

## Ambisonic encoders

Encode a mono signal into a three-dimensional Ambisonic sound field. Use
`spatial_ambix_enc` for an independent audio array, or let several sources
accumulate into one caller-owned bus with `spatial_ambix_enc_mix`.

```csound
aOut[] spatial_ambix_enc aSig, kAzimuth, kElevation, kOrder [, iFormat, iSmooth, iMaxOrder]
spatial_ambix_enc_mix aBus[], aSig, kAzimuth, kElevation, kOrder [, iFormat, iSmooth, iMaxOrder]
```

- Azimuth and elevation are in degrees. Zero azimuth faces front, +90° azimuth
  faces left, and +90° elevation points up.
- `iFormat = 0` (default) selects ACN channel order and SN3D normalization,
  orders 0–7. The first four channels are W, Y, Z, X. `iFormat = 1` selects
  FuMa, orders 0–3, beginning with W, X, Y, Z and a W gain of `1/sqrt(2)`.
- `iMaxOrder` sets capacity at init. An explicit maximum gives the returned
  array `(iMaxOrder + 1)^2` channels. With the default of -1 the encoder uses
  the format maximum. Initialize the mixer destination first. Its default
  maximum is the highest complete order that fits both the format and the bus.
  An explicit maximum must fit.
- `kOrder` selects any value from 0 to the chosen maximum. At 1.5, degrees 0
  and 1 are at full gain and degree 2 is at half gain. A falling order clears
  the unused channels of a returned array. The mixer preserves other sources
  and spare channels. The writer and its destination use the same `ksmps`.
- `iSmooth = 1` (default) starts at the first direction immediately and ramps
  subsequent gain changes across the active samples of the block. Use 0 for
  stepped coefficients or direct comparison with fixed-order UDOs. Controls
  must be finite. A nonfinite input audio sample contributes silence.

For a first-order field, allocate four channels and clear them after the last
reader has consumed the block. Schedule the output instrument for the duration
of the sources. This example uses a four-channel orchestra output.

```csound
nchnls = 4
gaField[] init 4

instr 1
  aSig oscili 0.1, 440
  kAzimuth line 0, p3, 180
  spatial_ambix_enc_mix gaField, aSig, kAzimuth, 0, 1
endin

instr 2
  out gaField
  clear gaField
endin
```

For a local first-order field, use
`aField[] spatial_ambix_enc aSig, kAzimuth, 0, 1, 0, 1, 1`.

## Reverb and matrix projection

```csound
aWet[] spatial_global_reverb aSend, iFeedback, iModDepth, iCutoffHz
spatial_matrix_mix aBus[], aInputs[], iMatrix[][]
iMatrix[][] spatial_ambix_matrix iAzimuths[], iElevations[], iOrder [, iFormat]
```

`spatial_global_reverb` returns the 22 filtered wet delay lines in the order
of the SpatialGranulator reverb. The mono send enters each line. Feedback
gain (−1 to 1) also sets the gain of the returned taps, so zero gives silence.
`iModDepth=0` gives fixed delays and 1 gives the reference pitch modulation.
The modulation excursion must leave at least one sample of delay on every
line. Cutoff is in Hz, from zero to Nyquist. Each instance starts with empty
delays and the original 22 deterministic seeds. Keep the instance running
after the send ends to hear its tail.

`spatial_matrix_mix` adds `sum(iMatrix[row][col] * aInputs[col])` into each
corresponding bus channel. Supply a finite, rectangular i-rate matrix with
one column per input and one row per destination. The opcode takes a copy at
init. The bus may have extra channels, and the input and bus may be the same
array. Use the same local `ksmps` for both. Clear a shared bus after its last
reader. Nonfinite source samples contribute silence.

`spatial_ambix_matrix` builds that matrix from a pair of equally sized
azimuth and elevation arrays in degrees. Its integer order and format use
the same conventions as the encoder. A custom routing or speaker matrix can
be supplied directly. For example, this stereo return averages alternate taps
onto left and right. The output instrument can also mix in the dry sound.

```csound
nchnls = 2
instr 1
  aSend mpulse 0.25, 0
  aWet[] spatial_global_reverb aSend, 0.7, 1, 5000
  iStereo[][] init 2, 22
  iTap = 0
  while iTap < 22 do
    iStereo[iTap % 2][iTap] = 1 / 11
    iTap += 1
  od
  aBus[] init 2
  spatial_matrix_mix aBus, aWet, iStereo
  out aBus
  clear aBus
endin
```

The reverb reproduces the 44.1 and 48 kHz reference delay tables. At 96 kHz
tap 16 uses 3617 samples, correcting the reference's duplicate of tap 15
at 3613. Other rates scale the 48 kHz delays and select distinct nearby primes.

## Audio bus mixing

```csound
spatial_bus_mix aBus[], aSignal
spatial_bus_mix aBus[], aInputs[]
```

The mono form adds into channel zero. The array form adds channel for
channel from the start of the destination. Both use unity gain. Initialize
the destination with enough channels at the writer's local `ksmps`. Each
writer adds only within its active sample range, so overlapping notes can
share the bus. Clear the bus after its last reader.

## Shoebox early reflections

```csound
spatial_early_ref_mix aBus[], aSig, kAzimuth, kElevation, kDistance, iFront, iSide, iCeiling, iDamp, iHighDampHz, iLfBoost, iUnit, iOrder [, iMode, iFormat, iMaxDist]
```

The listener sits at the center of a rectangular room. The three wall
distances are positive half-dimensions in room units, and `iUnit` is meters
per room unit. Angles use the encoder's degree conventions. `kDistance` is
the source radius in room units. `iDamp` scales the reflected signal,
`iHighDampHz` sets wall high-frequency loss, and `iLfBoost` scales the
distance-dependent low shelf.

- Mode 0 adds six diffuse paths, mode 1 six specular paths, and mode 2
  (the default) adds both. Format 0 (default) is ACN/SN3D and format 1
  is FuMa. Diffuse paths write through third order, or through the requested
  order when lower. Specular paths can write through seventh order in ACN.
- The bus must already have enough channels for the chosen format, order and
  mode, and use the caller's local `ksmps`. The opcode adds only reflected
  sound. Use the encoder for the direct source and keep the note active while
  the reflection tail plays.
- Delays use 345 m/s, 100 ms half-time smoothing, and cubic interpolation.
  A nonzero `iMaxDist` sets a maximum source radius for the note, allowing
  smaller wall histories. Moving beyond that bound raises a performance
  error. The default zero accepts any source radius and uses the reference's
  200 ms delay rings and long-delay wrap.
- Wall directions use `atan2` with full-precision angles. On and near the
  axes, the native path can differ from the UDOs because the UDOs displaced
  coordinates by 0.01 and used rounded angle constants.

## Cartesian coordinates

```csound
iAzimuth, iElevation, iDistance spatial_xyz2aed iX, iY, iZ
kAzimuth, kElevation, kDistance spatial_xyz2aed kX, kY, kZ
```

Both rates use the same conversion. Positive X faces front, positive Y
points left, and positive Z points up. Azimuth wraps to `[0, 360)` degrees.
Elevation runs from −90° to +90°. The distance uses the same units as X, Y
and Z. At either pole the azimuth is zero, and the origin returns three
zeros. Nonfinite coordinates and distances outside Csound's numeric range
raise an error at the calling rate.

The native fixture uses the conversion for every Cartesian source. It
bypasses the fixed reverb pre-delay when the computed time rounds to zero
samples. The tests cover axes and poles, signed zero, both sides of the
azimuth wrap, near-axis coordinates, and an active source at the origin.

## Build and verify

From the repository root, follow the [build instructions](../README.md#build):

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target spatial --parallel
ctest --test-dir build -R '^spatial' --output-on-failure
```

To verify all libraries in the repository:

```sh
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

The tests compare every encoder channel and all 22 wet taps to the original
UDOs. They check impulse arrivals, decay, high-frequency energy, and each tap's
projection onto every channel through third order. The early-reflection tests
check static impulses, moving sources, and bounded delay storage. The
full-score test runs the original score, a reference with the macro
coefficients scoped by tap, and the native fixture using the same
deterministic temporary audio.

For off-axis sources, maximum absolute error versus the original reflection
UDOs was `3.98e-7` for static impulses and `1.54e-7` for moving sources.
With the same exact angle math in the reference, those errors fell to
`1.10e-11` and `3.50e-11`.

On the double-precision build the 22 modulated impulse responses matched
within `1.59e-11`. At feedback 0.7, modulation 1 and cutoff 5 kHz, both
responses gave a 0.633-second RT60 estimate. With the projection corrected,
maximum absolute error was `3.65e-8` in the 16-second stereo render. The
64-channel scene with native reflections matched the reference with corrected
axis geometry to `3.75e-10`. The stereo render differed
from the unmodified baseline by a peak of `0.045108` at `0dbfs=1`.

## 50-voice benchmark

Add `--benchmark` to time 50 simultaneous moving seventh-order voices. The
benchmark checks all 64 output channels on a short render, then times the
same score with disk output disabled. It uses stepped gains, 48 kHz,
`ksmps=10`, one Csound performance thread and four seconds of audio.

```sh
python3 spatial/tests/check_spatial.py build/spatial/spatial.dylib --benchmark
```

Medians of three runs per path on macOS arm64, Csound 7.0 with double samples
and a Release plugin build. The speedup compares CPU time on this encoder workload.

| Encoding and accumulation | CPU time | Wall time | CPU speedup |
| --- | ---: | ---: | ---: |
| Reference UDO + ZAK | 4.856 s | 8.253 s | 1.00× |
| `spatial_ambix_enc` + array addition | 0.753 s | 1.392 s | 6.45× |
| `spatial_ambix_enc_mix` | 0.498 s | 0.757 s | 9.75× |

## Early-reflection benchmark

```sh
python3 -B spatial/tests/check_reflections.py build/spatial/spatial.dylib --benchmark
```

The scene has 50 moving voices, both reflection paths enabled, and a
64-channel ACN/SN3D bus. It renders four seconds at 48 kHz and `ksmps=10`
with one performance thread and disk output disabled. The harness checks
output parity before timing three interleaved runs per path. Peak RSS is for
the whole Csound process. The separate delay-storage figure covers only the
12 per-voice rings.

Measured on macOS arm64 with a Release plugin and Csound 7.0 double
samples. The bounded run declares `iMaxDist=1.2` for a trajectory whose
maximum source radius is 1.18 room units.

| Reflection path | CPU time | Wall time | Peak RSS | Delay storage for 50 voices |
| --- | ---: | ---: | ---: | ---: |
| Reference UDOs + ZAK | 98.524 s | 102.263 s | 135.0 MiB | 43.95 MiB |
| Native, default 200 ms history | 4.576 s | 4.893 s | 64.1 MiB | 43.95 MiB |
| Native, bounded source radius | 4.373 s | 4.497 s | 30.4 MiB | 10.46 MiB |

The default native configuration was 21.5× faster by CPU time for this
scene. With bounded history, CPU time fell to 4.373 seconds (22.5× speedup)
and peak process RSS was 77% lower than the UDO render.

## Full-score benchmark

```sh
python3 spatial/tests/check_spatial.py build/spatial/spatial.dylib --benchmark-full-score
```

This runs the complete 16-second first-order FuMa score with all five test
assets. The corrected UDO, native-encoder control and fully native reverb
all use the same 22 directions. The unmodified baseline measures the original
single-direction output separately. The harness reports median CPU and wall
times over four interleaved runs per path, with one Csound performance thread
and disk output disabled.

Measured on macOS arm64 with Csound 7.0, double samples, a Release build,
48 kHz and `ksmps=10`.

| Full-score path | CPU time | Wall time |
| --- | ---: | ---: |
| Original baseline, shared downward direction | 3.325 s | 3.449 s |
| UDO encoder and UDO reverb, corrected directions | 3.331 s | 3.434 s |
| Native encoder and UDO reverb, corrected directions | 3.349 s | 3.475 s |
| Native encoder, reverb and matrix projection | 2.022 s | 2.117 s |

With the same corrected directions, the full native path used 39% less CPU
time than the UDO path (1.65× speedup). Replacing only the reverb and
projection in the native-encoder control saved 1.327 CPU seconds per score.

## Doppler profile

```sh
python3 -B spatial/tests/profile_doppler.py
```

The profile reproduces the two Doppler branches in the fixture. It measures
steady pitch with one source going from 36 to 12 meters or from 12 to 36
meters over two seconds, then times the audio processing for 24 sources
split evenly between those trajectories. CPU and wall times are medians of
three interleaved runs per path at 48 kHz, `ksmps=10`, and one thread with
disk output disabled. Bypass provides the cost of the same oscillator,
trajectory and output work.

On macOS arm64 with Csound 7.0 double samples, both Doppler paths shifted a
1 kHz source to 1036.04 Hz while approaching and 966.39 Hz while receding.
Those pitches match the expected steady shift for a source moving at
12 m/s and a sound speed of 345 m/s.

| Path | CPU time | Wall time |
| --- | ---: | ---: |
| Bypass | 0.012 s | 0.022 s |
| `doppler` with 6 Hz smoothing | 0.047 s | 0.058 s |
| `vdelayxw` with 1024 interpolation points | 1.363 s | 1.377 s |

These timings cover the isolated Doppler workload. The stock fixture has
Doppler disabled.

## Progressive native CSD

All 22 spatializers use audio arrays for routing. The Ambisonic bus
`gaAmbi[]` carries direct sound, enabled early reflections, and the late
reverb return. Direct and reflected VBAP signals use Csound's `vbap` and
accumulate into the 18-channel `gaVbap[]` bus. The VBAP file still has two
silent padding channels after the 18 speakers.

Instrument 30000 reads the one-channel `gaRevSend[]` bus, projects the wet
taps into the Ambisonic bus when selected, and clears the send. Instrument
32000 reads the selected output bus and clears both output buses. The
baseline fixture retains the original ZAK routes for comparison.

With one and four performance threads, the routing tests compare all 18
speakers, both file padding channels, and the mono send and stereo reverb
tail. A separate check renders overlapping notes that start and stop inside
an audio block.

### Fixed decoder matrices

Plain stereo, square, cube, and octagon use row-major gain tables with
`spatial_matrix_mix`. Rows follow the original speaker order and columns
follow each decoder's FuMa input order. The cube route uses its Controlled
Opposites (CO) matrix. The second-order octagon and 12-speaker binaural
projection retain the k-rate blend between CO and Spherical Harmonics (SH).
`gkrelcoef=1` selects CO and `gkrelcoef=0` selects SH. The third-order
octagon and binaural virtual ring share the `bformdec1` mode 4 coefficients.
The binaural paths apply their HRTFs and per-ear delays after projection.

The decoder suite excites each input separately and checks every output
against the original UDO. It also exercises the live fixture routes with
moving audio and checks the CO/SH blend at both endpoints and during a sweep.

### Reverb projection and score assets

In the original orchestra, all 22 reverb macro expansions share their
i-rate coefficient variables. At performance time every tap uses the last
point, straight down. The native fixture fixes this by assigning each tap its
own matrix column and positioning it at its specified azimuth and elevation.
The wet field uses at most third order, including in higher-order direct scenes.
The stock score requires `fox.wav`, `soundin.110`,
`fwavblnk.aiff`, `twopeaks.aiff`, and `marmstk1.wav` on Csound's sound-file
search path. [Native fixture](research/fixtures/native.csd) · [Baseline](research/fixtures/baseline.csd)

```sh
csound --opcode-lib=build/spatial/spatial.dylib -n spatial/research/fixtures/native.csd
```

Use `.so` on Linux or `.dll` on Windows.

## Research

See [research/README.md](research/README.md),
[research/PLAN.md](research/PLAN.md), and
[research/ANALYSIS.md](research/ANALYSIS.md) for the signal-flow breakdown,
complete UDO inventory, ranked native opcode candidates, 1.2.0 bug-fix audit,
and phased implementation plan.
