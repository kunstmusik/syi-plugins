# SPDX-License-Identifier: Apache-2.0
"""Stage only the browser demo, its two modules and their notices."""

from pathlib import Path

from stage import BUILD, RESULT, ROOT, license_files

ASSETS = ("index.html", "style.css", "app.mjs", "audio.mjs", "patches.mjs", "display.mjs",
          "match.mjs", "match-worker.mjs", "trims.mjs", "icon.svg")


def stage_site():
    output = BUILD / "site"
    files = {Path(name): ROOT / "site" / name for name in ASSETS}
    font = ROOT / "wasm/node_modules/@fontsource-variable/space-grotesk"
    files[Path("space-grotesk.woff2")] = font / "files/space-grotesk-latin-wght-normal.woff2"
    files[Path("licenses/Space-Grotesk.txt")] = font / "LICENSE"
    for name in ("juno60vcf.wasm", "reverb.wasm"):
        files[Path("plugins") / name] = RESULT / "lib" / name
    for name, source in license_files().items():
        files[Path("licenses") / name] = source
    # Keep the extensionless copy for relative links inside LICENSE.md.
    files[Path("licenses/NOTICE.txt")] = files[Path("licenses/NOTICE")]
    contents = {path: source.read_bytes() for path, source in files.items()}

    # Refuse stale content instead of publishing or removing unrelated files.
    directories = {parent for path in files for parent in path.parents}
    if output.is_symlink():
        raise ValueError(f"Expected a real directory at {output}")
    for path in output.rglob("*"):
        relative = path.relative_to(output)
        valid_directory = relative in directories and path.is_dir()
        valid_file = relative in files and path.is_file() and path.stat().st_nlink == 1
        if path.is_symlink() or not (valid_directory or valid_file):
            raise ValueError(f"Unexpected site entry: {path}. Move it aside and rerun.")

    for path, data in contents.items():
        target = output / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
    print(output)


if __name__ == "__main__":
    stage_site()
