# Spatial Research

Analysis and CSD fixtures supporting the [spatial](../README.md) Csound 7
native opcode library. Source `.blue` project files are kept out of the
repository; the baseline CSD is compiled from the author's `.blue` template
using `blue-cli`.

## Contents

- [PLAN.md](PLAN.md): Agent handoff guide with repository rules, residual
  `1.2.0` quirks, `a[]` bus migration strategy, and detailed specs for Phases 1–4.
- [ANALYSIS.md](ANALYSIS.md): Signal-flow breakdown of `SpatialGranulator`,
  complete inventory of all 26 emitted UDOs and hot macro expansions, ranked
  native opcode candidates, audit of 1.2.0 bug fixes in `baseline.csd`, bus
  architecture recommendation (`a[]` vs ZAK), and phased implementation roadmap.
- [fixtures/baseline.csd](fixtures/baseline.csd): Unmodified Csound 7 CSD
  generated via `blue-cli` from `SpatialGranulator_template_1.2.0-grouped-test.blue`
  as the parity and CPU benchmark baseline.
- [fixtures/native.csd](fixtures/native.csd): Progressive native-opcode port
  derived from `baseline.csd` that replaces user-code UDOs/macros with native
  opcodes loaded via `--opcode-lib`.
- [fixtures/dense.csd](fixtures/dense.csd): Standalone synthetic grain score
  for comparing direct control, named channels, and scheduled grain helpers.
- [fixtures/dense_baseline.csd](fixtures/dense_baseline.csd): Matched
  standalone legacy Csound score for timing the combined native changes.
