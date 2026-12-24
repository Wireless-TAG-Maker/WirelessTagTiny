#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Exercise Wi-Fi code in unpacked CI sketches and check the P4C61 linker maps."""

import argparse
from pathlib import Path
import re


ROOT = Path(__file__).resolve().parents[1]
EXAMPLES = ("WiFiStatusRGB", "WiFiTCPClient", "WiFiTCPServer")


def prepare(library, example):
    relative = Path("examples") / example / (example + ".ino")
    sketch = library / relative
    source = ROOT / relative
    if sketch.samefile(source) or sketch.read_bytes() != source.read_bytes():
        raise SystemExit(f"{example}: expected a fresh copy from the library ZIP")
    replacements = {
        'constexpr char ssid[] = "";': 'constexpr char ssid[] = "CI-Only-No-Network";',
        'constexpr char password[] = "";': 'constexpr char password[] = "CI-Only-Placeholder";',
    }
    if example == "WiFiTCPClient":
        replacements["serverIP(0, 0, 0, 0)"] = "serverIP(192, 0, 2, 1)"
    text = sketch.read_text()
    for placeholder, value in replacements.items():
        if text.count(placeholder) != 1:
            raise SystemExit(f"{example}: expected exactly one empty {placeholder}")
        text = text.replace(placeholder, value)
    sketch.write_text(text)


def check_map(build, example):
    path = build / example / (example + ".ino.map")
    text = path.read_text()
    if "(transport_drv.c.obj)" in text:
        raise SystemExit(f"{example}: linked the SDK's C6 transport")
    # Discarded sections and the cross-reference table also list unused symbols.
    linked = text.partition("Linker script and memory map")[2].partition("Cross Reference Table")[0]
    if not re.search(r"\.text\.process_priv_communication\s+0x[\da-f]+\s+0x[\da-f]+ "
                     r".*WirelessTagTiny\.a\(HostedC61\.c\.o\)", linked):
        raise SystemExit(f"{example}: missing the C61 transport implementation")
    if not re.search(r"0x[\da-f]+\s+WiFiSTAClass::begin\(char const\*, char const\*,", linked):
        raise SystemExit(f"{example}: missing WiFi.begin(ssid, password)")
    print(f"{example}: linked WiFi.begin and HostedC61")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--prepare", type=Path, metavar="UNPACKED_LIBRARY")
    mode.add_argument("--check-maps", type=Path, metavar="P4C61_BUILD")
    args = parser.parse_args()
    for name in EXAMPLES:
        if args.prepare:
            prepare(args.prepare, name)
        else:
            check_map(args.check_maps, name)
