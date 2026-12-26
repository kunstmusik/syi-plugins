# Csound 7 WebAssembly side modules

[Try Juno and reverb in the playground](https://kunstmusik.github.io/syi-plugins/)
or [build the site locally](../site/README.md). The site serves only these
two plugins. The CI download includes all three.

[Play the browser example](USAGE.md) with the plugins from the
[Build browser plugins workflow](https://github.com/kunstmusik/syi-plugins/actions/workflows/build-wasm.yml).
Successful pushes to `main` and manual runs provide a versioned ZIP under
**Artifacts**. The download includes Juno, all eight reverbs and spatial.
The [Apache-2.0 grant](../LICENSE.md) excludes spatial. Its
[redistribution rights](../OPEN_SOURCE.md#spatial-restrictions) remain unresolved.

## Build from source

Run these commands from the repository root on macOS or Linux with
[Nix](https://nixos.org/download/) (`nix-build`), Node.js 22.13 or later,
npm and Python 3. The examples use the Node version in CI, 22.13.1.
If a new Nix installation is missing from your shell's PATH, reopen the shell
or source `/nix/var/nix/profiles/default/etc/profile.d/nix-daemon.sh` for a
multi-user installation. The first build downloads and builds the WASI
toolchain. Subsequent builds reuse it.

```sh
npm ci --prefix wasm --ignore-scripts
npm --prefix wasm run build
npm --prefix wasm test
npm --prefix wasm run stage
```

- `build-wasm/result/lib/` contains `juno60vcf.wasm`, `reverb.wasm` and
  `spatial.wasm`. The `result` link points into the read-only Nix store.
- `build-wasm/result/build-info/` holds the project version, toolchain
  versions and per-module `.members` files showing objects extracted by the linker.
- `build-wasm/syi-plugins-wasm-<version>-csound-<sdk>.zip` is the download.
  [Staging](stage.py) names each file explicitly, records SHA-256 digests,
  writes fixed timestamps, then unpacks and tests all three modules before
  replacing the ZIP. `BUILD-INFO.json` includes the spatial licensing warning
  and the CI source commit. Local builds leave the commit null. Only the ZIP
  is uploaded.

For a smaller first build, run the filter alone after `npm ci`.

```sh
npm --prefix wasm run build:juno
npm --prefix wasm run test:juno
```

The isolated build omits all reverb and spatial sources. CI checks that both
builds produce identical Juno modules. To check a fresh rebuild
against the complete Nix output, run `nix-build wasm --check --no-out-link`.

## What the tests exercise

[Runtime tests](tests/runtime.test.mjs) load the actual
`@csound/browser/dist/csound.js` engine in Node without audio hardware.
Node 22.13 needs the `--experimental-wasm-exnref` flag for standard Wasm
exception handling. The npm scripts supply it. The low-level constructor
takes bytes, while the browser [AudioWorklet example](USAGE.md) takes URLs.

```js
// Run in wasm/ as a Node ES module with --experimental-wasm-exnref.
import { readFile } from "node:fs/promises";
globalThis.self = globalThis;
globalThis.window = globalThis;
const { libcsound } = await import("@csound/browser/dist/csound.js");
const bytes = await readFile("../build-wasm/result/lib/juno60vcf.wasm");
const api = await libcsound({ withPlugins: [bytes] });
const cs = api.csoundCreate();
try {
  const orc = `instr 1
  aPulse = mpulse:a(.1, 0)
  out(juno60vcf(aPulse, 2000, .45, 1))
endin`;
  if (api.csoundCompileOrc(cs, orc) !== 0) throw new Error("Filter unavailable");
} finally {
  api.csoundDestroy(cs);
}
```

The tests inspect side-module imports, exports and dynamic linking metadata.
They run each module alone, Juno and reverb together, and all three
in one engine. They check registration, double precision, finite stereo
audio, filter response, reverb onset and energy against native Csound 7.0
references, AmbiX gains and sample-by-sample binaural convolution with
synthetic impulses. No external recordings or HRTF files are needed.
To rerun against another directory of three modules, set
`SYI_WASM_DIR=/absolute/path/to/modules` before `npm --prefix wasm test`.

## Toolchain and ABI

- [package-lock.json](package-lock.json) pins `@csound/wasm-bin` and
  `@csound/browser` to 7.0.0. [default.nix](default.nix) extracts only the
  [plugin SDK](https://github.com/csound/csound/blob/67fc4649e57396bebae029249e789911b6483981/platform/wasm-wasi/PLUGIN_COMPILATION.md)
  headers. No host Csound install is required.
- [toolchain.nix](toolchain.nix) uses the SDK's shared-memory compiler
  configuration, its 256 MiB limit and a [pinned nixpkgs revision](toolchain.json).
  A position-independent, allocator-free build of wasi-libc provides math
  routines unavailable as browser imports. The Csound engine owns the heap.
- [SideModules.cmake](SideModules.cmake) reuses the native C source lists.
  The WASI linker creates relocatable modules that import the shared memory
  and function table. Each exports its registration functions and thread-local
  storage (TLS) initialization. [tls.c](tls.c) keeps the TLS alignment valid
  for the shared loader even when a plugin uses no other TLS.
- Update the SDK and browser together. Recheck the maximum memory, ABI tests,
  [third-party notices](THIRD_PARTY.md) and linker reports before distribution.
  The [Csound plugins WASM build](https://github.com/csound/plugins/tree/develop/wasm)
  is another reference for the side-module interface.
