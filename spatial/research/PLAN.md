# `spatial` Opcode Library — Agent Handoff & Implementation Plan

This document is the self-contained handoff guide for continuing development of
the **spatial** Csound 7 native opcode plugin library in `syi-plugins`. It
summarizes the plugin, repository conventions, verified findings from
[ANALYSIS.md](ANALYSIS.md), known quirks in the baseline CSD, the bus migration
strategy, and concrete specs for Phases 1–4.

---

## 1. Mission & Repository Rules

### Objective
Optimize Jan Jacob Hofmann's **SpatialGranulator** environment by progressively
replacing high-cost Csound User-Defined Opcodes (UDOs) and macro expansions with
native Csound 7 C opcodes in `spatial/`, while preserving musical/mathematical
equivalence (except where fixing documented bugs) and verifying parity and CPU
gains against an unmodified baseline.

### Non-Negotiable Constraints
1. **Keep SpatialGranulator source `.blue` files outside this repository.**
   Compile them into CSD via `blue-cli`. Keep
   `spatial/research/fixtures/` strictly `.csd` (enforced by
   [check_spatial.py](../tests/check_spatial.py)).
2. **Two-CSD progressive workflow**:
   - [fixtures/baseline.csd](fixtures/baseline.csd): Unmodified `blue-cli`
     disk-mode output (`sr = 48000`, `ksmps = 10`, `nchnls = 2`, `0dbfs = 1`,
     54,911 lines, 2,677,743 bytes) compiled from
     `SpatialGranulator_template_1.2.0-grouped-test.blue`. **Never hand-edit
     this file.**
   - [fixtures/native.csd](fixtures/native.csd): Progressive native-opcode port
     derived from `baseline.csd`, loaded with Csound's `--opcode-lib` flag.
     Replace one DSP unit per phase, update the checklist in its header comment,
     and benchmark/compare against `baseline.csd`.
3. **Csound 7 C99 plugin standards** (follow
   [juno60vcf.c](../../juno60vcf/src/juno60vcf.c) conventions):
   - Pure C99 (`c_std_99`), compiling with zero warnings under
     `-Wall -Wextra -Wpedantic`.
   - Zero third-party dependencies — standard C + `libm` only.
   - `#include "csdl.h"` and `#if CS_VERSION != 7` guard; use `cs_float` for
     Csound opcode audio/control arguments and `cs_double` for internal DSP
     state and math (`csound_types.h`).
   - Respect sample-accurate boundaries (`GetLocalSr(&p->h)`,
     `GetLocalKsmps(&p->h)`, `GetKsmpsOffset(&p->h)`, `GetEarlySmps(&p->h)`).
   - Scale signal-dependent thresholds/levels with `csound->Get0dBFS(csound)`
     so opcodes are `0dbfs`-invariant.
   - Use `IS_ASIG_ARG` / `IS_KSIG_ARG` when accepting `x`-rate inputs, guard
     against non-finite inputs, and flush denormals in recursive state.
4. **Never break existing targets**: Build and run the complete CTest suite.

---

## 2. Current State & Workspace Map

### Repository Layout
```text
CMakeLists.txt                       # Registers juno60vcf and spatial; CTest enabled
README.md                            # Root build/install docs + library table
juno60vcf/                           # Reference Csound 7 plugin implementation & tests
spatial/
  CMakeLists.txt                     # Builds the plugin and registers the spatial tests
  README.md                          # Library overview, build & native.csd run instructions
  src/
    spatial.c                        # Opcode registration, Ambisonic encoder and matrix builder
    reverb.c                         # 22-line modulated feedback delay network
    matrix.c                         # Caller-supplied matrix projection into an audio bus
    reflections.c                    # Moving diffuse and specular shoebox reflections
    coordinates.c                    # Shared init- and control-rate Cartesian conversion
    doppler.c                        # Smoothed linear Doppler with preallocated history
    vdelay.c                         # Vectorized write-side variable delay
    distance.c                       # Low-pass filter with level matching
    output.c                         # Array DC blocking and running peak meters
  tests/
    check_spatial.py                 # Per-channel renders, full-score checks and benchmarks
    check_reverb.py                  # Wet tap impulses, directional projection and bus semantics
    check_reflections.py             # Static and moving parity, CPU and peak RSS benchmark
    check_decoders.py                # Decoder basis signals and live speaker routes
    check_coordinates.py             # Axes, poles, wrap, input limits and fixture origin
    check_doppler.py                 # Sample parity against the Csound opcodes
    check_distance.py                # Low-pass and level-matching parity
    check_output.py                  # Array filter and peak parity
    check_phase4.py                  # Conversion, output routes and full-score timing
    profile_doppler.py               # Reference pitch probes and full-score benchmark
    check_dense.py                   # Dense legacy/native render parity and timing
  research/
    README.md                        # Research index
    ANALYSIS.md                      # Signal flow, 26-UDO inventory, ranked candidates, 1.2.0 audit
    PLAN.md                          # This handoff plan
    fixtures/
      baseline.csd                   # Unmodified blue-cli output from 1.2.0 template
      native.csd                     # Native direct encoding, global reverb and wet projection
      dense.csd                      # Self-contained stress score for dense grain processing
      dense_baseline.csd             # Matched scalar/ZAK stress score
```

