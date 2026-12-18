#!/usr/bin/env python3
"""Check TINY variant metadata against an external WT_BSP v2.0 checkout."""

import argparse
import json
from pathlib import Path
import re
import sys


MODELS = ("C3", "C5", "P4", "P4X", "P4C61", "S31")


def expect(field, actual, expected):
    if type(actual) is not type(expected) or actual != expected:
        raise ValueError(f"{field} expected {expected!r}, got {actual!r}")


def read_pins(path):
    # These variants use literal values and simple aliases. Reject ambiguous
    # definitions rather than silently choosing one branch of a conditional.
    pins = {"LOW": "0"}
    text = re.sub(r"/\*.*?\*/", "", path.read_text(encoding="utf-8"), flags=re.S)
    for line in text.splitlines():
        match = re.match(r"\s*#\s*define\s+(\w+)\b(.*)", line.partition("//")[0])
        if match:
            name, value = match.groups()
            if name in pins:
                raise ValueError(f"duplicate definition of {name}")
            pins[name] = value.strip()
    return pins


def check_board(model, boards, variants, properties):
    board = f"WT9932{model}-TINY"
    variant = board.lower().replace("-", "_")
    manifest = json.loads((boards / board / "board.json").read_text(encoding="utf-8"))
    pins = read_pins(variants / variant / "pins_arduino.h")

    def pin(name, expected):
        if name not in pins:
            raise ValueError(f"{name} missing from pins_arduino.h")
        value = pins[name]
        seen = set()
        while value in pins:
            if value in seen:
                raise ValueError(f"cyclic alias in {name}")
            seen.add(value)
            value = pins[value]
        if re.fullmatch(r"-?(?:0[xX][0-9a-fA-F]+|[0-9]+)", value):
            value = int(value, 0)
        expect(name, value, expected)

    expect("schema_version", manifest["schema_version"], 1)
    expect("build.variant", properties[variant + ".build.variant"], variant)
    expect("build.mcu", properties[variant + ".build.mcu"], manifest["target"])
    sdk = "esp32p4_es" if model == "P4" else manifest["target"]
    expect("build.chip_variant", properties[variant + ".build.chip_variant"], sdk)
    pin("WT_BOARD_NAME", f'"{board}"')

    devices = {d["name"]: d for d in manifest["devices"]}
    expect("unique device names", len(devices), len(manifest["devices"]))

    def config(name, driver=None):
        expect(f"{name}.driver", devices[name]["driver"], driver or name.lower())
        return devices[name]["config"]

    rgb = config("RGB")
    pin("WT_RGB_PIN", rgb["gpio_num"])
    for key, value in (("order", "grb"), ("model", "ws2812"), ("led_count", 1), ("invert_out", False)):
        expect(f"RGB.{key}", rgb[key], value)
    button = config("BUTTON")
    pin("WT_BUTTON_PIN", button["gpio_num"])
    expect("BUTTON.active_level", button["active_level"], 0)
    pin("WT_BUTTON_ACTIVE_LEVEL", button["active_level"])
    # Arduino retains INPUT_PULLUP on all six models for compatibility.
    expect("BUTTON.enable_pull", button["enable_pull"], model == "S31")

    # Compare camera wiring with the camera bus, not the sketch's default Wire bus.
    for bus in ("DSI", "CSI", "DVP"):
        pin(f"WT_HAS_{bus}", int(bus in devices))
    if "CSI" in devices:
        i2c = config("I2C0", "i2c")
        pin("WT_CAMERA_SDA", i2c["sda_gpio"])
        pin("WT_CAMERA_SCL", i2c["scl_gpio"])
        pin("WT_CAMERA_POWER_PIN", config("CSI_POWER")["enable_gpio"])
        pin("WT_TOUCH_ADDRESS", config("TOUCH")["i2c_address"])
    if "DVP" in devices:
        i2c = config("I2C0", "i2c")
        pin("WT_DVP_SDA_PIN", i2c["sda_gpio"])
        pin("WT_DVP_SCL_PIN", i2c["scl_gpio"])
        dvp = config("DVP")
        for signal in ("xclk", "pclk", "vsync"):
            pin(f"WT_DVP_{signal.upper()}_PIN", dvp[f"{signal}_gpio"])
        pin("WT_DVP_HREF_PIN", dvp["de_gpio"])
        expect("DVP.data_gpio width", len(dvp["data_gpio"]), 8)
        for index, gpio in enumerate(dvp["data_gpio"]):
            pin(f"WT_DVP_D{index}_PIN", gpio)
    if model == "P4C61":
        hosted = config("ESP_HOSTED")
        expect("ESP_HOSTED.slot", hosted["slot"], 1)
        expect("ESP_HOSTED.bus_width", hosted["bus_width"], 4)
        expect("ESP_HOSTED.data_gpio width", len(hosted["data_gpio"]), 4)
        for signal in ("clk", "cmd", "reset"):
            pin(f"WT_HOSTED_{signal.upper()}", hosted[f"{signal}_gpio"])
        for index, gpio in enumerate(hosted["data_gpio"]):
            pin(f"WT_HOSTED_D{index}", gpio)

    # WT_HAS_SDMMC describes the socket. S31 supplies wiring metadata even
    # though the library deliberately leaves its controller and LDO untouched.
    has_sd = model not in ("C3", "C5")
    spi = model == "P4C61"
    expect("SDMMC device", "SDMMC" in devices, has_sd)
    pin("WT_HAS_SDMMC", int(has_sd))
    pin("WT_SD_USE_SPI", int(spi))
    if not has_sd:
        return

    sd = config("SDMMC")
    expect("SDMMC.data_gpio width", len(sd["data_gpio"]), 4)
    signals = {"CLK": sd["clk_gpio"], "CMD": sd["cmd_gpio"]}
    signals.update({f"D{i}": gpio for i, gpio in enumerate(sd["data_gpio"])})
    for signal, gpio in signals.items():
        pin(f"WT_SD_{signal}", gpio)
    expect("SDMMC.slot", sd["slot"], 0)
    expect("SDMMC.io_voltage_mv", sd["io_voltage_mv"], 1800 if model == "S31" else 3300)
    expect("SDMMC.on_chip_ldo_channel", sd["on_chip_ldo_channel"], 1 if model == "S31" else 4)
    pin("WT_SD_LDO_MV", sd["io_voltage_mv"])
    # P4C61 uses SDSPI in Arduino. Pin both sides of the known transport
    # difference so changes to either manifest or variant require review.
    pin("WT_SD_SLOT", 1 if spi else sd["slot"])
    pin("WT_SD_LDO_CHANNEL", -1 if spi else sd["on_chip_ldo_channel"])
    if spi:
        pin("WT_SD_SPI_SCK", sd["clk_gpio"])
        pin("WT_SD_SPI_MOSI", sd["cmd_gpio"])
        pin("WT_SD_SPI_MISO", sd["data_gpio"][0])
        pin("WT_SD_SPI_CS", sd["data_gpio"][3])
    if spi or model == "S31":
        for name in ("BOARD_HAS_SDMMC", "BOARD_SDMMC_SLOT", "BOARD_SDMMC_POWER_CHANNEL"):
            expect(name, name in pins, False)
    else:
        expect("BOARD_HAS_SDMMC", "BOARD_HAS_SDMMC" in pins, True)
        pin("BOARD_SDMMC_SLOT", sd["slot"])
        pin("BOARD_SDMMC_POWER_CHANNEL", sd["on_chip_ldo_channel"])
        pin("BOARD_PERIMAN_IO_LDO_AUTO", 1)
        pin("BOARD_PERIMAN_IO_LDO0_CHANNEL", sd["on_chip_ldo_channel"])
        pin("BOARD_PERIMAN_IO_LDO0_VOLTAGE_MV", sd["io_voltage_mv"])
        for signal, gpio in signals.items():
            pin(f"SDMMC_{signal}", gpio)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--boards-dir", required=True, type=Path, help="WT_BSP components/wt_bsp/boards")
    parser.add_argument("--variants-dir", required=True, type=Path, help="Arduino-ESP32 variants next to boards.txt")
    args = parser.parse_args()
    try:
        lines = (args.variants_dir.parent / "boards.txt").read_text(encoding="utf-8").splitlines()
    except OSError as error:
        parser.error(str(error))
    properties = dict(line.split("=", 1) for line in lines if line.startswith("wt9932") and "=" in line)
    failed = False
    for model in MODELS:
        try:
            check_board(model, args.boards_dir, args.variants_dir, properties)
        except (KeyError, OSError, TypeError, ValueError) as error:
            print(f"FAIL WT9932{model}-TINY: {error}", file=sys.stderr)
            failed = True
        else:
            print(f"PASS WT9932{model}-TINY")
    return int(failed)


if __name__ == "__main__":
    sys.exit(main())
