# WirelessTagTiny

Arduino helpers for the Wireless-Tag TINY board family: onboard RGB LED,
active-low user button, board identity, and SD mounting on supported boards.

This is a standalone library. It does not contain an ESP32 core, board definitions,
wireless firmware, display, camera, touch, or USB UVC drivers.

## Requirements and installation

Espressif's official [Arduino-ESP32 4.0.0](https://github.com/espressif/arduino-esp32/releases/tag/4.0.0)
includes all six [Wireless-Tag TINY board definitions](https://docs.espressif.com/projects/arduino-esp32/en/latest/boards/wireless-tag-tiny.html).
Install the board package and the library separately.

### Arduino IDE 2

1. In **Preferences**, add
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json` to
   **Additional boards manager URLs** as described in
   [Espressif's installation guide](https://docs.espressif.com/projects/arduino-esp32/en/latest/installing.html).
2. In **Boards Manager**, install **esp32 by Espressif Systems** version **4.0.0**.
3. In **Library Manager**, search for and install **WirelessTagTiny**.
4. Select the **Wireless-Tag** board matching your module, open
   **File > Examples > WirelessTagTiny > BoardInfo** and click **Verify**.

### Arduino CLI

```sh
index_url=https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core update-index --additional-urls "$index_url"
arduino-cli core install esp32:esp32@4.0.0 --additional-urls "$index_url"
arduino-cli lib update-index
arduino-cli lib install WirelessTagTiny
arduino-cli board listall Wireless-Tag
```

Use the board identifier printed by `board listall`, such as
`esp32:esp32:wt9932p4_tiny` for the WT9932P4-TINY. A generic ESP32 board
lacks the `WT_*` definitions required to compile the library.
The core supplies `FS`, `SPI`, `SD` and `SD_MMC`.

### Supported boards

| Board | RGB GPIO | Button GPIO | SD helper |
| --- | --- | --- | --- |
| WT9932C3-TINY | 6 | 9 | Not fitted; returns `false` |
| WT9932C5-TINY | 6 | 28 | Not fitted; returns `false` |
| WT9932P4-TINY | 51 | 35 | 4-bit SDMMC, slot 0, LDO4 |
| WT9932P4X-TINY | 51 | 35 | 4-bit SDMMC, slot 0, LDO4 |
| WT9932P4C61-TINY | 51 | 35 | SDSPI, externally powered |
| WT9932S31-TINY | 19 | 61 | Unsupported; returns `false` without accessing SD or LDO |

## Usage

```cpp
#include <WirelessTagTiny.h>

void setup()
{
    Tiny.begin();
}

void loop()
{
    Tiny.setRGB(Tiny.buttonPressed() ? 16 : 0, 0, 0);
    delay(20);
}
```

`Tiny.begin()` is repeatable and only configures the button as `INPUT_PULLUP`.
It does not mount SD, initialize the RGB peripheral, or start Wi-Fi, display or
camera drivers. Call `begin()` before the other helpers. `buttonPressed()` returns
the raw button state without debouncing. `boardName()` returns the selected
variant's name.

`setRGB(red, green, blue)` uses raw 0-255 channel values in GRB wire order;
`clearRGB()` turns the LED off. The core RGB API has no return value, so driver
failures are reported through the core logs.

## Optional button events

Keep a `WirelessTagButton` instance across loop iterations. Feed it the raw
pressed state and the current time in milliseconds every 5–10 ms.

```cpp
#include <WirelessTagTiny.h>
#include <WirelessTagButton.h>

WirelessTagButton button;

void setup()
{
    Tiny.begin();
}

void loop()
{
    const auto event = button.poll(Tiny.buttonPressed(), millis());
    if (event.clicks == 2) {
        Tiny.setRGB(0, 8, 0);
    }
    if (event.longPress) {
        Tiny.clearRGB();
    }
    delay(5);
}
```

Both edges must settle for 20 ms. The result holds the debounced `pressed`
state. `justPressed` and `justReleased` are true for one poll each.
Successive short presses with a gap under 300 ms form a group. After the
gap expires, `clicks` reports the group size once, up to 255. A 1 s hold
reports `longPress` once and contributes no click. Handle the fields
independently because a previous click group can finish on the same poll.

The timing matches [WT_BSP v2.0](https://github.com/Wireless-TAG-Maker/WT_BSP/blob/v2.0/components/wt_bsp/features/wt_bsp_button/wt_bsp_button.c).
Polling uses unsigned elapsed times across `millis()` rollover and starts
no interrupts or tasks. A press that occurs entirely between polls is missed.

## SD support and ownership

After `Tiny.beginSD()` succeeds, `Tiny.sd()` returns a borrowed `fs::FS *` for use
with Arduino `File`. It returns `nullptr` before mounting, after `endSD()`, or
when SD is unsupported. Close all files before calling `endSD()`.

P4/P4X use the core's global `SD_MMC` object with the variant's slot-0 pins and
3.3 V LDO4. P4C61 uses the global `SD` object and an owned `SPIClass(FSPI)` with
SCK43, MOSI44, MISO39 and CS42, avoiding the SDMMC controller used by ESP-Hosted.
The initial clock is 20 MHz. Mount failure never formats the card.

Do not independently mount, reconfigure or stop the same global `SD` / `SD_MMC`
object while this helper owns it. Do not use a second FSPI instance on P4C61 at
the same time. Calls to this library must be serialized by the application.

**S31 SD is intentionally unsupported in this standalone library.** Its slot-0
pads require a separate 1.8 V LDO supply, while the unmodified core's `SD_MMC` API
does not expose all of the necessary board-specific voltage configuration.
`beginSD()` therefore returns `false` without touching SD, SPI or the pad LDO;
`endSD()` is a no-op for that board. RGB, button and board information remain
available. This library neither requires nor applies a custom core patch.

P4C61 Wi-Fi is outside this library. It needs matching ESP-Hosted firmware and
transport support; no C61 wireless interoperability or simultaneous wireless/SD
operation is claimed here. This standalone release has not been validated on
physical hardware.

## Examples and verification

- `BoardInfo`: prints the board, chip, memory and pin information.
- `RGBButton`: reads the raw button level and controls the RGB LED.
- `ButtonEvents`: shows debounced edges, grouped clicks and long presses.
- `SDCard`: lists the card root and unmounts it; never writes or formats a card.
  On S31 it reports unsupported SD and returns.

The host checks compile the library against Arduino fakes and the actual
variant headers. They cover the existing API, button timing, GRB order,
SD/SPI failure cleanup, filesystem ownership and the S31 no-access path.

### Board configuration checks for contributors

The library reads GPIO definitions from the selected Arduino variant.
`src/core/BoardConfig.h` selects the supported SD path and button defaults.
The RGB, button and SD implementations live under `src/drivers/`.
The configuration checks use WT_BSP and Python. Installing this library
does not add either dependency to your sketch.

From the library root, point the checks at Arduino-ESP32 4.0.0 and
[WT_BSP v2.0](https://github.com/Wireless-TAG-Maker/WT_BSP/tree/v2.0/components/wt_bsp/boards).
Keep `boards.txt` next to the Arduino `variants` directory.

```sh
boards=/path/to/WT_BSP/components/wt_bsp/boards
variants=/path/to/arduino-esp32/variants
python3 tools/check_board_config.py --boards-dir "$boards" --variants-dir "$variants"
python3 tests/test_board_config.py --boards-dir "$boards" --variants-dir "$variants"
python3 tests/run_host_tests.py --variants-dir "$variants"
```

The checker compares the six supported targets, SDK variants, RGB and button
wiring, SD signals and power metadata. It also checks camera signals,
display bus availability, touch addresses and P4C61 ESP-Hosted wiring.
P4C61 keeps the Arduino SDSPI mapping
even though WT_BSP uses SDMMC slot 0 with LDO4. S31 retains SD wiring
metadata while the helper stays disabled. Arduino keeps `INPUT_PULLUP` on
all six boards regardless of the BSP's per-board pull setting.

CI checks out [espressif/arduino-esp32 at tag 4.0.0](https://github.com/espressif/arduino-esp32/tree/4.0.0)
under `sketchbook/hardware/espressif/esp32`. This source layout gives CI the
board prefix `espressif:esp32:`. Boards Manager installations use `esp32:esp32:`.
CI runs the host checks, validates each board and compiles the core's
`CIBoardsTest` and all four examples for each of the six boards.
It records the core commit and CLI version and passes `--library` explicitly
to test the local library. CI does not upload firmware. Verify LED timing,
USB enumeration, SD power and card reads on the physical boards.

The CI installer reads the selected core's package manifest, downloads only its
SDK, RISC-V compiler and esptool over verified HTTPS, checks each archive's
declared size and SHA-256, and uses the unchanged core installer to extract it.

Before releasing an update, run the Library Manager checks in the library root.

```sh
arduino-lint --project-type library --library-manager update --compliance strict .
```

Select `update` when running the lint check manually in GitHub Actions.
Push and pull-request runs use strict checks without registry-name lookup.

## License and support

Copyright 2026 Wireless-Tag. [Apache License 2.0](LICENSE).
The original helpers were exported from the local WT_Arduino board package;
its hardware mappings are based on the
[ESP-IDF WT_BSP](https://github.com/Wireless-TAG-Maker/WT_BSP).
This standalone edition explicitly disables S31 SD instead of depending on the
board package's core modification.

Report library problems at the
[WirelessTagTiny issue tracker](https://github.com/Wireless-TAG-Maker/WirelessTagTiny/issues).
