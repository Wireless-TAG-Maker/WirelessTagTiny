#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Check one saved serial session. A pass cannot verify image quality or wiring."""

import argparse
from pathlib import Path
import re
import sys


BOARDS = ("c3", "c5", "p4", "p4x", "p4c61", "s31")
P4 = ("p4", "p4x", "p4c61")
SUPPORTED = {"sd": P4 + ("s31",), "camera": P4 + ("s31",), "display": P4, "preview": P4}
FATAL = re.compile(
    r"panic|guru meditation|(?<![a-z0-9])fail(?![a-z0-9])|abort\(\)|rebooting\.\.\."
    r"|brownout detector|watchdog got triggered|SKIP CameraLifecycle|requires WT9932", re.I)
ERROR = re.compile(r"\b(?:failed|failure|unavailable)\b", re.I)


def check_point(line, width, height):
    point = re.fullmatch(r"Touch x=([0-9]+) y=([0-9]+)", line)
    if not point or int(point[1]) >= width or int(point[2]) >= height:
        raise ValueError(f"invalid {width}x{height} touch point: {line}")


def check_display(lines):
    configured = responded = touched = False
    for line in lines:
        if re.match(r"DSI configured(?:\.|$)", line):
            configured, responded, touched = True, False, False
        elif re.match(r"ST7123 responded(?:\.|$)", line):
            responded = configured
        elif line.startswith("Touch x="):
            check_point(line, 480, 640)
            touched = responded
    if not touched:
        raise ValueError("expected DSI configured, ST7123 responded and a valid touch in order")


def check_log(board, case, text):
    if board not in SUPPORTED[case]:
        raise ValueError(f"{board} does not support {case}")
    model = f"WT9932{board.upper()}-TINY"
    lines = []
    for number, raw in enumerate(text.splitlines(), 1):
        # Strip ANSI colours and the Arduino Serial Monitor timestamp.
        line = re.sub(r"\x1b\[[0-9;]*m", "", raw).strip()
        line = re.sub(r"^\d\d:\d\d:\d\d(?:\.\d+)?\s*->\s*", "", line)
        if FATAL.search(line) or ERROR.search(line):
            raise ValueError(f"line {number}: {line}")
        for label in re.findall(r"WT9932[A-Z0-9]+-TINY", line):
            if label != model:
                raise ValueError(f"line {number}: expected {model}, saw {label}")
        lines.append(line)

    if case == "sd":
        expected = [f"{model} SDMMC max {limit} kHz root PASS" for limit in (20000, 40000, 20000)]
        if [line for line in lines if "SDMMC max" in line] != expected:
            raise ValueError(f"expected {model} root PASS at 20000, 40000, 20000 kHz in order")
    elif case == "display":
        check_display(lines)
    elif case == "camera":
        runs = [line for line in lines if line.startswith(("Run ", "PASS CameraLifecycle"))]
        if (len(runs) != 3 or runs[-1] != "PASS CameraLifecycle" or
                any(not re.fullmatch(rf"Run {n} CRC32 [0-9A-Fa-f]{{8}}", runs[n - 1]) for n in (1, 2))):
            raise ValueError("expected Run 1 and Run 2 CRC32 values followed by PASS CameraLifecycle")
    elif case == "preview":
        previous = reports = 0
        for line in lines:
            if line.startswith("Touch x="):
                check_point(line, 640, 480)
            elif line.startswith("Preview frames="):
                match = re.fullmatch(r"Preview frames=([0-9]+)", line)
                if not match or int(match[1]) <= previous:
                    raise ValueError(f"expected an increasing positive frame count, saw {line}")
                previous = int(match[1])
                reports += 1
        if reports < 2:
            raise ValueError("expected at least two increasing Preview frames reports")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--board", choices=BOARDS, type=str.lower, required=True)
    parser.add_argument("--case", choices=SUPPORTED, required=True)
    parser.add_argument("log", type=Path, help="serial output from one run of the selected sketch")
    args = parser.parse_args()
    try:
        check_log(args.board, args.case, args.log.read_text(encoding="utf-8", errors="replace"))
    except (OSError, ValueError) as error:
        print(f"FAIL {args.board} {args.case}: {error}", file=sys.stderr)
        return 1
    print(f"PASS {args.board} {args.case} serial checks")
    return 0


if __name__ == "__main__":
    sys.exit(main())
