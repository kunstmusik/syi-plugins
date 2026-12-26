# SPDX-License-Identifier: Apache-2.0
{ junoOnly ? false }:
let
  inherit (import ./toolchain.nix) pkgs pin sdk wasi memory libc;
  fs = pkgs.lib.fileset;
  packageVersion = path: (builtins.fromJSON (builtins.readFile (path + "/package.json"))).version;
  sdkVersion = packageVersion sdk;
  browserVersion = packageVersion (./node_modules + "/@csound/browser");
  compilerRt = pkgs.pkgsCross.wasi32.llvmPackages.compiler-rt;
  toolchain = builtins.toJSON {
    inherit (pin) nixpkgs;
    inherit sdkVersion browserVersion;
    maxMemoryBytes = memory;
    sampleBytes = 8;
    clang = wasi.compiler.version;
    wasiLibc = libc.version;
    compilerRt = compilerRt.version;
  };
  archive = sdk + "/lib/csound-plugin-sdk.tar.gz";
  headers = pkgs.runCommand "csound-plugin-headers" {} ''
    mkdir -p "$out"
    tar xzf ${archive} --strip-components=1 -C "$out" csound-plugin-sdk/include
  '';
in
assert sdkVersion == browserVersion;
wasi.stdenv.mkDerivation {
  name = "syi-plugins-wasm";
  src = fs.toSource {
    root = ../.;
    fileset = fs.unions ([
      ../CMakeLists.txt ./SideModules.cmake ./tls.c
      ../juno60vcf/CMakeLists.txt ../juno60vcf/src
    ] ++ pkgs.lib.optionals (!junoOnly) [
      ../common ../reverb/CMakeLists.txt ../reverb/src
      ../spatial/CMakeLists.txt ../spatial/src
    ]);
  };
  nativeBuildInputs = [ pkgs.cmake pkgs.ninja ];
  dontStrip = true;
  cmakeFlags = [
    "-DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY"
    "-DCMAKE_BUILD_TYPE=Release"
    "-DSYI_WASM=ON"
    "-DSYI_JUNO_ONLY=${if junoOnly then "ON" else "OFF"}"
    "-DCSOUND_INCLUDE_DIR=${headers}/include/csound"
    "-DWASI_PIC_LIBC=${libc}/lib/libc.a"
    "-DWASM_MAX_MEMORY=${toString memory}"
  ];
  postInstall = ''
    echo '${toolchain}' > "$out/build-info/toolchain.json"
    # Preserve upstream notices from the precise runtime sources in the build.
    notices="$out/third-party"
    mkdir -p "$notices"
    cp ${libc.src}/LICENSE* "$notices/"
    cp ${libc.src}/libc-top-half/musl/COPYRIGHT "$notices/musl.txt"
    cp ${libc.src}/libc-bottom-half/cloudlibc/LICENSE "$notices/cloudlibc.txt"
    cp ${libc.src}/fts/musl-fts/COPYING "$notices/musl-fts.txt"
    cp ${compilerRt.src}/compiler-rt/LICENSE.TXT "$notices/compiler-rt.txt"
    # The linked math files have additional SunPro, SunSoft, Sun and Arm notices.
    for f in tan __rem_pio2 __tan exp; do
      sed -n '1,/^ [*][/]$/p' ${libc.src}/libc-top-half/musl/src/math/"$f.c"
      echo
    done > "$notices/math.txt"
  '';
}