### Module entry point

The Csound module entry point and the shared `OENTRY` table live in
`spatial.c`. The encoder and matrix builder share coefficient generation.
The Doppler implementations register their own opcodes at module init.

### Build & Verify Commands
From the repository root:
```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```
Target-only build/test:
```sh
cmake --build build --target spatial --parallel
ctest --test-dir build -R '^spatial' --output-on-failure
```
> [!NOTE]
> **macOS sandbox note**: Csound 7 headers and `CsoundLib64.framework` live in
> `~/Library/Frameworks/CsoundLib64.framework` (outside the workspace).
> `cmake` configure, `cmake --build`, and `ctest` execution of `/usr/local/bin/csound`
> require read/dyld access outside the workspace sandbox on macOS.

### Regenerating `baseline.csd` (If a Newer `.blue` Template Arrives)
`blue-cli` is built locally in the adjacent `blue3` checkout and `/usr/local/bin/cmask`
is installed for the project's `External` sound objects:
```sh
node /Users/stevenyi/work/blue3/packages/blue-cli/dist/blue-cli.cjs compile \
  -p /path/to/SpatialGranulator_template_X.Y.Z.blue \
  -o spatial/research/fixtures/baseline.csd
```

---

## 3. Summary of 1.2.0 Audit & Residual Quirks to Handle

Six of the eight bugs originally identified in `1.1.9` are fixed in
[fixtures/baseline.csd](fixtures/baseline.csd) (see [ANALYSIS.md §4](ANALYSIS.md)
for exact line numbers). Keep these remaining quirks in mind when designing
native opcodes and parity tests:

1. **`Ambix_Encoding_High_Order_Blending_zak` (`L5825–6302`) — sawtooth math + `reinit` + `printk`**:
   - Author relaxed `printk` from `0.1` to `0.5` (`L5835–5836`), kept
     `print iorder` (`L5845`), and added `rireturn` (`L6299`), **but** both
     `printk` lines still sit between `cycle:` (`L5829`) and
     `if iorder != korder then reinit cycle` (`L5839–5841`), resetting the
     `printk` timer on order changes.
   - **Important mathematical quirk**: In the UDO (`L5831–5832`, `L5872–5876`,
     etc.), `kfade = frac(korder)` and `iorder = int(korder)`, and order `iorder`
     is scaled by `kfade` **only when `kfade != 0`**. When `korder` rises across
     an integer (e.g. `1.9 -> 2.0 -> 2.1`), order 1 jumps to `1.0` at `2.0` and
     order 2 drops to `0.1` at `2.1` — a sawtooth discontinuity — and `instr 101`
     computes `korder = (giorder + 1) * korderfact + iorder * (1 - korderfact)`
     (`L8556`, `L9503`).
   - **Native C design**: Use clean continuous order weights for each order
     `l >= 1`: `w(l) = clamp(kOrder - (l - 1), 0.0, 1.0)`. That is smooth across
     every integer boundary (`0.0 -> 1.0` as `kOrder` crosses `[l-1, l]`) with
     zero `reinit` and zero console prints. At 1.5 the legacy weights for
     degrees 1 and 2 are 0.5 and 0. The native weights are 1 and 0.5.
     Use `giorder` as the interpolation endpoint in the port so a transition
     to seventh order ends at 7.
