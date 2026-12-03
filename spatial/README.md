# spatial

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

## Build and verify

From the repository root, follow the [build instructions](../README.md#build):

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target spatial --parallel
ctest --test-dir build -R '^spatial$' --output-on-failure
```

To verify all libraries in the repository:

```sh
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

The spatial test compares each encoded channel to the original UDOs before
decoding, checks moving sources and overlapping writers, and renders both full
fixtures with deterministic temporary samples. The maximum absolute difference
on a double-precision build was `1.11e-16` in the 16-second stereo score and
`3.46e-10` across 64 channels in a seventh-order score with both diffuse and
specular reflections enabled.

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

The stock 16-second first-order FuMa score spent much less time in the
encoder. On the same build its median was 3.539 CPU seconds with ZAK and
3.421 seconds with the native mixer. The individual timings overlapped.

## Progressive native CSD

The progressive fixture uses the in-place mixer for the direct sound in all
22 spatializers. Instrument 32000 combines that array with the remaining ZAK
signals before decoding. The stock score requires `fox.wav`, `soundin.110`,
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
