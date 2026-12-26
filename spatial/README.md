# spatial

Native Csound 7 opcodes for Ambisonic encoding, early reflections,
reverberation, Doppler, multichannel mixing and output processing.
Multichannel audio uses one-dimensional `a[]` arrays. Declare the dimensions
on the left when creating an array, then pass the array by name in calls.
The signatures below show all arguments. Optional trailing arguments can
be omitted to use the documented defaults.

## Ambisonic encoders

Encode a mono signal into a three-dimensional Ambisonic sound field. Use
`spatial_ambix_enc` for an independent audio array, or let several sources
accumulate into one caller-owned bus with `spatial_ambix_enc_mix`.

```csound
aOut[] = spatial_ambix_enc(aSig, kAzimuth, kElevation, kOrder, iFormat, iSmooth, iMaxOrder)
spatial_ambix_enc_mix(aBus, aSig, kAzimuth, kElevation, kOrder, iFormat, iSmooth, iMaxOrder)
```

Both calls accept optional `iFormat`, `iSmooth` and `iMaxOrder`.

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
gaField[] = init(4)

instr 1
  aSig = oscili:a(0.1, 440)
  kAzimuth = line:k(0, p3, 180)
  spatial_ambix_enc_mix(gaField, aSig, kAzimuth, 0, 1)
endin

instr 2
  out(gaField)
  clear(gaField)
endin
```

For a local first-order field, use
`aField[] = spatial_ambix_enc(aSig, kAzimuth, 0, 1, 0, 1, 1)`.

## Reverb and matrix projection

```csound
aWet[] = spatial_global_reverb(aSend, iFeedback, iModDepth, iCutoffHz)
iMatrix[][] = spatial_ambix_matrix(iAzimuths, iElevations, iOrder, iFormat)
spatial_matrix_mix(aBus, aInputs, iMatrix)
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
azimuth and elevation arrays in degrees. Its integer order and optional
`iFormat` (default 0) use the same conventions as the encoder. You can also
supply a custom routing or speaker matrix directly. This stereo return
averages alternate taps onto left and right. The output instrument can
also mix in the dry sound.

```csound
nchnls = 2
instr 1
  aSend = mpulse:a(0.25, 0)
  aWet[] = spatial_global_reverb(aSend, 0.7, 1, 5000)
  iStereo[][] = init(2, 22)
  iTap = 0
  while iTap < 22 do
    iStereo[iTap % 2][iTap] = 1 / 11
    iTap += 1
  od
  aBus[] = init(2)
  spatial_matrix_mix(aBus, aWet, iStereo)
  out(aBus)
  clear(aBus)
endin
```

The reverb reproduces the 44.1 and 48 kHz reference delay tables. At 96 kHz
tap 16 uses 3617 samples, correcting the reference's duplicate of tap 15
at 3613. Other rates scale the 48 kHz delays and select distinct nearby primes.

## Audio bus mixing

```csound
spatial_bus_mix(aBus, aSignal)
spatial_bus_mix(aBus, aInputs)
iThreads = spatial_thread_count()
```

The mono form adds into channel zero. The array form adds channel for
channel from the start of the destination. Both use unity gain. Initialize
the destination with enough channels at the writer's local `ksmps`. Each
writer adds only within its active sample range, so overlapping notes can
share the bus. Clear the bus after its last reader.

`spatial_thread_count` reports Csound's configured performance-thread count
at initialization.

## Shoebox early reflections

```csound
spatial_early_ref_mix(aBus, aSig, kAzimuth, kElevation, kDistance,
    iFront, iSide, iCeiling, iDamp, iHighDampHz, iLfBoost, iUnit, iOrder,
    iMode, iFormat, iMaxDist)
aTaps[], kAzimuths[] = spatial_early_ref_taps(aSig, kAzimuth, kElevation, kDistance,
    iFront, iSide, iCeiling, iDamp, iHighDampHz, iLfBoost, iUnit,
    iMode, iMaxDist)
```

