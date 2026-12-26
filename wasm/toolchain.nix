# SPDX-License-Identifier: Apache-2.0
# Pin the same cross compiler as the Csound 7.0.0 browser reactor.
let
  pin = builtins.fromJSON (builtins.readFile ./toolchain.json);
  pkgs = import (builtins.fetchTarball {
    url = "https://github.com/NixOS/nixpkgs/archive/${pin.nixpkgs}.tar.gz";
    inherit (pin) sha256;
  }) { config = {}; overlays = []; };
  sdk = ./node_modules + "/@csound/wasm-bin";
  wasi = import (sdk + "/src/wasi-realtime-toolchain.nix") { inherit pkgs; };
  memory = builtins.fromJSON (builtins.readFile (sdk + "/src/shared-memory-max.txt"));
  # Link only the archive members the C plugins need. The engine owns the
  # heap. Plain WASI libc is neither PIC nor suitable for shared-memory TLS.
  libc = wasi.libc.overrideAttrs (attrs: {
    NIX_CFLAGS_COMPILE = (attrs.NIX_CFLAGS_COMPILE or []) ++ [ "-fPIC" ];
    makeFlags = (attrs.makeFlags or []) ++ [ "MALLOC_IMPL=none" ];
    # This allocator-free build omits the normal list of undefined symbols.
    preFixup = "";
    dontStrip = true;
  });
in { inherit pkgs pin sdk wasi memory libc; }
