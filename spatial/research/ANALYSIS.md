# SpatialGranulator Optimization Analysis

Technical analysis of [fixtures/baseline.csd](fixtures/baseline.csd) (compiled
via `blue-cli` from `SpatialGranulator_template_1.2.0-grouped-test.blue`, with
the `.blue` source kept out of the repository) and its progressive native port
[fixtures/native.csd](fixtures/native.csd) to identify User-Defined Opcodes
(UDOs), macro expansions, and per-voice DSP chains that benefit most from
conversion into native Csound 7 opcodes in `spatial`.

---

## 1. Project Overview & Signal Flow

`SpatialGranulator` (author: Jan Jacob Hofmann, `title = SpatialGranulator`,
compiled disk-mode baseline `sr = 48000`, `ksmps = 10`, `nchnls = 2`,
`0dbfs = 1`; 54,911 lines total) is a modular spatialization and granular
synthesis environment with 26 emitted UDOs (24 global UDOs plus
`Spatial_Global_Reverb` and `Spatial_Global_Reverb_2_0` from the enabled
`instr 30000`).

Its spatial audio processing executes across three tiers:

1. **Per-grain spatializers (many simultaneous instances)**
   - Active spatializer instruments:
     - `instr 101`–`109`: `SPATIAL AED GRANULATOR (complex)`
     - `instr 200`–`209`: `SPATIAL XYZ GRANULATOR (complex)`
     - `instr 300`: `SPATIAL AED GRANULATOR (simple)`
     - `instr 400`: `SPATIAL XYZ GRANULATOR (simple)`
   - Complex spatializers include a copying unit (`schedule p1, ...`) that can
     spawn multiple delayed/shifted grain copies per score note.
   - Each spatializer instance:
     1. Computes grain trajectory, modulation, and optional correlation/copy
        offsets (calling `XYZ_Conversion_i_time` / `XYZ_Conversion_k_time` in
        the XYZ variants).
     2. Spawns up to 9–10 sub-instruments (`schedule`) for sweeps, jitter, mod,
        LFO, pulse, envelope, 1–2 sound sources, and up to 4 chained effects,
        communicating via dynamically generated `chnget`/`chnset` string channels.
     3. Applies Doppler shift (`doppler` or 1024-point `vdelayxw`), distance
        lowpass filtering (`butterlp` + `balance2`), optional 6 diffuse early
        reflections (`Diffuse_Early_Reflections_zak`), and optional 6 specular
        early reflections (`Specular_Early_Reflections_zak`).
     4. Applies distance attenuation (`1/kD`) and reverb send delay (`delay` +
        `zawm` into ZAK channel `70`), optional per-grain `reverbsc`, and finally
        encodes the direct signal into ZAK channels `0..63` (`VBAP_zak`,
        `FuMa_Encoding_2nd_3rd_Order_zak`, `Ambix_Encoding_High_Order_zak`, or
        `Ambix_Encoding_High_Order_Blending_zak`).

2. **Global Spatial Reverb (1 always-on instance: `instr 30000`)**
   - `SPATIAL GLOBAL REVERB 2.0` (`instr 30000`, line 53691).
   - Reads ZAK channel `70` (`zar 70`), feeds the 22-delay-line FDN UDO
     `Spatial_Global_Reverb_2_0` (running internally at `setksmps 1`), and
     expands the `$GLOBALREVERBENCODING(1..22)` macro 22 times to encode each
     tap into ZAK channels `0..15` (FuMa or ACN/SN3D up to 3rd order).
     The expansions share i-rate coefficient variables, so the baseline
     sends all 22 taps downward. The native fixture gives each tap its own
     direction, as verified with separate impulses.

3. **Decoding & Output Unit (1 always-on instance: `instr 32000`)**
   - `DECODING & OUTPUT UNIT, 3rd ORDER AMBISONICS` (`instr 32000`, line 53838).
   - Reads up to 64 ZAK channels (`zar 0..63`), clears `zacl 0, 70` and
     `zkcl 0, 1`, runs optional per-channel `dcblock2`, computes `peak` / `printk`
     levels, optionally writes mono or multichannel files via `fout`, optionally
     converts ACN/SN3D to FuMa (`Ambix_to_FuMa_conversion` /
     `Ambix_to_FuMa_rename`), and decodes to stereo, UHJ, binaural, square,
     cube, or octagon layouts.