The mixer accepts optional `iMode`, `iFormat` and `iMaxDist`. The taps
call accepts optional `iMode` and `iMaxDist`.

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
- `spatial_early_ref_mix` uses full-precision wall directions. On and near
  the axes, output can differ from the Ambisonic UDOs because those UDOs
  displaced coordinates by 0.01 and used rounded angle constants.
- `spatial_early_ref_taps` supplies the wet mono taps and matching
  azimuths in degrees for 2D speaker panning. Each family is ordered
  +X, −X, +Y, −Y, +Z, −Z. Mode 2 emits all six diffuse taps followed by
  all six specular taps. It preserves the VBAP UDOs' angle constants and
  coordinate clamps. The fixture pans each tap with its own stateful
  Csound `vbap` instance.

With both reflection paths active, 50 moving VBAP voices used 1.403 CPU
seconds with the native taps and 7.505 seconds with the scalar reflection
UDOs. Median peak RSS was 92.0 MiB and 95.6 MiB respectively. Both use the
same array panner and bus. The one-second benchmark uses 48 kHz, `ksmps=10`,
one performance thread, and the median of three renders on macOS arm64.

```sh
python3 -B spatial/tests/check_reflections.py build/spatial/spatial.dylib --benchmark-vbap
```

## Cartesian coordinates

