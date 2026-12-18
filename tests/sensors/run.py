#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Run the camera sensor logic against a simulated bus with a host C compiler."""

import argparse
import os
from pathlib import Path
import shutil
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiler", default=os.environ.get("CC", "cc"))
    args = parser.parse_args()
    compiler = shutil.which(args.compiler)
    if compiler is None:
        parser.error(f"C compiler not found: {args.compiler}")

    tests = Path(__file__).resolve().parent
    camera = tests.parents[1] / "src" / "drivers" / "Camera"
    with tempfile.TemporaryDirectory(prefix="wt-tiny-sensors-") as temporary:
        # mock.h defines the small subset of the SDK used by Sensor.c.
        for header in ("sdkconfig.h", "driver/i2c_master.h", "esp_err.h", "esp_check.h",
                       "freertos/FreeRTOS.h", "freertos/task.h", "sc2336.h",
                       "esp_cam_sensor.h", "esp_sccb_i2c.h"):
            path = Path(temporary) / header
            path.parent.mkdir(parents=True, exist_ok=True)
            path.touch()

        for chip in ("ESP32S31", "ESP32P4"):
            executable = Path(temporary) / chip
            subprocess.run([
                compiler, "-std=c17", "-Wall", "-Wextra", "-Werror",
                f"-DCONFIG_IDF_TARGET_{chip}=1", "-I", temporary, "-I", str(camera),
                str(tests / "test_sensor.c"), "-o", str(executable),
            ], check=True)
            subprocess.run([str(executable)], check=True)


if __name__ == "__main__":
    main()
