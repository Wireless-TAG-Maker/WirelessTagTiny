#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Verify the ZIP installed by the Arduino build jobs."""

import hashlib
from pathlib import Path
import shutil
import sys
import tempfile
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from package_library import package


class PackageTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.work = Path(tmp.name).resolve()

    def test_installer(self):
        first = package(ROOT, self.work / "first")
        second = package(ROOT, self.work / "second")
        self.assertEqual(first.read_bytes(), second.read_bytes())
        digest = hashlib.sha256(first.read_bytes()).hexdigest()
        self.assertEqual(first.with_suffix(".zip.sha256").read_text(),
                         f"{digest}  {first.name}\n")

        files = {"LICENSE", "CHANGELOG.md", "docs/validation.md", "README.md", "library.properties"}
        for tree in ("src", "examples"):
            for path in (ROOT / tree).rglob("*"):
                rel = path.relative_to(ROOT)
                if any(part.startswith((".", "build-")) or part == "build" for part in rel.parts):
                    continue
                if path.is_file():
                    files.add(rel.as_posix())
        with zipfile.ZipFile(first) as archive:
            self.assertCountEqual(archive.namelist(), ["WirelessTagTiny/" + f for f in files])
            for name in files:
                self.assertEqual(archive.read("WirelessTagTiny/" + name), (ROOT / name).read_bytes())

    def test_inconsistent_version(self):
        for name in ("library.properties", "README.md", "src/WirelessTagTiny.h"):
            target = self.work / name
            target.parent.mkdir(exist_ok=True)
            shutil.copyfile(ROOT / name, target)
        for name in ("README.md", "src/WirelessTagTiny.h"):
            with self.subTest(name=name):
                (self.work / name).write_text("wrong version")
                with self.assertRaises(ValueError):
                    package(self.work)
                shutil.copyfile(ROOT / name, self.work / name)

    def test_exclude_local_artifacts_and_reject_links(self):
        with zipfile.ZipFile(package(ROOT, self.work)) as archive:
            archive.extractall(self.work)
        root = self.work / "WirelessTagTiny"
        for name in ("examples/BoardInfo/build/BoardInfo.ino.bin", "build/serial.log", "frame.png"):
            target = root / name
            target.parent.mkdir(exist_ok=True, parents=True)
            target.write_bytes(b"local only")
        with zipfile.ZipFile(package(root)) as archive:
            self.assertFalse(any(f.endswith((".bin", ".log", ".png")) for f in archive.namelist()))
        (root / "src/link.h").symlink_to(ROOT / "src/WirelessTagTiny.h")
        with self.assertRaises(ValueError):
            package(root)


if __name__ == "__main__":
    unittest.main()
