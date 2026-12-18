#!/usr/bin/env python3
"""Exercise the configuration checker on temporary copies of the real inputs."""

import argparse
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--boards-dir", required=True, type=Path)
    parser.add_argument("--variants-dir", required=True, type=Path)
    args = parser.parse_args()
    checker = Path(__file__).resolve().parents[1] / "tools/check_board_config.py"
    with tempfile.TemporaryDirectory(prefix="tiny-config-") as directory:
        root = Path(directory)
        boards, variants = root / "boards", root / "variants"
        properties = root / "boards.txt"
        shutil.copyfile(args.variants_dir.parent / "boards.txt", properties)
        for source, dest, pattern in ((args.boards_dir, boards, "WT9932*-TINY/board.json"),
                                      (args.variants_dir, variants, "wt9932*_tiny/pins_arduino.h")):
            for path in source.glob(pattern):
                (dest / path.parent.name).mkdir(parents=True)
                shutil.copyfile(path, dest / path.parent.name / path.name)

        command = [sys.executable, checker, "--boards-dir", boards, "--variants-dir", variants]
        subprocess.run(command, check=True, stdout=subprocess.DEVNULL)

        def reject(path, substitute, model, field):
            original = path.read_text(encoding="utf-8")
            try:
                path.write_text(substitute, encoding="utf-8")
                result = subprocess.run(command, text=True, capture_output=True)
                expected = f"FAIL WT9932{model}-TINY: {field}"
                if result.returncode != 1 or expected not in result.stderr:
                    raise AssertionError(f"Expected {expected!r}, got {result.stderr!r}")
            finally:
                path.write_text(original, encoding="utf-8")

        for model, device, field, value in (
            ("C3", "RGB", "order", "rgb"),
            ("C5", "BUTTON", "active_level", 1),
            ("S31", "BUTTON", "enable_pull", False),
            ("P4", "SDMMC", "data_gpio", [1, 2, 3]),
            ("P4C61", "SDMMC", "slot", 1),
            ("P4C61", "SDMMC", "on_chip_ldo_channel", -1),
            ("S31", "SDMMC", "io_voltage_mv", 3300),
        ):
            manifest = boards / f"WT9932{model}-TINY/board.json"
            data = json.loads(manifest.read_text(encoding="utf-8"))
            entry = next(d for d in data["devices"] if d["name"] == device)
            entry["config"][field] = value
            reject(manifest, json.dumps(data), model, f"{device}.{field}")

        for model, macro, value in (
            ("C3", "WT_RGB_PIN", "99"),
            ("C5", "WT_HAS_SDMMC", "1"),
            ("P4", "WT_BUTTON_PIN", "99"),
            ("P4", "WT_CAMERA_SDA", "99"),
            ("P4X", "WT_TOUCH_ADDRESS", "0x54"),
            ("P4C61", "WT_HOSTED_D2", "99"),
            ("S31", "WT_DVP_PCLK_PIN", "99"),
            ("S31", "WT_DVP_D7_PIN", "99"),
            ("P4", "BOARD_PERIMAN_IO_LDO_AUTO", "0"),
            ("P4X", "BOARD_SDMMC_POWER_CHANNEL", "1"),
            ("P4C61", "WT_SD_USE_SPI", "0"),
            ("P4C61", "WT_SD_SPI_MISO", "WT_SD_D1"),
            ("P4C61", "WT_SD_LDO_CHANNEL", "4"),
            ("S31", "WT_SD_D3", "99"),
        ):
            header = variants / f"wt9932{model.lower()}_tiny/pins_arduino.h"
            text = header.read_text(encoding="utf-8")
            changed = re.sub(rf"(?m)^#define\s+{macro}\s+.*$", f"#define {macro} {value}", text)
            reject(header, changed, model, macro)

        text = properties.read_text(encoding="utf-8")
        key = "wt9932c3_tiny.build.mcu="
        reject(properties, text.replace(key + "esp32c3", key + "esp32c5"), "C3", "build.mcu")
    print("PASS board configuration drift tests")


if __name__ == "__main__":
    main()