2. **Residual truncated $\pi$ & `kx = 0.01` clamping**:
   - `$M_PI` was adopted in `XYZ_Conversion_*` and `*_Early_Reflections_zak`,
     but `Diff_Reflection` (`L6342–6343, L6355`) and `Spec_Reflection`
     (`L6521–6522, L6537`) still use `3.1415` and `6.2831`.
   - `XYZ_Conversion_*` and early-reflection UDOs retain `kx = 0.01` clamping
     and `cosinv`/`sininv` formulas. Native C should use exact `atan2`/`hypot`
     (optionally documenting the tiny axis difference in parity tests).
3. **`Spatial_Global_Reverb_2_0` (`L7515–7833`) 96 kHz prime duplicate**:
   - In `delaytime96000:`, `idel15` (`L7640`) and `idel16` (`L7641`) both use
     `3613.000/sr`. Rates other than `44100`, `48000`, and `96000` fall through
     to the 44.1 kHz sample-count table. The native FDN gives tap 16 a
     3617-sample delay and uses distinct scaled primes at other rates.
4. **Full-score reference audio.** Supply deterministic audio for all five
   score assets in a temporary `SSDIR`: `fox.wav`, `soundin.110`,
   `fwavblnk.aiff`, `twopeaks.aiff`, and `marmstk1.wav`. Csound can return
   success after a failed GEN01 load. Check its diagnostics, frame count,
   signal energy and sample differences. This score exercises first-order FuMa
   with early reflections disabled. Test higher orders before stereo decoding.
5. **Wet projection shared the final tap's coefficients.** All 22 expansions
   of `GLOBALREVERBENCODING` write the same i-rate variable names in instrument
   30000. Once init finishes, every tap projects straight down. Isolated impulses
   expose this in both FuMa and ACN. The native fixture gives each tap its own
   matrix column. For full-score parity the test assigns the original macro's
   i-rate locals unique names per tap in a temporary copy of the reference.

---

## 4. Architecture & Incremental Bus Migration (`a[]` vs ZAK)

### Public audio type

Use one-dimensional Csound `a[]` arrays. Native opcodes can read and write
contiguous channel vectors through `ARRAYDAT.data` and its `arrayMemberSize`
byte stride. A 50-voice, 64-channel comparison on arm64 placed a fixed-layout
native type within about 2% of the array at block sizes 10 and 64. Accumulating
directly avoids a separate multichannel output buffer and summation per grain.
Keep precomputed geometry and filter state private to the opcode.

Set channel capacity at init. Use the SDK type lookup
`csound->GetType(csound, "a")` and check the shape before writing. The mixer
declares `WI` (writes to input) so Csound can order concurrent global-bus
access. Writers and the bus use the same local block size. Writers leave
samples outside their active interval alone. The final consumer reads and
clears the bus once per block with Csound's `clear`.

### Array buses in `native.csd`

[The native fixture](fixtures/native.csd) uses 64 Ambisonic channels in
`gaAmbi[]`, 18 VBAP speaker channels in `gaVbap[]`, and one reverb send
channel in `gaRevSend[]`. The VBAP wrapper calls Csound's array-output
`vbap`, then adds it with `spatial_bus_mix`. The mono send uses the same
opcode with an audio-rate scalar. Both forms preserve contributions from
other notes outside the writer's active sample range.

Instrument 30000 consumes and clears the send. Instrument 32000 consumes
the selected output bus and clears both outputs each block. Legacy VBAP
speaker slots 1–18 map to indices 0–17 of `gaVbap[]`. The encoded VBAP file
keeps two silent padding channels. The original ZAK routes remain in
[the baseline](fixtures/baseline.csd).

### Source Organization & Opcode Naming
- Keep `spatial/src/spatial.c` as the module entry point and split
  implementations by domain as the library grows (e.g.,
  `ambix.c`, `fdn_reverb.c`, `early_refl.c`, `coords.c`), adding them to
  `add_library(spatial MODULE ...)` in [spatial/CMakeLists.txt](../CMakeLists.txt).
- Use the `spatial_` prefix for public opcodes.

---

## 5. Phased Implementation Plan

The direct encoder, global reverb, matrix projection, Ambisonic early
reflections and Phase 4 output paths are implemented.

### Phase 1 — Higher-Order Ambisonics Encoder (ACN/SN3D 0–7 & FuMa 0–3)

