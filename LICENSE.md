# syi-plugins licensing scope

Copyright Steven Yi

Steven Yi licenses the original non-spatial opcode libraries and their
supporting files listed below under the [Apache License, Version 2.0](LICENSES/Apache-2.0.txt)
(SPDX identifier `Apache-2.0`). You may use these files in compliance with
that license. The software is provided on an "AS IS" basis, without
warranties or conditions of any kind, either express or implied.

The grant covers the following paths and the resulting `juno60vcf` and
`reverb` plugin binaries, subject to the separate terms of dependencies.

- `reverb/` and `common/`
- `juno60vcf/src/`, `juno60vcf/examples/`, `juno60vcf/tests/`,
  `juno60vcf/CMakeLists.txt` and `juno60vcf/README.md`
- Original Juno and reverb playground code and documentation in `site/`
- Original build files, tests and documentation in `wasm/` and
  `.github/workflows/build-wasm.yml`
- The top-level `CMakeLists.txt`, `README.md` and `OPEN_SOURCE.md`

**Excluded** are `spatial/`, the spatial binary, `juno60vcf/research/`,
third-party dependencies, papers, recordings, presets, datasets and any other
paths outside this list. The shared convolution code retains its Apache
license when built into a different module. This grant supplies no rights
to other parts of that module.

See [NOTICE](NOTICE) for Csound attribution and the separate
[LGPL 2.1 text](LICENSES/LGPL-2.1.txt) for the Csound SDK. The browser
download also includes `THIRD_PARTY.md` and the linked runtime notices.