---

## 2. Complete UDO & Hot Macro Inventory

### Emitted UDO Definitions in `baseline.csd` (26 UDOs; plus 1 disabled `instr 30000` 1.0 UDO omitted by `blue-cli`)

| # | CSD Lines | UDO Name | Signature (`out <- in`) | Lines | Call Frequency | Notes |
| --- | --- | --- | --- | ---: | --- | --- |
| 1 | L5145–5179 | `Ambix_to_FuMa_conversion` | `aaaaaaaaaaaaaaaa <- aaaaaaaaaaaaaaaa` | 35 | 1× global | ACN/SN3D to FuMa 3rd-order remap + scale |
| 2 | L5180–5208 | `Ambix_to_FuMa_rename` | `aaaaaaaaaaaaaaaa <- aaaaaaaaaaaaaaaa` | 29 | 1× global | Pass-through channel copy |
| 3 | L5209–5253 | `XYZ_Conversion_k_time` | `kkk <- kkk` | 45 | 1× / XYZ grain | k-rate Cartesian to AED |
| 4 | L5254–5300 | `XYZ_Conversion_i_time` | `iii <- iii` | 47 | 2× / complex XYZ grain | i-rate Cartesian to AED |
| 5 | L5301–5321 | `Doppler_Shift_Calculation` | `k <- ki` | 21 | 0 (legacy/unused) | `delayk` velocity ratio |
| 6 | L5322–5352 | `VBAP_zak` | `0 <- ak` | 31 | Up to 13× / grain | 18-ch `vbap` + 18× `zawm` |
| 7 | L5353–5421 | `FuMa_Encoding_2nd_3rd_Order_zak` | `0 <- akki` | 69 | Up to 13× / grain | `bformenc1` + up to 16× `zawm` |
| 8 | L5422–5455 | `FuMa_Encoding_2nd_3rd_Order_zak_old` | `0 <- akki` | 34 | 0 (legacy/unused) | Older `bformenc1` + `zawm` |
| 9 | L5456–5824 | `Ambix_Encoding_High_Order_zak` | `0 <- akki` | 369 | Up to 13× / grain | ACN/SN3D 0th–7th order + up to 64× `zawm` |
| 10 | L5825–6302 | `Ambix_Encoding_High_Order_Blending_zak` | `0 <- akkk` | 478 | 1× / grain (if blending) | Uses `reinit` + debug `printk`/`print` + 64× `zawm` |
| 11 | L6303–6419 | `Diff_Reflection` | `0 <- akkkkkkiiiiii` | 117 | 6× / grain (diffuse ER on) | `tone` + `pareq` + `balance` + `reinit` + `portk` + `interp` + `vdelay3` + encoder |
| 12 | L6420–6468 | `Diffuse_Early_Reflections_zak` | `0 <- akkkiiiiiiii` | 49 | 1× / grain (diffuse ER on) | Polar→Cartesian + `tone` + 6× `Diff_Reflection` |
| 13 | L6469–6601 | `Spec_Reflection` | `0 <- akkkkkkiiiiii` | 133 | 6× / grain (specular ER on) | `tone` + `pareq` + `balance` + `reinit` + `portk` + `interp` + `vdelay3` + encoder |
| 14 | L6602–6660 | `Specular_Early_Reflections_zak` | `0 <- akkkiiiiiiii` | 59 | 1× / grain (specular ER on) | Polar→Cartesian + `tone` + 6× `Spec_Reflection` |
| 15 | L6661–6677 | `Stereo_Decode` | `aa <- aa` | 17 | 1× global (stereo mode) | 2× `sum` |
| 16 | L6678–6698 | `UHJ_Decode` | `aa <- aaa` | 21 | 1× global (UHJ mode) | 3× `hilbert2` + matrix |
| 17 | L6699–6940 | `Binaural_Decode_2nd_order` | `aa <- aaaaaaaaak` | 242 | 1× global (binaural 2nd) | 12 virtual speakers (24× `sum` + blend) + 12× `hrtfstat` + 24× `delay` |
| 18 | L6941–7031 | `Binaural_Decode_3rd_order` | `aa <- aaaaaaaaaaaaaaaa` | 91 | 1× global (binaural 3rd) | `bformdec1 4` + 8× `hrtfstat` + 16× `delay` |
| 19 | L7032–7063 | `Square_Decode_2nd_order_CO` | `aaaa <- aaaa` | 32 | 1× global (square mode) | 4× `sum` |
| 20 | L7064–7104 | `Cube_Decode_2nd_order_CO` | `aaaaaaaa <- aaaaaaa` | 41 | 1× global (cube mode) | 8× `sum` |
| 21 | L7105–7145 | `Cube_Decode_2nd_order_SH` | `aaaaaaaa <- aaaaaaa` | 41 | 1× global (cube mode) | 8× `sum` |
| 22 | L7146–7180 | `Octagon1_Decode_2nd_order_CO` | `aaaaaaaa <- aaaaa` | 35 | 1× global (octagon 2nd) | 8× `sum` |
| 23 | L7181–7215 | `Octagon1_Decode_2nd_order_SH` | `aaaaaaaa <- aaaaa` | 35 | 1× global (octagon 2nd) | 8× `sum` |
| 24 | L7216–7228 | `Octagon1_Decode_3rd_order` | `aaaaaaaa <- aaaaaaaaaaaaaaaa` | 13 | 1× global (octagon 3rd) | Wraps `bformdec1 4` |
| 25 | L7229–7514 | `Spatial_Global_Reverb` | `aaaaaaaaaaaaaaaaaaaaaa <- aiii` | 286 | 0 (uncalled) | Legacy 22-ch predecessor in `instr 30000` (2.0) |
| 26 | L7515–7833 | `Spatial_Global_Reverb_2_0` | `aaaaaaaaaaaaaaaaaaaaaa <- aiii` | 319 | 1× global | 22-line FDN at `setksmps 1`; `delayr 1` × 22; 44.1/48/96k tables |