All 22 direct-sound writers now use the native mixer. The 16-second stock
score matches the baseline to `1.11e-16` in stereo. A separate seventh-order
render with diffuse and specular reflections enabled matched across all 64
channels before decoding, with a maximum absolute error of `3.46e-10`. The
stock score's median CPU time was 3.539 seconds with the UDO and 3.421 seconds
with the native mixer, within the run-to-run spread. On the 50-voice score
the reference UDO + ZAK used 4.856 CPU seconds, the returned
array plus summation used 0.753 seconds, and the in-place mixer used 0.498
seconds. See the
[benchmark configuration and measurements](../README.md#50-voice-benchmark).

- **Replaces in `baseline.csd`**:
  - `Ambix_Encoding_High_Order_zak` (`L5456–5824`)
  - `Ambix_Encoding_High_Order_Blending_zak` (`L5825–6302`)
  - `FuMa_Encoding_2nd_3rd_Order_zak` (`L5353–5421`)
- **Opcode interfaces**:
  - `aOut[] = spatial_ambix_enc(aSig, kAzim, kElev, kOrder, iFormat, iSmooth, iMaxOrder)`
    (overwrites `aOut[0..N-1]`)
  - `spatial_ambix_enc_mix(aBus, aSig, kAzim, kElev, kOrder, iFormat, iSmooth, iMaxOrder)`
    (accumulates `+=` directly into `aBus[0..N-1]` — primary workhorse for
    per-grain encoding)
  - Both calls accept optional `iFormat`, `iSmooth` and `iMaxOrder`.
    - `kAzim`, `kElev`: degrees (matching UDOs), k-rate.
    - `kOrder`: `0 .. 7` (`iFormat = 0` ACN/SN3D, default) or `0 .. 3`
      (`iFormat = 1` FuMa). Fractional `kOrder` smoothly weights order `l` by
      `clamp(kOrder - (l - 1), 0, 1)`.
    - `iMaxOrder` fixes the number of output channels to `(iMaxOrder+1)^2`.
      By default the returned array uses the format maximum. The mixer uses
      the largest complete order that fits the supplied bus and format.
      Explicit maxima must fit. Reject out-of-range controls. Overwrite clears
      inactive channels and the mixer preserves contributions from other sources.
    - `iSmooth` defaults to 1. Start at the first direction immediately, then
      linearly ramp changed gains across the active samples of the block.
      Use 0 for stepped UDO parity and for timing equivalent work.
- **C Implementation**:
  - Compute azimuth harmonics `(cos(m*A), sin(m*A))` for `m = 1..7` via angle
    addition recurrence from a single `sin(A), cos(A)` pair.
  - Compute associated Legendre polynomials `P_l^m(sin E)` via standard upward
    recurrence using `sin(E)` and `cos(E)` (zero `pow()` calls).
  - Multiply by compile-time SN3D (or FuMa) normalization constants; for FuMa,
    apply the exact channel ordering (`W, X, Y, Z, R, S, T, U, V, K..Q`) and
    gains matching `bformenc1` / `Ambix_to_FuMa_conversion` (`W = 1/sqrt(2)`, etc.).
  - Guard `GetKsmpsOffset` / `GetEarlySmps`.
- **Verification**:
  - Parity tests in [check_spatial.py](../tests/check_spatial.py) comparing
    against `Ambix_Encoding_High_Order_zak` (all orders `0..7`, cardinal +
    oblique azimuth/elevation including poles `±90°` and `180°`) and
    `FuMa_Encoding_2nd_3rd_Order_zak` (`0..3`), plus `ksmps` 1/10/32/100,
    fractional order sweep smoothness, `0dbfs`, and invalid arg errors.
  - Benchmark (`--benchmark`): 50 simultaneous 7th-order voices vs UDO.
  - Progressive swap in `native.csd` (direct encoder calls in `instr 100–400`
    writing to `gaAmbi[]` + bridge in `instr 32000`).

### Phase 2 — Multichannel FDN and configurable projection

Instrument 30000 calls `spatial_global_reverb` for 22 raw filtered wet taps
and `spatial_matrix_mix` to sum them into `gaAmbi[]`. The static matrix
has one row per output and one column per input. `spatial_ambix_matrix`
builds the template's directions at init. The mixer also accepts arbitrary
rectangular matrices. The native fixture removes both legacy reverb UDOs
and the projection macro. The original definitions remain in the baseline.

The FDN evaluates the 22-line scattering junction from the preceding sample's
filtered outputs, using the original deterministic interpolated modulators
and one-pole feedback damping. At 48 kHz and modulation depth 1 its delay
rings use 37,864 samples (302,912 bytes with doubles), compared with
8,448,000 bytes for the original one-second buffers.

The parity tests excite every tap in isolation, check modulated and fixed
delays against the original UDO at 44.1 and 48 kHz, and measure RT60,
high-frequency energy and individual tap energies. The projection is checked
against a separate instance of the reference macro for every direction at
orders 0–3 in both formats. The full-score benchmark includes a corrected UDO
control to isolate the cost of the native reverb and projection.
On the full 16-second score, the corrected UDO path took 3.331 CPU seconds,
the native encoder with the corrected UDO reverb took 3.349 seconds, and the
native encoder with native reverb and projection took 2.022 seconds. The
maximum sample difference from the corrected UDO stereo render was `3.65e-8`.
[Results and reproduction commands](../README.md#full-score-benchmark)

### Phase 3 — Six-wall diffuse and specular early reflections

`spatial_early_ref_mix` replaces the Ambisonic calls to
`Diffuse_Early_Reflections_zak` and `Specular_Early_Reflections_zak` in
all 22 spatializers. It computes either six-path family or both together
and accumulates into `gaAmbi[]`. Diffuse paths preserve the third-order cap.
Specular paths use the configured order.

The common high-frequency loss is shared. Each path applies its
distance-dependent lowpass, low shelf and level matching before writing to
its own delay history. This preserves the timing of filter changes for
moving sources. Delay smoothing starts at the first calculated position,
then follows the reference half-time. A bounded source radius can reduce
history storage without sharing or moving path filters.

The tests cover direct comparisons with the legacy geometry and separate
comparisons with a reference that only changes the axis and angle math.
The reflection-enabled fixture compares all 64 ACN channels before decoding.
The stock score has both paths disabled, so Phase 3 uses its own moving
50-voice benchmark with diffuse and specular paths enabled.

The benchmark used 98.524 CPU seconds with the UDOs and 4.576 seconds
with the native mixer and the same 200 ms histories. Bounding the source
radius reduced delay storage from 43.95 to 10.46 MiB across all 50 voices
and peak process RSS from 135.0 MiB in the UDO run to 30.4 MiB.
[Results and reproduction command](../README.md#early-reflection-benchmark)

### Phase 4 — Coordinate/Doppler Helpers & `instr 32000` Output/Decoder Utilities

The initial routing migration is complete. The native fixture uses arrays
for the reverb send, Ambisonic field and VBAP speakers. A moving-source
render matched the preceding native fixture sample for sample on the mono
send, stereo output and all 18 VBAP speakers with one and four threads.
[Routing tests](../tests/check_spatial.py)

The fixed speaker decoders and the virtual speaker projections for binaural
decoding now use `spatial_matrix_mix`. The second-order octagon and
12-speaker binaural paths retain the k-rate CO/SH mix. The cube's live
route retains CO. The third-order octagon and binaural ring share a matrix.
The per-channel tests compare basis signals and moving audio against the
original decoder UDOs. [Decoder tests](../tests/check_decoders.py)

`spatial_xyz2aed` now replaces the 20 i-rate and 11 k-rate Cartesian
conversions. It uses exact `atan2` and `hypot` with azimuth in `[0, 360)`,
zero azimuth at the poles, and zero distance at the origin. The complex
Cartesian instruments skip the reverb pre-delay when it rounds to zero
samples. [Coordinate tests](../tests/check_coordinates.py)

The two existing Doppler paths produce the expected steady pitch at
12 m/s. In the 24-source profile, the two-second bypass render used
0.012 CPU seconds, `doppler` used 0.047 seconds and the 1024-point
`vdelayxw` path used 1.363 seconds.
[Profile and reproduction command](../README.md#doppler-profile)

The quality comparison found a 0.80 dB carrier loss and a −28 dBc folded
image on the 8 kHz test with `doppler`. The 1024-point path stayed flat in
the tone probes and tracked fast trajectory changes more closely. It also
showed pre-ringing on isolated full-band clicks. The paired audition
includes both a plucked source and a bright pass-by.
[Measurements and listening command](../README.md#doppler-quality-comparison)

The native fixture uses `spatial_doppler` for the smoothed linear path
and `spatial_vdelayxw` for the 1024-point path. The linear path keeps
preallocated source and audio history. The sinc path vectorizes the
existing write kernel. All 22 spatializers call a typed Csound 7 UDO
that dispatches on the existing init-time setting.
[Doppler interfaces](../README.md#doppler-opcodes)
[Full-score parity and timing](../README.md#full-score-with-doppler-enabled)

All 22 spatializers use `spatial_distance_filter` for the low-pass and
level matching after Doppler. Instrument 32000 uses a fixed AmbiX-to-FuMa
matrix with the legacy gains at the decode boundary. Array DC blocking
and peak detection retain the selected channel counts, per-channel
filter state, and encoded and decoded meter behavior.
[Phase 4 parity and timing](../README.md#phase-4-output-parity-and-benchmark)

### Follow-up — UHJ, VBAP reflections, and dense testing

The UHJ decoder computes one Hilbert quadrature from the weighted input
and uses delays for the two in-phase terms. The new-style UDO keeps the
original 1,024-sample delay. The VBAP routes use native wall taps and
legacy-compatible azimuths with Csound's per-tap panning.

The [dense CSD](fixtures/dense.csd) exercises overlapping, moving grains
with local reverb and selectable named-channel and scheduling work.
Direct and scheduled control partition the voice buses at startup using
the configured Csound thread count. Scheduled producers write the named
channels, and read-only spatial workers can run on separate buses after
the producers finish the block. The output instrument merges the active
groups before global reverb and stereo projection.
The dense fixture can also store the scheduled producers' control and
audio blocks in bounded `k[]` and `a[]` slots. Each bus group owns a bank,
and the ring keeps slots live through the last processing block. The named
and array routes retain the same producer and worker lifetimes.
Keep these synthetic attribution measurements alongside profiles of a
real Blue project when evaluating larger orchestration changes.

The optional native binaural path keeps the existing virtual speaker
projection and input-time CO/SH blend. It uses captured legacy FIRs with
the ear delays folded in and shares the inverse FFT across speakers for
each ear. [Binaural convolution](../README.md#binaural-convolution)

### Out of Scope for `spatial` C Library (Tracked for Future Template Refactor)
- **Per-grain `chnget`/`chnset` & `schedule` orchestration**: Each grain creates
  ~40 unique string channels (`gi_instance`) and spawns up to 10 sub-instruments.
  Optimizing that requires refactoring the Blue instrument template rather than
  DSP opcodes.
- **SH-domain binaural decoding**: Replacing 12× / 8× `hrtfstat` + `delay` in
  `Binaural_Decode_2nd_order` / `Binaural_Decode_3rd_order` with SH-domain
  HRIR convolution can be evaluated after Phase 4.

---

## 6. Per-Phase Verification Checklist

Before closing any phase:
1. **Unit & parity tests**: Expand [check_spatial.py](../tests/check_spatial.py)
   (Python 3 stdlib only, isolated `CS_USER_PLUGINDIR` / `OPCODE7DIR` /
   `OPCODE7DIR64`, 64-bit floating-point renders, `--benchmark` flag mirroring
   [check_juno60vcf.py](../../juno60vcf/tests/check_juno60vcf.py)).
2. **Full-CSD parity & speedup**: Render both
   [fixtures/baseline.csd](fixtures/baseline.csd) and
   [fixtures/native.csd](fixtures/native.csd) with all five temporary input
   assets, compare finite non-silent audio, and record timing for the relevant
   workload. Keep the opt-in 50-voice benchmark separate from correctness.
3. **Update docs & checklists**:
   - Update the replacement checklist in [fixtures/native.csd](fixtures/native.csd).
   - Update [spatial/README.md](../README.md) with opcode signatures, usage
     examples and benchmark notes, and keep the root
     [library table](../../README.md) current.
4. **Full build & CTest pass**:
   ```sh
   cmake --build build --parallel
   ctest --test-dir build --output-on-failure
   ```
   Confirm zero compiler warnings, 100% CTest pass (`juno60vcf`,
   `juno60vcf_research`, `spatial`, `spatial_reverb`, `spatial_reflections`,
   `spatial_decoders`, `spatial_coordinates`),
   and CSD-only spatial fixtures.
