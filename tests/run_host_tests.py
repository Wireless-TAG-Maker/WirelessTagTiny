#!/usr/bin/env python3
"""Exercise real helper code with Arduino fakes; this is not a device test."""

from pathlib import Path
import argparse
import shutil
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiler", default="c++")
    parser.add_argument("--variants-dir", required=True, type=Path,
                        help="External Arduino platform variants directory; pins are not copied into this library")
    args = parser.parse_args()
    compiler = shutil.which(args.compiler)
    if compiler is None:
        parser.error(f"C++ compiler not found: {args.compiler}")

    tests = Path(__file__).resolve().parent
    library = tests.parent
    variants = args.variants_dir.expanduser().resolve()
    targets = {
        "wt9932c3_tiny": "esp32c3",
        "wt9932c5_tiny": "esp32c5",
        "wt9932p4_tiny": "esp32p4",
        "wt9932p4x_tiny": "esp32p4",
        "wt9932p4c61_tiny": "esp32p4",
        "wt9932s31_tiny": "esp32s31",
    }
    for variant in targets:
        if not (variants / variant / "pins_arduino.h").is_file():
            parser.error(f"Missing external variant: {variants / variant / 'pins_arduino.h'}")
    with tempfile.TemporaryDirectory(prefix="wt-tiny-host-") as temporary:
        for variant, target in targets.items():
            executable = Path(temporary) / variant
            subprocess.run(
                [
                    compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                    "-Wno-unused-parameter",
                    "-I" + str(tests / "fakes"),
                    "-I" + str(variants / variant),
                    "-I" + str(library / "src"),
                    "-DCONFIG_IDF_TARGET_" + target.upper() + "=1",
                    *map(str, sorted((library / "src").rglob("*.cpp"))),
                    str(tests / "test_button_events.cpp"),
                    str(tests / "test_display_touch.cpp"),
                    str(tests / "test_helpers.cpp"), "-o", str(executable),
                ],
                check=True,
            )
            subprocess.run([str(executable)], check=True)
            print("PASS", variant, flush=True)

        # The display and snapshot tests supply SDK declarations for these includes.
        (Path(temporary) / "driver").mkdir()
        for header in ("esp_lcd_mipi_dsi.h", "esp_ldo_regulator.h", "esp_lcd_panel_commands.h",
                       "esp_lcd_panel_io.h", "esp_lcd_panel_ops.h", "driver/ppa.h", "Wire.h", "esp_err.h"):
            (Path(temporary) / header).touch()
        for test, variant, label in (
            ("preview", "wt9932p4x_tiny", "P4 display handover"),
            ("snapshot", "wt9932p4x_tiny", "P4 CSI snapshot"),
            ("snapshot", "wt9932s31_tiny", "S31 DVP snapshot"),
            ("p4_flash_c61", "wt9932p4c61_tiny", "P4 to C61 serial bridge"),
        ):
            # Keep each test's card contents and stub headers isolated.
            folder = Path(temporary) / f"{test}-{variant}"
            folder.mkdir()
            if test == "p4_flash_c61":
                for header in ("Arduino.h", "USB.h", "tusb.h"):
                    (folder / header).touch()
            executable = folder / test
            subprocess.run([
                compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                "-DARDUINO_ARCH_ESP32", "-DCONFIG_IDF_TARGET_" + targets[variant].upper(),
                "-I", str(folder), "-I", temporary, "-I", str(tests / "fakes"), "-I", str(variants / variant),
                "-I", str(library / "src"), str(tests / f"test_{test}.cpp"), "-o", str(executable),
            ], check=True)
            subprocess.run([str(executable)], cwd=folder, check=True, timeout=10)
            print("PASS", label, flush=True)


if __name__ == "__main__":
    main()
