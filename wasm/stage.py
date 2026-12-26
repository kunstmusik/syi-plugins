# SPDX-License-Identifier: Apache-2.0
"""Make a reproducible, allowlisted ZIP and retest the modules it contains."""

import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile
import zipfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
BUILD = ROOT / "build-wasm"
RESULT = BUILD / "result"
MODULES = ("juno60vcf.wasm", "reverb.wasm", "spatial.wasm")
NOTICES = (
    "LICENSE", "LICENSE-APACHE", "LICENSE-APACHE-LLVM", "LICENSE-MIT",
    "musl.txt", "math.txt", "cloudlibc.txt", "musl-fts.txt", "compiler-rt.txt",
)


def license_files():
    files = {"THIRD_PARTY.md": HERE / "THIRD_PARTY.md"}
    for name in ("LICENSE.md", "NOTICE", "LICENSES/Apache-2.0.txt", "LICENSES/LGPL-2.1.txt"):
        files[name] = ROOT / name
    for name in NOTICES:
        files["third-party/" + name] = RESULT / "third-party" / name
    return files


def stage():
    info = RESULT / "build-info"
    metadata = json.loads((info / "toolchain.json").read_text())
    version = (info / "version.txt").read_text().strip()
    files = {name: (RESULT / "lib" / name).read_bytes() for name in MODULES}
    metadata.update(
        projectVersion=version,
        sourceCommit=os.environ.get("GITHUB_SHA"),
        licenseNotice=(
            "Apache-2.0 covers reverb and juno60vcf. "
            "The included spatial plugin has unresolved redistribution rights. "
            "The Apache-2.0 grant excludes spatial. See LICENSE.md and NOTICE."
        ),
        sha256={name: hashlib.sha256(data).hexdigest() for name, data in files.items()},
    )
    files["BUILD-INFO.json"] = (json.dumps(metadata, indent=2, sort_keys=True) + "\n").encode()
    files["README.md"] = (HERE / "USAGE.md").read_bytes()
    for name, source in license_files().items():
        files[name] = source.read_bytes()

    filename = f"syi-plugins-wasm-{version}-csound-{metadata['sdkVersion']}.zip"
    with tempfile.TemporaryDirectory(dir=BUILD) as tmp:
        archive = Path(tmp) / filename
        with zipfile.ZipFile(archive, "w") as package:
            for name, data in sorted(files.items()):
                # ZipInfo gives a fixed timestamp independent of checkout time.
                entry = zipfile.ZipInfo(name)
                entry.external_attr = 0o100644 << 16
                package.writestr(entry, data, compress_type=zipfile.ZIP_DEFLATED)

        # Run the entire suite against the three files extracted from the ZIP.
        with zipfile.ZipFile(archive) as package:
            if sorted(n for n in package.namelist() if n.endswith(".wasm")) != sorted(MODULES):
                raise ValueError("Unexpected WASM contents")
            package.extractall(tmp)
        subprocess.run(
            ["node", "--experimental-wasm-exnref", "--test", "tests/runtime.test.mjs"],
            cwd=HERE, check=True, env={**os.environ, "SYI_WASM_DIR": tmp},
        )
        archive.replace(BUILD / filename)
    print(BUILD / filename)


if __name__ == "__main__":
    stage()
