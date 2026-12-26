# Browser plugin dependencies

The [project license](https://github.com/kunstmusik/syi-plugins/blob/main/LICENSE.md)
covers original project code in the Juno and reverb plugins. The Apache-2.0
grant excludes `spatial.wasm`. Its [redistribution rights](https://github.com/kunstmusik/syi-plugins/blob/main/OPEN_SOURCE.md#spatial-restrictions)
remain unresolved. The archive carries the applicable scope in `LICENSE.md`
and credits in `NOTICE`. The following dependencies retain their own terms.

## Csound

The build uses the [@csound/wasm-bin 7.0.0 SDK](https://www.npmjs.com/package/@csound/wasm-bin/v/7.0.0)
and its [Csound API headers](https://github.com/csound/csound/blob/67fc4649e57396bebae029249e789911b6483981/include/csdl.h)
(LGPL-2.1-or-later). See `LICENSES/LGPL-2.1.txt` and `NOTICE`. The plugins use
the API table supplied by the host. The SDK's static Csound library, engine,
[JavaScript wrapper](https://github.com/csound/csound/blob/67fc4649e57396bebae029249e789911b6483981/platform/wasm-wasi/browser/LICENSE)
and npm dependencies are separate from this download.

You can replace the engine with a compatible build. Keep the plugin API,
double samples, memory limit and dynamic loader compatible, or rebuild against
the corresponding SDK. See the [host source and build instructions](https://github.com/csound/csound/tree/67fc4649e57396bebae029249e789911b6483981/platform/wasm-wasi)
and [plugin SDK guide](https://github.com/csound/csound/blob/67fc4649e57396bebae029249e789911b6483981/platform/wasm-wasi/PLUGIN_COMPILATION.md).
Retain the host's licenses and source obligations if distributing it separately.

## WASI runtime

The modules link selected math objects from
[wasi-libc 27](https://github.com/WebAssembly/wasi-libc/blob/wasi-sdk-27/LICENSE)
built as position-independent code with the allocator disabled. The ZIP carries
the following files from the pinned toolchain in `third-party/`.

- `LICENSE`, `LICENSE-APACHE`, `LICENSE-APACHE-LLVM` and `LICENSE-MIT` give
  the upstream licensing choices and component exceptions.
- `musl.txt` contains the [musl copyright and permission notices](https://github.com/WebAssembly/wasi-libc/blob/wasi-sdk-27/libc-top-half/musl/COPYRIGHT).
  `math.txt` preserves additional Sun Microsystems and Arm Limited notices
  from the [math sources](https://github.com/WebAssembly/wasi-libc/tree/wasi-sdk-27/libc-top-half/musl/src/math).
- `cloudlibc.txt` and `musl-fts.txt` accompany the wasi-libc license inventory.
  `compiler-rt.txt` covers [LLVM compiler-rt 21.1.8](https://github.com/llvm/llvm-project/blob/llvmorg-21.1.8/compiler-rt/LICENSE.TXT),
  available to the linker for compiler builtins.

The build retains a linker extraction report for each module under
`build-wasm/result/build-info/`. Review those reports and update notices when
changing the SDK, compiler or dependencies.

## Playground

The separate [playground](https://kunstmusik.github.io/syi-plugins/) loads
the browser host from jsDelivr on the first play gesture. It serves the
Space Grotesk Latin variable font from `@fontsource-variable/space-grotesk`
with the [font copyright and OFL 1.1 license](https://kunstmusik.github.io/syi-plugins/licenses/Space-Grotesk.txt).
The font and host are separate from the plugin archive.