### Hot Macro Expansion

- **`$GLOBALREVERBENCODING(1..22)`** (defined in `baseline.csd` prior to UDOs, expanded **22 times** inside `instr 30000` at lines 53795–53816):
  For each of the 22 fixed icosahedron directions `(iA1..iA22, iE1..iE22)`, computes up to 16 i-rate spherical-harmonic gains (`0..3` order FuMa or ACN/SN3D), scales `arev1..arev22` into 16 a-rate signals, and dispatches up to 16 `zawm` writes per tap (**up to 352 a-rate multiplies + 352 `zawm` calls per k-cycle**).

---

## 3. Ranked Native Opcode Candidates

### Tier 1 — Highest CPU & Memory Impact (Prioritize First)

#### 1. Higher-Order Ambisonics Encoder (`ACN/SN3D` 0th–7th order & `FuMa` 0th–3rd order, with smooth fractional order blending)
- **Replaces**: `Ambix_Encoding_High_Order_zak`, `Ambix_Encoding_High_Order_Blending_zak`, `FuMa_Encoding_2nd_3rd_Order_zak`, and the 22× `$GLOBALREVERBENCODING` expansion in `instr 30000`.
- **Why it matters**:
  - Called **1× per direct grain + 6× in diffuse ER + 6× in specular ER = up to 13× per active grain**, plus **22× in global reverb**.
  - At 7th order (`64` channels), `Ambix_Encoding_High_Order_zak` currently evaluates ~100+ k-rate `sin`, `cos`, and `^` (`pow`) operations, creates 64 separate a-rate vectors, and dispatches 64 `zawm` opcodes per call — up to **832 `zawm` calls per k-cycle per grain** when both early-reflection units are enabled.
  - `Ambix_Encoding_High_Order_Blending_zak` triggers `reinit cycle` whenever the integer order changes and executes `printk`/`print` on every grain.
