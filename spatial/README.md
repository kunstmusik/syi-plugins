# spatial

Native Csound 7 opcodes for Ambisonic encoding, reverberation and multichannel
mixing. Audio moves between the opcodes as one-dimensional `a[]` arrays.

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
projection onto every channel through third order. The full-score test runs
the original score, a reference with the macro coefficients scoped by tap,
and the native fixture, all with the same deterministic temporary audio.

On the double-precision build the 22 modulated impulse responses matched
within `1.59e-11`. At feedback 0.7, modulation 1 and cutoff 5 kHz, both
responses gave a 0.633-second RT60 estimate. With the projection corrected,
maximum absolute error was `3.65e-8` in the 16-second stereo render and
`3.46e-10` in the 64-channel reflection scene. The stereo render differed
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

## Progressive native CSD

The progressive fixture uses the in-place mixer for the direct sound in all
22 spatializers. Instrument 30000 reads the mono send from ZAK channel 70 and
projects the wet taps into the same array. Instrument 32000 combines that
array with the remaining ZAK signals before decoding.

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
