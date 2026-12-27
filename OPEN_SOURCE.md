# Source provenance and release decisions

**Apache-2.0 covers selected paths only.** See the [root license and its scope](LICENSE.md)
for the reverb, shared DSP, Juno filter and build files. The spatial module and
Juno research collection need separate clearance. The local history through
`96f4b94` lists Steven Yi as commit author and shows no earlier project license,
COPYING, NOTICE or SPDX grant. Commit authorship alone does not establish
ownership of inputs. This inventory grants no additional rights.

## Spatial restrictions

Jan Jacob Hofmann restricts use of SpatialGranulator to noncommercial
artistic, scientific and educational purposes and reserves all rights in
[baseline.csd line 10](spatial/research/fixtures/baseline.csd#L10) and
[native.csd line 36](spatial/research/fixtures/native.csd#L36).
That restriction conflicts with [Open Source Definition §§1, 3 and 6](https://opensource.org/osd).
Blue generated the scores from an existing project. Preserve the credits,
including Hofmann’s request for acknowledgment in performances and publications.

- [dense_baseline.csd](spatial/research/fixtures/dense_baseline.csd#L35)
  embeds Hofmann’s encoder and reflections. Its [reverb](spatial/research/fixtures/dense_baseline.csd#L541)
  credits Sean Costello (1999) and Hofmann (2023). The larger scores also
  include versions of this orchestra.
- [reflections.c](spatial/src/reflections.c) and [reverb.c](spatial/src/reverb.c)
  explicitly trace to these UDOs. The latter retains a specific delay and
  modulation table. Review the other ports, decoder matrices, dense score
  and parity tests against the [UDO inventory](spatial/research/ANALYSIS.md).
  Omitting scores from a binary package leaves the port question open.
- Obtain written permission covering the original and modified material,
  commercial redistribution, C adaptations and relicensing from the relevant
  rightsholders, including Costello and Hofmann. Alternatively, exclude
  affected sources and binaries from releases and independently implement
  from published math with new parameters, synthetic scores and tests.
  Check release archives and accessible history for the original fixtures.
- [prepare_binaural.py](spatial/research/prepare_binaural.py) requires
  external Csound HRTF data. Keep those files and rendered banks local until
  the dataset’s redistribution and transformation terms are verified.

## Other code and test inputs

| Scope | Provenance and remaining checks |
| --- | --- |
| `juno60vcf` | [Native filter](juno60vcf/src/juno60vcf.c) ports the [reference UDO](juno60vcf/tests/reference/juno60_filter.udo). Both document independent modeling from Roland service data, Zavalishin and Bogason/Werner. The [example](juno60vcf/examples/Juno60Native.csd) uses synthetic sweeps and levels. The parity test reads the reference UDO. The research test needs separately reviewed fixtures. The current FIR resampler replaced libsamplerate in `eefbc55`. |
| Juno research (excluded) | [Preset audit](juno60vcf/research/JUNO_PATCH_AUDIT.md) covers factory settings in `research/fixtures/voice.blue` and `research/experiments/juno60_factory_reference.csv`. Review `research/experiments/juno60_drum_pitch/{factory_bank_A_bytes.csv,factory_tape.json}`, named patches, embedded examples and derived capture tables separately. Obtain rights or replace with original settings and synthetic measurements. [External recordings](juno60vcf/research/README.md) stay external. |
| `common/stereo_convolution.c` | Extracted from the native partitioned FFT path in Steven Yi’s commit `920f268`. It accepts kernels at runtime. The reverb generates its own. It contains no speaker routes, ear-delay models, spatial UDOs or HRTF data. |
| `reverb` | `scatterverb` uses published feedback-network research. The [DVN code](reverb/src/dvn.c) independently implements the generator and filtering in C. The classic variant preserves the numeric schedule and seed conventions of Steven Yi’s `dvn-reverb` orchestra (`9d463de` plus local edits), with numeric [regression samples](reverb/tests/check_dvn.py). The [separate GPL MATLAB implementation](https://github.com/Ion3rik/dark-velvet-noise-reverb/tree/42b0d481314ada82cdbaa1428160fd5b40caf0ba), its example responses and the earlier orchestra are outside this distribution. See the [DVN design record](reverb/research/DVN.md). |
| Plate, halls and ambient reverb | `dplate` uses Dattorro’s published topology. `lushhall`, `wanderhall` and `bloomverb` use original designs and coloration. Keep [research citations](reverb/research/README.md), independently written code, original examples and generated impulses. Use installed `reverbsc` for comparisons. Avoid transcribing source, pseudocode, manual text or factory presets and use vendor names only to identify references. |
| Spectral and spring reverb | [Spectral](reverb/research/SPECTRAL.md) and [spring](reverb/research/SPRING.md) use independently written DSP informed by published techniques. The examples synthesize their input in Csound. No third-party effect source, recordings, impulse responses or model weights are included. |

No conflicting terms surfaced in the reviewed non-spatial implementation
files. The scope relies on the owner's authorization for their original
code, including the earlier filter and DVN work. It grants no license to
the separate repositories or vendor names.

The earlier project also archived [LateVelvet](https://github.com/mtmccrea/LateVelvet/tree/caadf0938418ace9838c3fbb5b381c8da69af403)
without an identified license. Keep that source out of the package as well.
The [DAFx-24 binaural paper by Fagerström, Meyer-Kahlen, Schlecht and Välimäki](https://research.aalto.fi/en/publications/binaural-dark-velvet-noise-reverberator/)
is marked CC BY. If reusing covered material, retain attribution, link
the applicable license and identify changes under [CC BY 4.0 §3](https://creativecommons.org/licenses/by/4.0/legalcode.en).
The distinction between algorithms and their written expression is explained
in [US Copyright Office Circular 61](https://www.copyright.gov/circs/circ61.pdf).

## Csound 7 and release packaging

The [native CI workflow](.github/workflows/build-plugins.yml) builds Csound separately
and stages **all three** plugin modules, build information and the [scope](LICENSE.md),
[notice](NOTICE), [Apache](LICENSES/Apache-2.0.txt) and [LGPL](LICENSES/LGPL-2.1.txt)
texts. The spatial module remains in this archive for CI use. Resolve the
spatial rights before redistributing the whole archive. The pinned SDK’s
[csdl.h](https://github.com/csound/csound/blob/891a1d2bbce5a3e4701d89bc4420282fea709bcc/include/csdl.h)
credits John ffitch (2002), LGPL-2.1-or-later. Csound supplies the API table
at runtime. The CMake targets do not directly link libcsound. On macOS,
`otool -L` showed only libSystem for the two non-spatial modules. Check the
actual binaries and headers for each target against [LGPL 2.1 §§4–6](https://github.com/csound/csound/blob/891a1d2bbce5a3e4701d89bc4420282fea709bcc/COPYING).

1. For a separate package of the two Apache-licensed binaries, use the
   [NonSpatial install component](README.md#install). For a source release,
   follow the explicit path list. Check that the archive omits the spatial
   target and Juno research.
   Include the [Apache-2.0 license](https://www.apache.org/licenses/LICENSE-2.0), required credits
   and any applicable notices in source and binary archives.
2. For plugin binaries review SDK header expansion including `LINKAGE`.
   Section 5 provides a limited exception for numerical parameters, data
   layouts and accessors, and small macros and inline functions of ten
   lines or less. Where §6 applies, include the LGPL and prominent Csound
   notice, allow private modification and reverse engineering for debugging
   modifications, and document a compliant replacement or relinking route.
   Verify a compatible modified host works before relying on §6(b).
3. If shipping Csound itself, provide its notices, license and corresponding
   source under the applicable terms, including changes and build scripts.
   Check bundled libraries, optional opcodes and data individually.

The [WASM workflow](.github/workflows/build-wasm.yml) builds and tests all
three modules. Its [download script](wasm/stage.py) packages
`juno60vcf.wasm`, `reverb.wasm` and `spatial.wasm` with the same licensing
scope and notices as native CI. The ZIP's `BUILD-INFO.json` records that
spatial is excluded from the Apache-2.0 grant and its redistribution rights
remain unresolved. Resolve those rights before redistributing the full ZIP.
The side modules use the Csound 7.0.0 SDK and statically link
selected math routines. See the [WASM dependency inventory](wasm/THIRD_PARTY.md)
and the per-module linker reports described there.

## Patent review

No patent clearance is established. A search surfaced [US 2024/0259760 A1](https://patents.google.com/patent/US20240259760A1/en),
which discusses velvet sequences **inside a feedback matrix**. The DVN
convolver here uses feedforward impulses. A publication mentioning a technique
does not establish a claim covering this implementation. Check the family’s
current status and review active claims in target countries,
especially for recent velvet-noise, binaural routing and feedback techniques.
Independent authorship alone cannot settle this question. Apache §3 covers
only specified contributor patent claims. [USPTO patent rights](https://www.uspto.gov/ip-policy/patent-policy/patents)
and [Apache §§3 and 6](https://www.apache.org/licenses/LICENSE-2.0).