- **Native C optimization**:
  - Compute all azimuth harmonics `cos(m*A), sin(m*A)` up to `m = 7` via Chebyshev/angle-addition recurrence from a single `sin(A), cos(A)`, and elevation polynomials `P_l^m(sin E)` via standard associated Legendre recurrences (zero `pow()`, only 2 trig calls total).
  - Precompute SN3D / FuMa normalization constants at compile time or `init`.
  - Support continuous fractional `kOrder` (`0.0 .. 7.0`) directly in the k-rate coefficient loop with zero `reinit` and zero console prints.
  - Optionally ramp channel gains linearly across `ksmps` frames to eliminate zipper noise on fast-moving grains.
  - Multiply `asig[n]` and accumulate directly into the output bus in one tight inner loop.

#### 2. 22-Line Spatial Global FDN Reverb and Ambisonic Projection

The implemented FDN returns its wet taps as an audio array. A separate matrix
mixer projects them into any caller-defined layout. The original optimization
estimate below predates the discovery of shared macro coefficients.
[Implementation and full-score benchmark](../README.md#full-score-benchmark)
- **Replaces**: `Spatial_Global_Reverb_2_0` (L7515–7833) + 22× `$GLOBALREVERBENCODING(1..22)` in `instr 30000` (and legacy `Spatial_Global_Reverb`).
- **Why it matters**:
  - `Spatial_Global_Reverb_2_0` forces **`setksmps 1`**, executing `sum`, 22× `randi`, 22× `delayr` / `deltapi` / `delayw`, and 22× `tone` on **every single sample**: ~135 Csound opcode dispatches/sample (~**6.48 million opcode calls/second** at 48 kHz), continuously for the entire duration of the score even when reverb input is silent.
  - **Baseline dry-run observation**: Running `csound -n baseline.csd` (16-second score, where `instr 7300` deletes its note at `t = 0` because `fox.wav` is not bundled, leaving zero audio excitation) takes **~3.46s CPU / 3.61s wall time** almost entirely in `instr 30000` (`setksmps 1` global reverb on silence) and `instr 32000`.
  - Each `delayr 1` allocates a 1-second delay line (`22 × 48000 × 8 B ≈ 8.45 MB` at 48 kHz), even though the longest prime delay is `2243` samples (~46.7 ms at 48 kHz), wasting ~95% of delay memory and thrashing L1/L2 cache.
  - Outputting 22 separate a-rate buffers into Csound then triggers 22× `$GLOBALREVERBENCODING` expansions (up to 352 multiplies + 352 `zawm` calls/k-cycle).
- **Native C optimization**:
  - Fuse the 22-line Householder FDN scattering junction, linear-interpolated modulated delay lines (sized to actual max prime delay + modulation headroom, ~400 KB total at 48 kHz), 22 one-pole `tone` filters, and the **precomputed fixed `22 × (N+1)^2` icosahedron Ambisonic projection matrix** into a single C opcode.
  - Eliminates `setksmps 1` Csound dispatcher overhead, keeps all 22 delay lines and filter states cache-friendly, supports any host sample rate (generating/scaling distinct prime delay lengths instead of hardcoding 44.1/48/96 kHz), and avoids projecting 22 static directions through trig/ZAK every k-cycle.

#### 3. 6-Wall Early Reflections Engine (Diffuse + Specular Shoebox Room + Fused Encoding)
- **Replaces**: `Diffuse_Early_Reflections_zak` + 6× `Diff_Reflection`, and `Specular_Early_Reflections_zak` + 6× `Spec_Reflection`.
- **Why it matters**:
  - Enabling diffuse + specular early reflections spawns **12 nested UDO instances per grain**.
  - Each of the 12 reflection UDOs allocates its own 200 ms `vdelay3` buffer (`12 × 9600 × 8 B ≈ 922 KB/grain` at 48 kHz, or **~46 MB across 50 simultaneous grains**), runs a k-cycle-1 `reinit` pass for `portk`, executes `tone` + `pareq` + `balance` + `portk` + `interp` + `vdelay3` + full Cartesian→spherical trig, and then invokes the full Ambisonics/VBAP encoder (`12×` per grain).
  - Note: in `Diffuse_Early_Reflections_zak` and `Specular_Early_Reflections_zak`, the wall geometry and high-frequency `tone` filter are applied to the shared mono source before the 6 walls, and `Diff_Reflection`/`Spec_Reflection` run independent delay taps and wall filters on that same mono signal.
- **Native C optimization**:
  - Replace all 6 diffuse taps (and/or all 6 specular taps, or a combined 12-tap shoebox early-reflection opcode) with **one shared circular delay buffer** per grain (cutting delay memory by 6×–12×), analytic cubic/linear fractional-delay interpolation, integrated `portk`-style delay smoothing (no `reinit`), biquad/one-pole wall filters, and **fused Ambisonic encoding** into the grain/global bus.

---

### Tier 2 — Medium Impact (Precision, Cleanup & Output Stage)

#### 4. Cartesian ↔ Spherical Conversion & Per-Grain Distance/Doppler Conditioning
- **Replaces**: `XYZ_Conversion_k_time`, `XYZ_Conversion_i_time`, `Doppler_Shift_Calculation`, and optionally the per-grain distance conditioning chain (`butterlp` + `balance2` + `1/kD` attenuation + delayed reverb send).
- **Why it matters**:
  - Eliminates fragile trig identities (`cosinv(sqrt(1 - kz^2))`, `sininv(ky / cos(kE))`) and the `kx = 0.01` axis discontinuity in favor of exact `atan2(ky, kx)`, `hypot`, and `atan2(kz, hypot(kx, ky))`.
  - When `gidoppler == 2`, spatializer instruments currently invoke `vdelayxw` with `iws = 1024` (a 1024-point windowed-sinc interpolation per sample per grain), which is very expensive for dense grain clouds; a native Doppler/distance-conditioning opcode with tunable interpolation quality (or polyphase/cubic Hermite) can significantly cut per-grain CPU when Doppler is active.

#### 5. Ambisonics Format Conversion, Matrix Decoders & Output Bus Utilities (`instr 32000`)
- **Replaces**: `Ambix_to_FuMa_conversion`, `Stereo_Decode`, `Square_Decode_2nd_order_CO`, `Cube_Decode_2nd_order_CO`, `Cube_Decode_2nd_order_SH`, `Octagon1_Decode_2nd_order_CO`, `Octagon1_Decode_2nd_order_SH`, the 24-equation CO/SH blend inside `Binaural_Decode_2nd_order`, and the 64-channel `dcblock2` / `peak` ladders in `instr 32000`.
- **Why it matters**:
  - Runs once globally (`instr 32000`), so CPU impact is smaller than Tier 1 per-grain opcodes, but replacing ~200 lines of repetitive channel arithmetic and up to 64× `dcblock2`/`peak` opcode dispatches with array-based native opcodes simplifies the output instrument dramatically.
  - **Longer-term binaural opportunity**: `Binaural_Decode_2nd_order` (12× `hrtfstat` + 24× `delay`) and `Binaural_Decode_3rd_order` (8× `hrtfstat` + 16× `delay`) convolve every virtual speaker independently. Decoding directly in the spherical-harmonic domain (convolving each SH channel with pre-encoded HRIRs) would reduce convolutions from `2 × N_speakers` to `2 × (order + 1)^2` or fewer if using symmetry.

---

### Tier 3 — Non-Spatial / Architectural Bottlenecks in the Template

Native DSP opcodes alone will **not** eliminate all overhead in the generated CSD:

- **Unbounded per-grain `chnget`/`chnset` string channel allocation & sub-instrument fan-out**:
  - Every grain increments `gi_instance` (`1, 2, 3, ...`), builds ~40 unique channel name strings via `sprintf` + `strcat` (e.g. `asig_1_42`, `ksweep_1_42`), and spawns up to 9–10 child instrument instances (`schedule`) for sweeps, jitter, mod, LFO, pulse, envelope, sound generators, and effects.
  - In Csound, software bus channels created by `chnget`/`chnset` remain allocated in the global channel hash table for the duration of the render, so long granular pieces with thousands of grains steadily grow memory and lookup overhead, alongside `schedule` init-pass overhead.
  - Optimizing that orchestration belongs to refactoring the instrument template (e.g., passing data via `a[]`/`k[]` or direct UDOs/opcodes instead of per-grain named `chn` buses), outside the `spatial` C opcode library itself.

### Bus Architecture Recommendation: Csound 7 `a[]` Audio Arrays vs ZAK

- **Recommended primary API**: Design all new `spatial` opcodes around **Csound 7 `a[]` audio arrays** (`ARRAYDAT *`) rather than hardcoding Csound's legacy global ZAK patch (`zawm`/`zar`/`zacl`).
  - **Rationale**:
    - `a[]` arrays are first-class, reentrant, bounds-checked, thread/instance-safe, and allow multiple independent buses (e.g., direct bus vs early-reflection bus vs reverb bus) without global ZAK slot collisions (`0..63`, `70`).
    - Mixing into a shared global `gaAmbi[]` array (and reading/zeroing in `instr 32000`) eliminates up to 64 `zawm` + 64 `zar` opcode calls per k-cycle.
- **Migration path for `SpatialGranulator`**:
  - Start with pure `a[]` array opcodes (e.g., `spatial_ambix_enc_mix aBus[], aSig, kAzim, kElev, kOrder` or `aBus[] spatial_global_reverb aSend, ...`).
  - During progressive porting in [fixtures/native.csd](fixtures/native.csd), thin Csound UDO wrappers (or `gaAmbi[]` <-> ZAK bridge code) can keep unmodified ZAK instruments working alongside native opcodes until `instr 32000` is also switched to `gaAmbi[]`.

---

## 4. Audit of Bugs & Quirks in Version 1.2.0 (`baseline.csd`)

The 8 issues originally found in `1.1.9` were audited against
[fixtures/baseline.csd](fixtures/baseline.csd) (compiled from
`SpatialGranulator_template_1.2.0-grouped-test.blue`) and the author's review
comments. Six issues are **fixed**, and two are **partially addressed** (with
minor remaining items noted below for when those units are ported to C):

1. **Wrong Ambisonic X (`Y1_1`) equation (`sin(E)` instead of `cos(E)`) — FIXED**
   - Verified `iY1_1 = icosA * icosE` in `$GLOBALREVERBENCODING` (`L5058`),
     `kY1_1 = kcoskA * kcoskE` in `Ambix_Encoding_High_Order_zak` (`L5482`), and
     `kY1_1 = kcoskA * kcoskE` in `Ambix_Encoding_High_Order_Blending_zak` (`L5869`).

2. **Early reflection encoders passing `kA, kE` (source radians) instead of `kAref, kEref` (reflection degrees) — FIXED**
   - Verified `Diff_Reflection` (`L6409–6415`) and `Spec_Reflection` (`L6592–6598`)
     now pass `kAref` to `VBAP_zak` and `kAref, kEref` to
     `FuMa_Encoding_2nd_3rd_Order_zak` and `Ambix_Encoding_High_Order_zak`.

3. **Stray global overwrite `gidamp = 0` in `Specular_Early_Reflections_zak` — FIXED**
   - Verified `gidamp = 0` was removed from `Specular_Early_Reflections_zak`
     (`L6602–6660`) and does not appear anywhere in `baseline.csd`.

4. **Per-grain debug printing and `reinit` in `Ambix_Encoding_High_Order_Blending_zak` — PARTIALLY ADDRESSED**
   - Author relaxed `printk` interval from `0.1` to `0.5` (`L5835–5836`), kept
     `print iorder` (`L5845`) intentionally while testing order transitions, and
     added `rireturn` before `endop` (`L6299`).
   - **Remaining note**: `printk .5, korder` and `printk .5, kfade, 6` sit *between*
     `cycle:` (`L5829`) and `if iorder != korder then reinit cycle` (`L5839–5841`),
     so they remain inside the `cycle: ... rireturn` reinit region and reset
     their timers whenever `iorder != korder`. The native C encoder will support
     fractional order blending without `reinit` or debug I/O.

5. **`instr 32000` (`DECODING & OUTPUT UNIT`) channel logic and `fout` bugs — FIXED**
   - **DC-block condition**: Updated to `if giorder >= 1 || gimethod == 0 then`
     (`L54012`), so 1st-order channels `a_1..a_3` are no longer skipped at
     orders 2–7.
   - **Peak max typo**: `kpeak_max` (`L54294`) now lists `kpeak48, kpeak49, kpeak50`
     (removing the duplicate `kpeak48`).
   - **4th-order Ambix `fout` channel count**: `multichannelfile_4thorderAMBIX_enc`
     (`L54464`) now writes 25 channels (`a_0..a_24`).

6. **`Binaural_Decode_2nd_order` 44.1 kHz variable-name typos (`aright1`/`aright2`) — FIXED**
   - Verified `L6836–6837` now assign `aleft_1, aright_1` and `aleft_2, aright_2`,
     matching the ITD `delay` inputs at `L6910–6911`.

7. **Truncated `pi` constants (`3.1415`/`6.2831`) and `kx = 0.01` discontinuity — PARTIALLY ADDRESSED**
   - `$M_PI` and `2 * $M_PI` now replace `3.1415`/`6.2831` in
     `XYZ_Conversion_k_time` (`L5241–5242`), `XYZ_Conversion_i_time` (`L5290–5291`),
     `Diffuse_Early_Reflections_zak` (`L6441–6442`), and
     `Specular_Early_Reflections_zak` (`L6623–6624`).
   - **Remaining note**: Truncated `3.1415` / `6.2831` literals still remain in
     `Diff_Reflection` (`L6342–6343, L6355`) and `Spec_Reflection` (`L6521–6522,
     L6537`). As the author noted, `kx = 0.01` clamping and `cosinv`/`sininv`
     were intentionally left as-is in UDO code; native C will use `atan2`/`hypot`.

8. **Unused duplicate `Spatial_Global_Reverb` UDO & SR tables in `Spatial_Global_Reverb_2_0` — MOSTLY ADDRESSED (ONE REMAINING DUPLICATE IN 96 kHz TABLE)**
   - The uncalled 22-output `Spatial_Global_Reverb` (`L7229–7514`) now has
     distinct prime delays and `randi` seeds on channels 13–22.
   - `Spatial_Global_Reverb_2_0` (`L7515–7833`) now includes a `delaytime96000:`
     branch (`L7567, L7624–7647`).
   - **Remaining note**: In `delaytime96000:`, `idel15` (`L7640`) and `idel16`
     (`L7641`) both use `3613.000/sr`, and sample rates other than 44.1/48/96 kHz
     still fall through to the 44.1 kHz sample-count table. Native C will compute
     or scale distinct prime delay lengths for any host `sr`.

---

## 5. Recommended Phased Implementation Roadmap

1. **Phase 1 — Ambisonics Encoder (`spatial_ambix_enc` / `spatial_ambix_enc_mix` + `FuMa` option)**
   - Implement ACN/SN3D 0th–7th order (including smooth fractional `kOrder` blending without `reinit`) and FuMa 0th–3rd order using trig + Legendre recurrences, operating on Csound 7 `a[]` arrays.
   - Add Python parity & CPU benchmark tests comparing native output against the extracted UDO reference, and progressively replace the encoder calls in [fixtures/native.csd](fixtures/native.csd).

2. **Phase 2 — 22-Line Spatial Global FDN Reverb (`spatial_global_reverb`)**
   - Implement the 22-line Householder FDN with rate-generalized prime delay lines, one-pole damping, random pitch modulation, and fused icosahedron Ambisonic projection directly into `a[]`.
   - Benchmark against `Spatial_Global_Reverb_2_0` (`setksmps 1`) + `$GLOBALREVERBENCODING(1..22)` in `baseline.csd` vs `native.csd`, and verify decay/spectrum/channel energy parity.

3. **Phase 3 — 6-Wall Shoebox Early Reflections (`spatial_early_reflections`)**
   - Implement diffuse + specular 6-wall early reflections with a single shared delay buffer, integrated delay smoothing (no `reinit`), wall absorption/LF-boost filtering, and fused Ambisonic encoding into `a[]`.
   - Verify reflection azimuth/elevation response and parity against the corrected 1.2.0 `Diffuse_Early_Reflections_zak` / `Specular_Early_Reflections_zak` UDOs.

4. **Phase 4 — Coordinate/Doppler & Output Decoder Utilities**
   - Add exact Cartesian ↔ spherical (`spatial_xyz2aed`) and distance-conditioning / Doppler helpers, plus `spatial_ambix2fuma` and matrix decode / multi-channel `dcblock` / `peak` utilities for `instr 32000`.
