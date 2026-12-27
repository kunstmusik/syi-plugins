# syi-plugins

Csound 7 opcode libraries for native hosts and [WebAssembly](wasm/README.md).
Each library has its own README, CMake target, source, examples and tests.

**[Play the Juno-60 filter and ten reverbs in your browser](https://kunstmusik.github.io/syi-plugins/)**.
Start a loop and switch between **A** and **B** to compare any reverb
with Csound’s built-in `reverbsc` at [matched wet levels](site/README.md#wet-levels).
Select **Csound code** to copy the active settings into an orchestra.

| Library | Description | Csound |
| --- | --- | --- |
| [juno60vcf](juno60vcf/README.md) | Juno-60 four-pole lowpass filter with nonlinear resonance feedback | 7 |
| [reverb](reverb/README.md) | Ten wet-only reverbs including spectral freeze, dispersive springs, three dark velvet noise variants, a plate, two halls, bloom and scattering feedback | 7 |
| [spatial](spatial/README.md) | Ambisonic encoding, shoebox reflections, 22-tap reverb, Doppler, and multichannel output processing | 7 |

## License

The [Apache-2.0 grant](LICENSE.md) covers `reverb`, the shared DSP,
`juno60vcf` and the listed supporting files. **Spatial and the Juno
research collection are excluded.** See the [source audit](OPEN_SOURCE.md)
for the spatial restrictions, SDK notices and unresolved rights questions.
Native CI builds, tests and stages **all three** modules together. Its archive
includes the licensing scope and notices in `plugins/licenses/syi-plugins/`.

## Browser plugins

The [playground](site/README.md) loads Juno and reverb. It uses the same
compiled side modules as the CI download.

The **Build browser plugins** workflow tests all three libraries with
`@csound/browser` 7.0.0. Its downloadable ZIP contains `juno60vcf.wasm`,
`reverb.wasm`, `spatial.wasm`, version information, checksums and notices.
As in the native archive, **spatial is excluded from the Apache-2.0 grant
and its redistribution rights remain unresolved.**

See the [browser example](wasm/USAGE.md) to play a filtered noise burst
through a plate, or [build and test the side modules](wasm/README.md)
locally with Nix and Node.

## Build

Native builds require CMake 3.18 or newer, a C compiler and Csound 7 SDK
headers matching the host's version and sample precision. Tests also require
Python 3 and the Csound 7 executable. They use only Python's standard library.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Pass `-DCSOUND_INCLUDE_DIR=/path/to/csound/headers` for an SDK outside standard
locations. macOS framework headers are discovered automatically. Pass
`-DBUILD_TESTING=OFF` to build without Python or the Csound executable.

Modules are written to `build/<library>/`: `.dylib` on macOS, `.so` on Linux,
or `.dll` on Windows. Multi-configuration generators add the configuration
directory; use `--config Release` when building and `-C Release` with CTest.
Load a module with Csound's `--opcode-lib` option, or install it below.

## Install

With Unix Makefiles (CMake's usual default on macOS and Linux):

```sh
make -C build install
```

This builds and installs all opcode libraries into your Csound user plugin
directory, without `sudo`. The generator-independent equivalent is
`cmake --build build --target install`; for a multi-configuration generator,
add `--config Release`. To install an already built tree, use
`cmake --install build` (with `--config Release` if needed).

For just the two Apache-licensed modules and their notices, use
`cmake --install build --component NonSpatial`. To stage them in a separate
directory, configure a build with a relative plugin directory first.

```sh
cmake -S . -B build-stage -DPLUGIN_INSTALL_DIR=plugins
cmake --build build-stage --target juno60vcf reverb --parallel
cmake --install build-stage --component NonSpatial --prefix "$PWD/build-stage/stage"
```

Defaults follow Csound's loader, using the API version and sample precision
from the selected SDK headers. For Csound 7.0:

| Platform | Double samples | Float samples |
| --- | --- | --- |
| macOS | `~/Library/csound/7.0/plugins64` | `~/Library/csound/7.0/plugins` |
| Linux | `~/.local/lib/csound/7.0/plugins64` | `~/.local/lib/csound/7.0/plugins` |
| Windows | `%LOCALAPPDATA%/csound/7.0/plugins64` | `%LOCALAPPDATA%/csound/7.0/plugin` |

The Windows float directory is singular `plugin` in the current Csound source.
These paths were checked against `csound/CMakeLists.txt` and
`csound/Top/csmodule.c`. The `plugins/7.x` build uses the same macOS/Windows
double defaults and `install(TARGETS ...)`; its Linux default is a system
directory instead of the user directory used here.

Override the destination at configure time if your Csound build uses a custom
path:

```sh
cmake -S . -B build -DPLUGIN_INSTALL_DIR=/absolute/path/to/plugins
make -C build install
```

The absolute destination is cached when configured; `CMAKE_INSTALL_PREFIX`
does not relocate it. Csound normally discovers installed user plugins
automatically. Setting `CS_USER_PLUGINDIR` replaces that user search path and
can contain multiple directories (`:` on Unix, `;` on Windows), so the build
does not use it as an install destination. Set `PLUGIN_INSTALL_DIR` to one of
those directories if you use that override. Restart Blue or other running
Csound hosts after updating a plugin.

## Layout

```text
CMakeLists.txt
README.md
LICENSE.md
LICENSES/
NOTICE
OPEN_SOURCE.md
common/
site/
wasm/
reverb/
spatial/
juno60vcf/
  CMakeLists.txt
  README.md
  src/
  examples/
  tests/
```

To add a library, create a sibling directory with its own `README.md`,
`CMakeLists.txt`, and `src/`, plus examples and tests as needed. Register it
with `add_subdirectory(<library>)` in the top-level CMake file. Use
`syi_add_plugin(<library> <component> <sources>...)` in the library's
CMake file to define the target and its install rule. Choose the component
according to the library's licensing scope. Keep tests under
`if(BUILD_TESTING)`. For browser support also register the library in
`wasm/SideModules.cmake` and include its sources in `wasm/default.nix`.