```csound
iAzimuth, iElevation, iDistance = spatial_xyz2aed(iX, iY, iZ)
kAzimuth, kElevation, kDistance = spatial_xyz2aed(kX, kY, kZ)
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

## Doppler opcodes

```csound
aOut = spatial_doppler(aIn, kSourceM, kMicM, iSpeed, iSmoothHz, iMaxHistory)
aOut = spatial_vdelayxw(aIn, aDelaySeconds, iMaxDelay, iWidth, iSkipInit)
```

`spatial_doppler` matches the smoothed linear path in Csound. Source and
microphone positions are k-rate scalars along one axis. Use meters with a
speed of sound in meters per second. The fixture uses 345 m/s and 6 Hz
smoothing. Passing −1 for the speed or smoothing selects Csound's defaults
of 340.29 m/s and 6 Hz respectively. Choose `iMaxHistory` in seconds to cover
the expected propagation delay. The opcode allocates the history at init
and raises a performance error if it runs out of capacity.

`spatial_vdelayxw` uses the same write-side interpolation as Csound's
`vdelayxw`, including the 1024-point window used by the fixture. Supply an
audio-rate delay in seconds and a maximum delay in seconds at init. The
fractional write kernel uses two-lane SIMD in double-precision GCC or Clang
builds on arm64 and SSE2 targets. Other builds and rings shorter than the
window use the scalar kernel. The optional `iSkipInit` defaults to 0.
A nonzero value preserves previous state and window on reinit with the
same buffer length.
For delays shorter than half the window, early taps can wrap to the end
of the ring, as in Csound's `vdelayxw`.

The fixture's typed Csound 7 UDO `ApplySpatialDoppler` dispatches on
`gidoppler` at init. Use 0 for bypass, 1 for smoothed linear, or 2 for the
1024-point path. `giDopplerHistory` sets the linear history in seconds.

## Distance filter and output utilities

```csound
aOut = spatial_distance_filter(aIn, kCutoffHz)
spatial_dcblock2(aBus, iChannels, iOrder, iSkipInit)
spatial_peak(kPeaks, aBus, iChannels, iOffset)
```

`spatial_distance_filter` combines Csound's k-rate `butterlp` and
`balance2` with its default 10 Hz level detector. It supports in-place
filtering and preserves the reference cutoff behavior above Nyquist.
The fixture applies it after Doppler at `22000 * sqrt(kDrev)`, with
`kDrev` the reciprocal of distance.

`spatial_dcblock2` applies Csound's `dcblock2` to the first
`iChannels` channels in place, with independent history for each channel.
The optional `iOrder` and `iSkipInit` both default to 0.
`iOrder=0` selects the scalar default of 128. A nonzero `iSkipInit` retains
filter history across reinit when the effective order is unchanged. The
filter writes zeros outside the active frames of the selected channels.

`spatial_peak` updates the caller's running absolute peak for each of the
first `iChannels` audio channels over the note's active frames. Write zeros to
the relevant elements of `kPeaks[]` to reset them. The optional `iOffset`
selects the first destination index and defaults to zero. Both array opcodes
accept up to 64 channels.

## Binaural convolution

```csound
aStereo[] = spatial_binaural(aSpeakers, iKernels, iHop)
```

For `N` speaker feeds, supply `2 * N` FIR rows with a common tap count.
The first `N` rows feed the left ear and the next `N` rows feed the right
ear, both in speaker order. Include any per-ear delay in the causal taps.
The opcode copies the filters at init and adds `iHop` samples of latency.
Use a power-of-two hop of at least four samples. One forward FFT per input
is shared across both ears, and each ear uses one inverse FFT per hop.

The optional path in [native.csd](research/fixtures/native.csd) uses the
same virtual speakers, CO/SH blend, HRTFs, and ear delays as its legacy
decoder. Generate its banks from Csound's installed HRTF files. The bank
generator captures the legacy impulses and removes the common scheduling
hop, which the native opcode restores during processing.

```sh
python3 spatial/research/prepare_binaural.py "$HRTF_DIR" binaural-banks --rate 48000
python3 -B spatial/tests/check_binaural.py build/spatial/spatial.dylib --hrtf-dir "$HRTF_DIR" --benchmark
```

In the fixture, select `gidecchnls=2.2` for second-order binaural or
`gidecchnls=2.3` for third-order binaural. Set `INCDIR` to the generated
bank directory and pass `--omacro:SPATIAL_BINAURAL=1` to Csound to enable
the grouped convolution. The default route uses `hrtfstat` and `delay`.
The banks must match the sample rate and decoder order.

Both ears matched the legacy decoder at 44.1, 48, and 96 kHz in impulse
and moving-input tests, with the same onset and tail and a peak sample
difference of `4.86e-17`. With the full 16-second fixture at 48 kHz, the
maximum difference was `1.39e-16` at both one and four threads.

These decoder timings are medians of three interleaved no-output renders
of a 60-second moving-input score at 48 kHz, `ksmps=10`, and one thread
on macOS arm64 with Csound 7 double samples.

| Decoder | Legacy CPU / wall | Shared inverse FFT CPU / wall |
| --- | ---: | ---: |
| Second order | 1.646 / 1.680 s | 1.154 / 1.175 s |
| Third order | 1.076 / 1.095 s | 0.783 / 0.836 s |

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

These timings cover the isolated Csound Doppler reference workload. The
stock fixture defaults to bypass.

### Full score with Doppler enabled

```sh
python3 -B spatial/tests/profile_doppler.py --full-score build/spatial/spatial.dylib
```

The full-score check changes only the Doppler opcode between the two
renders. It compares the stereo samples and times the 16-second score
with one and four performance threads for each mode. Timings are medians
of three interleaved renders with sound-file output disabled.

On macOS arm64 with Csound 7.0 double samples at 48 kHz and `ksmps=10`,
the linear path was sample-identical and the sinc path had a peak stereo
error of `1.94e-16` at both thread counts.

| Doppler path | Threads | Csound CPU | Spatial CPU | Csound wall | Spatial wall |
| --- | ---: | ---: | ---: | ---: | ---: |
| Smoothed linear | 1 | 1.371 s | 1.360 s | 1.425 s | 1.413 s |
| Smoothed linear | 4 | 2.579 s | 2.572 s | 1.357 s | 1.376 s |
| 1024-point sinc | 1 | 1.679 s | 1.629 s | 1.727 s | 1.700 s |
| 1024-point sinc | 4 | 3.824 s | 3.524 s | 1.683 s | 1.596 s |

### Doppler quality comparison

```sh
python3 -B spatial/tests/compare_doppler.py --output /tmp/spatial-doppler-listening
```

The comparison renders both algorithms from the same audio and trajectories
at 48 kHz and `ksmps=10`. On a 12 m/s approach and recession, these were
the measured carrier gain relative to 250 Hz and the RMS of everything
outside the fitted carrier, expressed in dB relative to that carrier.

| Source tone | `doppler` carrier gain | `doppler` residual | Reference carrier gain |
| ---: | ---: | ---: | ---: |
| 1 kHz | −0.01 dB | −63.9 dBc | 0.00 dB |
| 4 kHz | −0.20 dB | −39.5 dBc | 0.00 dB |
| 8 kHz | −0.80 dB | −26.7 dBc | 0.00 dB |
| 12 kHz | −1.82 dB | −18.3 dBc | 0.00 dB |
| 16 kHz | −3.30 dB | −11.6 dBc | 0.00 dB |

The reference residual stayed below −85 dBc in these probes. The 8 kHz
`doppler` probe produced a folded image 28 dB below the carrier, at 6.56 kHz
approaching and 9.34 kHz receding. These results are consistent with the
high-frequency attenuation and images of linear interpolation. The table
removes the reference's frequency-independent gain of about +0.31 dB on
approach and −0.30 dB on recession. [Delay-line interpolation](https://www.dsprelated.com/freebooks/pasp/Delay_Line_Interpolation.html)

In the sharp reversal probe, the pitch transition took 54.5 ms with
`doppler` and 1.3 ms with the reference, measured from 10% to 90% of the
change. The fixture's `doppler` path smooths distance at 6 Hz, so this
comparison includes that smoothing. In the isolated single-sample click
probe, the reference also produced pre-ringing. Its loudest sample 1–10 ms
before the click peak was roughly 40 dB below that peak.

The cheaper path is a practical choice for dense or bandwidth-limited
sources where rounded pitch motion suits the scene. The 1024-point path
preserves the top end and follows fast motion more closely, which matters
most for exposed bright material. The generated ZIP contains level-matched
A/B clips of a pluck and a bright pass-by. The pluck pair aligns arrival
time once. The pass-by retains the two paths' timing differences. These
measurements inform the choice. Listener preference depends on the source,
mix, and playback. [ITU-R small-impairment listening method](https://www.itu.int/rec/R-REC-BS.1116-3-201502-I/en)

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

The UHJ decoder uses one Hilbert transform and two aligned delays. The
stock stereo score matched the original UDO within `1.11e-16` at one and
four threads. In the stock 16-second score the decoder change reduced
median CPU from 1.475 to 1.359 seconds at one thread, and from 2.798 to
2.487 seconds at four threads.

### Phase 4 output parity and benchmark

The fixture's `AmbixToFuMa` UDO reuses `spatial_matrix_mix` before decoding.
Its 16-channel map uses the original rounded gains. Instrument 32000
applies optional DC blocking on the selected bus before taking the output
snapshot. Encoded and decoded meters accumulate independently, and the
FuMa W meter uses the original gain correction and periodic reset.

To compare against the native fixture before these changes, extract it to
a temporary file and use it for both parity and timing.

```sh
reference=$(mktemp)
git show 963c21f:spatial/research/fixtures/native.csd > "$reference"
python3 -B spatial/tests/check_phase4.py build/spatial/spatial.dylib --reference "$reference" --benchmark
```

With DC enabled, the moving-source fixture matched within `3.33e-16`
across all tested ACN, FuMa, VBAP, UHJ, square and cube channels at one
and four threads. The full stereo score matched within `2.36e-16`.

The benchmark uses the full 16-second score with third-order ACN decoded
to UHJ and DC enabled, at 48 kHz and `ksmps=10`. Times are medians of three
interleaved renders on arm64 macOS with Csound 7.0 double samples.

| Threads | Previous CPU | Native CPU | Previous wall | Native wall |
| ---: | ---: | ---: | ---: | ---: |
| 1 | 1.501 s | 1.480 s | 1.568 s | 1.533 s |
| 4 | 2.896 s | 2.825 s | 1.447 s | 1.419 s |

### Dense testing example

[dense.csd](research/fixtures/dense.csd) is a standalone stereo score with
350 scheduled grain notes and 50 overlapping voices at steady state. It
uses synthesized sources, moving Cartesian trajectories, both kinds of
early reflection, per-grain local reverb, and the global wet return.

```sh
csound --opcode-lib=build/spatial/spatial.dylib -j1 -o dense.wav spatial/research/fixtures/dense.csd
csound --opcode-lib=build/spatial/spatial.dylib -j4 -n spatial/research/fixtures/dense.csd
csound --opcode-lib=build/spatial/spatial.dylib -j4 -n --omacro:DENSE_CONTROL=2 spatial/research/fixtures/dense.csd
csound --opcode-lib=build/spatial/spatial.dylib -j4 -n --omacro:DENSE_BUS_GROUPS=1 spatial/research/fixtures/dense.csd
```

Use `-n` for timing runs. Set `--omacro:DENSE_CONTROL=0` for inline
control, `1` for named-channel reads and writes, `2` for scheduled
producers using named channels, or `3` for scheduled producers using
reusable array slots. The modes produce the same audio within
floating-point roundoff. Use `--omacro:DENSE_LOCAL_REVERB=0`
to disable the local reverb and `--omacro:DENSE_DOPPLER=0` or `2` for bypass
or 1024-point Doppler. The
default is linear Doppler. `--smacro:DENSE_WAVES=N` sets the number of
25-note waves and a render length of `1 + 0.25 * N` seconds.

`DENSE_BUS_GROUPS=0` (the default) chooses one pair of buses per configured
Csound thread in direct and scheduled modes, up to four pairs. Scheduled
producers write the named channels before read-only workers process the
same block. Workers on separate buses can run concurrently. The
named-channel read/write mode defaults to one pair because its workers
share a channel write dependency. Use `--omacro:DENSE_BUS_GROUPS=1`
through `4` to force a layout. The fixture
prints the selected count at startup. Each group writes to its own field
and send arrays, and the output instrument merges them before the global
reverb and stereo projection.

The `spatial_dense_bus` test checks automatic and explicit selections,
each control path, and stereo parity. Scheduled-array mode also runs four
waves to exercise slot reuse. Each slot holds three audio and six control
values and stays assigned for at least 750 ms for a 500 ms grain.

```sh
python3 -B spatial/tests/check_dense.py build/spatial/spatial.dylib --control-benchmark
```

The transport benchmark compares the two scheduled paths with the same
50-voice peak at 14 and 56 waves. The 14-wave run also measures the inline
path, which computes controls inside the grain.

At 14 waves, these are medians of three interleaved no-output renders on
macOS arm64 with Csound 7 double samples.

| Threads | Named wall / peak RSS | Slots wall / peak RSS | Inline wall / peak RSS |
| ---: | ---: | ---: | ---: |
| 1 | 5.006 s / 61.4 MiB | 7.491 s / 73.0 MiB | 4.828 s / 58.6 MiB |
| 4 | 3.558 s / 62.2 MiB | 6.095 s / 74.4 MiB | 1.538 s / 59.7 MiB |

At 56 waves, one no-output render per case gave these results.

| Threads | Named wall / peak RSS | Slots wall / peak RSS |
| ---: | ---: | ---: |
| 1 | 19.391 s / 64.6 MiB | 27.408 s / 73.5 MiB |
| 4 | 19.458 s / 65.8 MiB | 23.685 s / 74.7 MiB |

The slot banks have fixed capacity. The array path had higher peak RSS
and longer wall time at both lengths. Inline controls gave the shortest
14-wave renders. Both scheduled paths were bit-identical over the tested
14-wave score at one and four threads.

On the full dense score in direct mode, the automatic layout gave these
wall times on macOS arm64. Each value is the median of three interleaved
no-output renders.

| Threads | Forced layout | Forced wall | Automatic layout | Automatic wall |
| ---: | ---: | ---: | ---: | ---: |
| 1 | 4 groups | 4.201 s | 1 group | 4.423 s |
| 2 | 1 group | 5.101 s | 2 groups | 2.396 s |
| 4 | 1 group | 4.792 s | 4 groups | 1.388 s |

The full stereo score matched the one-group reference within `4.02e-16`.
The one-thread default uses the single pair directly and skips the
merge. Earlier scratch timings varied in which single-thread layout
finished faster.

In scheduled mode, the previous shared-bus fixture (`bb3885d`) and the
read-only workers rendered the same 350 grains with automatic bus selection.
The figures are medians of three interleaved no-output renders on macOS arm64
with Csound 7 double samples.

| Threads | Previous groups | Previous CPU / wall | Read-only groups | Read-only CPU / wall |
| ---: | ---: | ---: | ---: | ---: |
| 1 | 1 | 4.529 / 4.583 s | 1 | 4.454 / 4.484 s |
| 4 | 1 | 26.929 / 6.790 s | 4 | 11.856 / 3.012 s |

The stereo renders were bit-identical at one thread and differed by at most
`4.03e-16` at four threads. Median peak RSS at four threads was 60.5 MiB
before the change and 61.6 MiB with read-only workers.

These are historical medians of three no-output renders with one shared
bus pair on macOS arm64 with Csound 7 double samples.

| Control path | 1-thread CPU / wall | 1-thread peak RSS | 4-thread CPU / wall | 4-thread peak RSS |
| --- | ---: | ---: | ---: | ---: |
| Direct | 3.000 / 3.028 s | 56.8 MiB | 13.371 / 3.393 s | 57.0 MiB |
| Named channels | 3.194 / 3.223 s | 58.0 MiB | 14.472 / 3.704 s | 58.0 MiB |
| Scheduled helper | 3.222 / 3.254 s | 59.0 MiB | 19.586 / 4.984 s | 59.5 MiB |

With direct control at one thread, disabling local reverb reduced CPU to
2.719 seconds and peak RSS to 45.6 MiB. Each named-channel grain creates
nine channels. With at least two waves, `DENSE_WAVES` changes the number of
grain instances while keeping the same peak overlap.
In one 56-wave run per mode, the direct score used 56.8 MiB peak RSS and
the scheduled-helper score used 63.1 MiB. This longer score schedules
1,400 grains at the same 50-voice peak overlap.

### Dense before-and-after comparison

[dense_baseline.csd](research/fixtures/dense_baseline.csd) runs the same
score with Csound's scalar opcodes, the legacy reflection and global reverb
UDOs, and ZAK routing. It can run with Csound 7 alone. Both scores use
third-order ACN/SN3D projected to stereo, the same 22 wet directions, and
the same per-grain local reverb. The baseline uses the corrected reflection
geometry, independent wet projection gains, and the same active-frame
gain ramp on direct sound so its output can be compared sample by sample.

```sh
csound -j1 -o dense-baseline.wav spatial/research/fixtures/dense_baseline.csd
python3 -B spatial/tests/check_dense.py build/spatial/spatial.dylib --benchmark --bus-groups 1
```

The comparison renders both scores at one and four threads before timing.
It uses the default 350 grains, direct control, linear Doppler, and both
reflection families. Timing runs disable sound-file output. This measures
the combined changes exercised by the dense ACN score.

Both fixtures rendered 216,000 stereo frames in the shared-bus comparison.
Each produced identical samples at one and four threads. The peak difference
between the fixtures was `4.00e-12` on the left and `3.34e-12` on the right.

These are medians of three interleaved runs per fixture on macOS arm64
with Csound 7 double samples at 48 kHz and `ksmps=10`. CPU time is the
process total across its threads.

| Threads | Legacy CPU | Native CPU | Legacy wall | Native wall | Wall speedup | Peak RSS, legacy → native |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 35.678 s | 2.956 s | 35.870 s | 2.985 s | 12.02× | 128.5 → 56.8 MiB |
| 4 | 154.253 s | 13.459 s | 39.003 s | 3.465 s | 11.26× | 128.7 → 56.9 MiB |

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
