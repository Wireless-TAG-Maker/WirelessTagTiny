#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Offline regression tests for the serial log checks."""

from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))
from check_device_log import check_log


def sd(board="p4x", limits=(20000, 40000, 20000)):
    return "".join(f"WT9932{board.upper()}-TINY SDMMC max {n} kHz root PASS\n" for n in limits)


DISPLAY = ("DSI configured. Check red, green, blue, yellow, cyan and magenta bars.\n"
           "ST7123 responded. Touch the screen to draw white dots.\n"
           "Touch read interrupted, retrying.\nTouch x=479 y=639\n")
CAMERA = "Run 1 CRC32 0000ABCD\nRun 2 CRC32 12345678\nPASS CameraLifecycle\n"
PREVIEW = "Preview frames=1\nTouch x=639 y=479\nPreview frames=11\n"


class DeviceLogTests(unittest.TestCase):
    def reject(self, case, log, board="p4x"):
        with self.subTest(case=case, board=board, log=log):
            with self.assertRaises(ValueError):
                check_log(board, case, log)

    def test_matrix(self):
        for board in ("p4", "p4x", "p4c61", "s31", "c3", "c5"):
            for case, log in (("sd", sd(board)), ("display", DISPLAY),
                              ("camera", CAMERA), ("preview", PREVIEW)):
                if board in ("c3", "c5") or (board == "s31" and case in ("display", "preview")):
                    self.reject(case, log, board)
                else:
                    check_log(board, case, log)
                self.reject(case, "", board)

    def test_failure_overrides_success(self):
        for error in ("Guru Meditation Error: Core 0 panic'ed", "panic", "abort() was called",
                      "FAIL line 12", "assert failed: task", "SKIP CameraLifecycle"):
            self.reject("sd", error + "\n" + sd())
            self.reject("camera", CAMERA + error)

    def test_sd(self):
        self.reject("sd", sd("p4"))
        self.reject("sd", sd(limits=(20000, 40000)))
        self.reject("sd", sd(limits=(20000, 20000, 40000)))
        self.reject("sd", sd().replace("PASS", "FAIL", 1))

    def test_display(self):
        check_log("p4x", "display", "ESP-ROM:esp32p4\n" + DISPLAY + "Touch x=0 y=0")
        for missing in ("DSI configured", "ST7123 responded", "Touch x="):
            self.reject("display", DISPLAY.replace(missing, ""))
        for bad in ("480 y=0", "0 y=640", "-1 y=0", "1 y="):
            self.reject("display", DISPLAY.replace("479 y=639", bad))
        for error in ("Touch read failed.", "Draw failed.", "ST7123 probe failed."):
            self.reject("display", DISPLAY + error)

    def test_camera(self):
        self.reject("camera", "PASS CameraLifecycle")
        self.reject("camera", CAMERA.replace("Run 1", "Run 2"))
        self.reject("camera", CAMERA.replace("0000ABCD", "ABCD"))
        self.reject("camera", CAMERA.replace("12345678", "1234567Z"))
        self.reject("camera", CAMERA.replace("PASS CameraLifecycle", ""))

    def test_preview(self):
        check_log("p4x", "preview", "Preview frames=1\nPreview frames=11\n")
        for bad in ("640 y=0", "0 y=480", "-1 y=0", "1 y="):
            self.reject("preview", PREVIEW.replace("639 y=479", bad))
        self.reject("preview", "Preview frames=5")
        for count in ("0", "1", "invalid"):
            self.reject("preview", PREVIEW.replace("=11", "=" + count))
        self.reject("preview", PREVIEW + "Preview frames=2")
        self.reject("preview", PREVIEW + "Frame release or preview failed")
        self.reject("preview", "ST7123 unavailable, continuing without touch\n" + PREVIEW)

    def test_cli(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "serial log.txt"
            command = [sys.executable, str(TOOLS / "check_device_log.py"),
                       "--board", "p4x", "--case", "sd", str(path)]
            self.assertNotEqual(subprocess.run(command, capture_output=True).returncode, 0)
            decorated = "".join(f"12:01:02.345 -> \x1b[32m{s}\x1b[0m\r\n" for s in sd().splitlines())
            path.write_bytes(b"\xff\n" + decorated.encode())
            self.assertEqual(subprocess.run(command, capture_output=True).returncode, 0)
            path.write_text(sd() + "FAIL\n", encoding="utf-8")
            self.assertNotEqual(subprocess.run(command, capture_output=True).returncode, 0)


if __name__ == "__main__":
    unittest.main()
