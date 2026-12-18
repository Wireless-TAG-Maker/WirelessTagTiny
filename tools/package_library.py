#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Package the installable library with a reproducible layout and SHA-256."""

import argparse
import hashlib
from pathlib import Path
import re
import tempfile
import zipfile


def package(root, output=None):
    properties = dict(line.split("=", 1) for line in (root / "library.properties").read_text().splitlines()
                      if "=" in line and not line.startswith("#"))
    version = properties["version"]
    if properties["name"] != "WirelessTagTiny" or not re.fullmatch(r"\d+\.\d+\.\d+(?:-rc\.\d+)?", version):
        raise ValueError("unexpected library name or version")
    if f"@version {version}\n" not in (root / "src/WirelessTagTiny.h").read_text():
        raise ValueError("library.properties and WirelessTagTiny.h must agree")
    if f"WirelessTagTiny {version} " not in (root / "README.md").read_text():
        raise ValueError("README version mismatch")
    paths = [root / f for f in ("LICENSE", "README.md", "library.properties", "CHANGELOG.md", "docs/validation.md")]
    paths.extend(p for p in (root / "src").rglob("*") if p.suffix in {".c", ".cpp", ".h", ".hpp", ".inc"})
    for example in (root / "examples").iterdir():
        if example.is_dir() and not example.name.startswith("."):
            paths.append(example / (example.name + ".ino"))
    folder = output if output else root / "build" / version
    folder.mkdir(parents=True, exist_ok=True)
    name = f"WirelessTagTiny-{version}.zip"
    with tempfile.TemporaryDirectory(dir=folder) as tmp:
        path = Path(tmp) / name
        with zipfile.ZipFile(path, "w") as archive:
            for src in sorted(paths):
                relative = src.relative_to(root)
                if src.resolve() != src or any(s.startswith(".") for s in relative.parts):
                    raise ValueError(f"unexpected file in package: {relative}")
                info = zipfile.ZipInfo("WirelessTagTiny/" + relative.as_posix())
                info.create_system = 3
                info.external_attr = 0o100644 << 16
                archive.writestr(info, src.read_bytes(), compress_type=zipfile.ZIP_DEFLATED)
        with zipfile.ZipFile(path) as archive:
            if archive.testzip() is not None:
                raise ValueError("ZIP checksum failure")
        checksum = hashlib.sha256(path.read_bytes()).hexdigest()
        path.replace(folder / name)
    (folder / (name + ".sha256")).write_text(f"{checksum}  {name}\n")
    return folder / name


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    print(package(Path(__file__).resolve().parents[1], args.output))
