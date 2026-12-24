# WirelessTagTiny

WirelessTagTiny 1.0.0-rc.1 provides RGB LED control, raw and debounced button
input, board information, SD mounting, display, touch, camera capture and
Wi-Fi examples on supported Wireless-Tag TINY boards.

This is a release candidate. Hardware coverage varies by example and board.
See the [changelog](CHANGELOG.md) and [hardware test results and open
issues](docs/validation.md) before deploying it.

Existing sketches keep the same `Tiny` API. Include `<WirelessTagButton.h>`
for optional click and long-press events.

This is a standalone library. It does not contain an ESP32 core, board definitions,
wireless firmware or USB UVC drivers.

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
3. For this candidate, run `python3 tools/package_library.py` from the
   repository root. Choose **Sketch > Include Library > Add .ZIP Library**
   and select the generated ZIP under `build/1.0.0-rc.1/`. For a published
   release, install **WirelessTagTiny** from **Library Manager**.
4. Select the **Wireless-Tag** board matching your module, open
   **File > Examples > WirelessTagTiny > BoardInfo**. Select the serial port,
   click **Upload** and open Serial Monitor at 115200 baud. Check the board
   name and memory sizes. Try `RGBButton` next, then choose a sketch from
   [Examples and verification](#examples-and-verification).

### Arduino CLI

The following commands install the published library. To test a candidate,
extract its ZIP and pass the extracted `WirelessTagTiny` directory to
`arduino-cli compile --library` in place of the registry copy.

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
| WT9932P4C61-TINY | 51 | 35 | SDSPI by default, optional 4-bit SDMMC on slot 0, LDO4 |
| WT9932S31-TINY | 19 | 61 | 4-bit SDMMC, slot 0, LDO1 at 1.8 V |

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
It holds LDO4 at 3.3 V for the SPI pads until the bus is released.
S31 defaults to four-bit SDMMC with its 1.8 V I/O supply on LDO1.
Mount failure never formats the card.

Use `Tiny.beginSDMMC()` for four-bit operation on any of the four boards with
a socket. The maximum clock is 20000 kHz by default. Pass 40000 to request
high speed. The card can negotiate a lower rate. Repeating the same request
keeps the active mount. A different limit or an existing SPI mount returns
`false`. `beginSD()` accepts any existing mount. Close all files and call
`Tiny.endSD()` before changing modes. Power cycle the card after using SPI
before switching to native mode, since a card can stay in SPI mode after reset.

The P4C61 and S31 variants do not configure the Arduino `SD_MMC` object for
slot 0. These boards use the core's bundled IDF driver directly and expose the
same Arduino FS interface. On P4C61 the native path controls the 3.3 V I/O
rail through LDO4. A one-bit fallback fails the mount on these two boards.
The Arduino core and its variants need no changes.

Keep the SD pins, host and `/sdcard` mount point exclusive to the helper.
Do not start a second FSPI instance on P4C61 while using SPI. Serialize all
calls and keep ESP-Hosted off during P4C61 four-bit tests.

Simultaneous SD and wireless operation has not been validated.
Read-only tests on a WT9932P4X-TINY revision 3.2
with the P4X variant confirmed repeated mounts at 20 and 40 MHz as reported
by the driver. Two of six USB resets required an automatic reboot before
the sketch started. The P4C61 configuration was exercised on that same P4X.
P4C61 and S31 hardware and sustained card writes still need validation.

## ST7102 display and ST7123 touch

The P4, P4X and P4C61 variants support the matching 480 × 640 MIPI DSI module.
Enable PSRAM. **Disconnect power before connecting the module.** The P4 and
P4X need a cable with contacts on opposite sides. The P4C61 needs contacts
on the same side. Check [the wiring guide](https://github.com/Wireless-TAG-Maker/WT_BSP/blob/v2.0/examples/peripherals/dsi/README.md)
before applying power.

Include `<WirelessTagDisplay.h>` and `<WirelessTagTouch.h>` on these boards.
Use one `WirelessTagDisplay` object. Both modes use a 60 Hz panel. DSI writes
cannot confirm that the panel is present. Use the color bars to verify it.

- Use `begin()` for immediate drawing on one 900 KiB frame buffer, as in
  `DisplayTouch`. Rapid updates can tear while the panel scans the buffer.
- For video, use `beginPreview()` to allocate three panel buffers. Draw each
  frame with `drawCameraFrame(*frame)` or one or more `drawBitmap()` calls.
  Release the camera frame after drawing, then call `present()` once.
  The panel switches to the completed page at a frame boundary. Redraw every
  changing region because each page retains its own previous contents.
  If the previous handover times out after 250 ms, `present()` returns
  `false` and keeps the staged frame available for retry. Call `end()`
  before changing modes. For 60 fps, start the panel and submit frames from
  the same pinned task. If the task is unpinned or runs on a different core
  from the panel interrupt, the driver waits for two frame completions
  between submissions to protect the page being scanned.
- Call `drawBitmap(x, y, width, height, pixels, bytes)` with tightly packed
  B, G, R bytes. A rectangle must fit the screen. The source buffer can
  be reused on return.
- `setBrightness(0..100)` sends the DCS brightness and control commands.
  Visible dimming depends on the module's backlight circuit.
- When a CSI module is connected, configure `WT_CAMERA_POWER_PIN` as an
  output, drive it HIGH and wait at least 100 ms before starting I²C.
  Keep it HIGH until all devices on the shared bus are finished. An inactive
  or floating camera can prevent ST7123 reads. The example drives this signal
  explicitly. The touch driver never changes camera pins.
- Start `Wire.begin(SDA, SCL, 100000)` once. `WirelessTagTouch::begin(Wire)`
  probes address `0x55`. Use `read(points, capacity, count)` to read native
  portrait coordinates. No contact is a successful read with zero points.
- Serialize calls. Call `touch.end()` before stopping the shared I²C bus,
  then `display.end()` to release the panel and its PHY supply.

## Camera capture

Include `<WirelessTagCamera.h>` and guard camera code with
`#if WTT_CAMERA_SUPPORTED`. Use the matching sensor and enable PSRAM.
Disconnect power before changing cables.

| Boards | Interface | Sensor | Output |
| --- | --- | --- | --- |
| P4, P4X, P4C61 | Two-lane CSI with the P4 ISP | SC2336 RAW8 or RAW10 | 1280 × 720 RGB565, low byte first |
| S31 | DVP | GC2145 | 1280 × 720 RGB565, high byte first |
| C3, C5 | Unavailable | — | Examples report that capture is unavailable |

On P4 boards both camera modes use the SC2336 ISP profile for automatic
exposure, gain and white balance. Allow about half a second at startup.

- `camera.begin(Wire)` uses the SDK's 30 fps RAW8 mode, allows up to 30 ms
  of exposure and discards 15 startup frames.
- `camera.beginPreview(Wire)` uses the [SC2336 60 fps RAW10 mode](https://github.com/espressif/esp-video-components/blob/f9414be3aad71589cdbe4fb963e4a6ffeb080f75/esp_cam_sensor/sensors/sc2336/private_include/sc2336_mipi_2lane_24Minput_1280x720_raw10_60fps.h).
  Arduino-ESP32 4.0.0 omits this table, so the library provides it with a
  222-line initial exposure. Preview allows up to 16 ms of exposure and
  discards 30 startup frames. Dim scenes may need more gain.

The S31 driver follows the [WT_BSP v2.0 DVP configuration](https://github.com/Wireless-TAG-Maker/WT_BSP/tree/v2.0/components/wt_bsp/features/wt_bsp_dvp)
with APLL, 24 MHz XCLK, inverted PCLK sampling and AEC interval `0x21`.
These settings are specific to the GC2145. Each 720p RGB565 buffer uses
1,843,200 bytes. Allow room in PSRAM for three camera frames and driver
buffers. `CameraDisplay` needs another 2,700 KiB for the three display pages.

1. Start `Wire` on the camera pins at 100 kHz as shown in `CameraCapture`.
   Use one camera object from a single pinned task such as the Arduino loop.
2. Call `camera.begin(Wire)`. With a shared P4 touch bus, drive
   `WT_CAMERA_POWER_PIN` HIGH at least 100 ms before starting the bus and
   pass `WirelessTagCamera::Power::External` as the second argument to
   either method, as in `CameraDisplay`. Keep the pin HIGH for the life of the bus.
3. `camera.acquire(timeoutMs)` returns a borrowed frame or `nullptr`.
   Check `camera.lastError()` on failure. The default timeout is 1000 ms.
   Pass 0 to poll. A frame includes dimensions, byte count, byte order,
   a data pointer and a timestamp in microseconds since boot. P4 timestamps
   are recorded at dequeue. S31 timestamps are recorded at the end of the frame.
4. Call `camera.release()` once after processing or copying the frame.
   Do not reuse the pointer afterwards. The driver can discard frames
   while the application is busy. A second outstanding borrow is rejected.
5. Call `camera.end()` before `Wire.end()`. In managed mode this also
   lowers the P4 camera control pin. Stop other bus users first or choose
   external power mode. A failed cleanup can be retried.

### P4 CSI compatibility

Arduino-ESP32 4.0.0 enables the DW-GDMA internal-memory check on P4 while
the CSI driver uses the default allocator for its callback context. This can
fail at startup with `user context not in internal RAM`. On affected IDF 6.1
builds the library uses a private copy of [Espressif's CSI controller](https://github.com/espressif/esp-idf/tree/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_driver_cam/csi/src)
under Apache-2.0. It requests internal RAM for the controller and keeps
image buffers in PSRAM. Other configurations use the SDK factory directly.
The camera is linked from the library archive on demand. No global
allocator or core files are changed. Keep the CSI controller and ESP Video
devices exclusive to this library while capturing. The adapter in
`compat/VideoDevice.h` uses internal ESP Video 2.6.0 entry points to bind
the SC2336 directly. Review it before changing SDK versions.

## Wi-Fi and local TCP

Use the standard Arduino-ESP32 `WiFi`, `WiFiServer` and `WiFiClient` APIs.
C3, C5 and S31 use their integrated radios. On a P4C61, attach the antenna
and keep the SDIO ESP-Hosted application on the C61. The P4 sketch has one
additional setup call before any Wi-Fi operations:

```cpp
#include <WiFi.h>
#include <WirelessTagWiFi.h>

// In setup(), on WT9932P4C61-TINY:
if (!TinyWiFi::prepare()) {
    Serial.println("Check P4C61 ESP-Hosted support and SDIO pins.");
    return;
}
WiFi.persistent(false);
WiFi.begin(ssid, password);
```

1. Save private copies of `WiFiTCPServer` and `WiFiTCPClient`. Enter the
   SSID and password of the same password-protected 2.4 GHz test network.
   Credentials are compiled into the application. Keep private sketches
   and their binaries out of version control.
2. Upload the server to one board. At 115200 baud read its IPv4 address.
   From a computer on the same LAN, run `printf 'PING\n' | nc SERVER_IP 3333`
   with the actual address. Expect `PONG`, then the server closes the socket.
3. Set `serverIP` in the client sketch to the server's IP address. Upload
   to another board. Each attempt sends `PING` followed by LF and checks
   for `PONG` followed by LF. The client waits five seconds between attempts.
   This plain TCP demo is for trusted LANs. Keep port 3333 off the Internet.

### P4C61 transport and firmware maintenance

Arduino-ESP32 4.0.0 ships a P4 transport configured for a C6. Changing
the SDIO pins alone leaves the wrong coprocessor check in place.
`TinyWiFi::prepare()` selects the C61 build of the ESP-Hosted transport
and sets the variant's SDIO pins, including GPIO13 for reset. The SDK
installation stays unchanged. This compatibility code targets Wi-Fi on
the tested core. It does not configure BLE or perform coprocessor OTA.

For C61 maintenance, upload `P4FlashC61` to the P4 via J9/FUSB with the
default Hardware CDC and JTAG settings. Connect J10/HUSB and select the
new `P4FlashC61` serial device. Close serial monitors before using esptool.
Replace `HUSB_PORT` below with that port:

```sh
esptool --chip esp32c61 --port HUSB_PORT --baud 115200 --no-stub flash-id
```

This reads the flash ID. The bridge does not initiate a write. Back up
the C61 before writing any firmware and use a board-compatible SDIO image
with the correct flash layout. Upload a Wi-Fi sketch to the P4 via FUSB
to resume networking. Normal Wi-Fi use does not require the bridge.

## Examples and verification

The ZIP contains 17 examples. **P4 family** refers to WT9932P4, P4X
and P4C61 TINY. Each sketch prints a message on unsupported boards.

| Example | Boards | What to try |
| --- | --- | --- |
| `BoardInfo` | All six | Check the selected model, chip, memory and pins. |
| `RGBButton` | All six | Hold the button to switch the LED from green to red. |
| `ButtonEvents` | All six | Test grouped clicks and a long press. |
| `RGBEffects` | All six | Watch blue breathing, a red/green fade and a rainbow. Press to advance early or wait eight seconds. |
| `WiFiStatusRGB` | C3, C5, S31, P4C61 | Set a network name and password in a private copy. Press the button to reconnect. |
| `WiFiTCPServer` | C3, C5, S31, P4C61 | Accept one request per connection on TCP port 3333. |
| `WiFiTCPClient` | C3, C5, S31, P4C61 | Connect to the configured server and check its reply. |
| `P4FlashC61` | P4C61 | Bridge USB CDC on HUSB to the C61 UART for host tools. |
| `SDCard` | P4 family, S31 | List the root directory without writing. |
| `FourBitSD` | P4 family, S31 | Check the root at 20, 40 and 20 MHz limits with an unmount between attempts. |
| `SDReadWrite` | P4 family, S31 | Create a temporary file, write and append text, verify all 57 bytes and remove only that file. |
| `DisplayTouch` | P4 family | Draw white marks on six color bars. |
| `CameraCapture` | P4 family, S31 | Print the timestamp and center pixel of each sampled frame. |
| `CameraLifecycle` | P4 family, S31 | Check two capture cycles and the CRC of a held frame. |
| `CameraSnapshotSD` | P4 family, S31 | Press the board button to save one full-resolution photo. |
| `CameraDisplay` | P4 family | View a 640 × 360 preview targeting 60 fps. Compare the submitted frame rate with the panel refresh rate. |
| `CameraDisplaySnapshot` | P4 family | Tap the live preview to save a photo. Rotate the panel clockwise for landscape viewing. |

`WiFiStatusRGB` uses the Wi-Fi library in Arduino-ESP32. Orange indicates
missing credentials, blue means connecting, green means connected and red
means waiting to retry. Retry delays start at one second and double up to
32 seconds. Keep your credentials out of version control.

Both snapshot examples also accept a lowercase `s` over Serial. Enable
PSRAM and insert a writable FAT card before boot. The LED turns orange
during saving, green on verification and red on a save error. A 1280 × 720
24-bit BMP takes 2,764,854 bytes. The sketches skip existing image and
temporary filenames. They write `IMG_0001.TMP`, check every byte after
reopening it and rename it to `IMG_0001.BMP` on success. A failed write can
leave a temporary file. Wait for the `Saved` message before powering down.

`CameraSnapshotSD` waits for the save to finish. `CameraDisplaySnapshot`
copies one full RGB565 frame into a separate 1,843,200-byte PSRAM buffer.
A background task saves the copy while the panel continues showing new
frames. The sketch ignores additional requests while saving. Both preview
examples use PPA to read alternate rows, halve the width and rotate the
image into an RGB888 back buffer. A panel refresh can repeat a frame.

The host checks compile the library against Arduino fakes and the actual
variant headers. They cover the existing API, button timing, GRB order,
SD/SPI failure cleanup, filesystem ownership, four-bit negotiation, clock
limits, S31 and P4C61 power sequences, screen bounds, brightness commands
and touch report parsing. Synthetic P4 and S31 frames check BMP byte order,
orientation, colors and filename collisions. Run `python3 tests/sensors/run.py` to test sensor
setup and error recovery with a simulated bus. To check frame ownership,
CRC stability and repeated initialization on a real board, build and run
`examples/CameraLifecycle` with the matching sensor attached.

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
python3 tests/sensors/run.py
python3 tests/test_device_log.py
python3 tests/test_package.py
```

The checker compares the six supported targets, SDK variants, RGB and button
wiring, SD signals and power metadata. It also checks camera signals,
display bus availability, touch addresses and P4C61 ESP-Hosted wiring.
P4C61 keeps the Arduino SDSPI default alongside the native SDMMC option
from WT_BSP. Arduino keeps `INPUT_PULLUP` on
all six boards regardless of the BSP's per-board pull setting.

CI checks out [espressif/arduino-esp32 at tag 4.0.0](https://github.com/espressif/arduino-esp32/tree/4.0.0)
under `sketchbook/hardware/espressif/esp32`. This source layout gives CI the
board prefix `espressif:esp32:`. Boards Manager installations use `esp32:esp32:`.
CI runs the host checks, validates each board and compiles the core's
`CIBoardsTest` and all library examples for each of the six boards.
It records the core commit and CLI version and passes `--library` explicitly
to test the library extracted from the candidate ZIP. CI does not upload firmware. Verify LED timing,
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

The files in `src/drivers/WiFi/hosted/` are from Espressif Systems'
[ESP-Hosted 2.13.1](https://components.espressif.com/components/espressif/esp_hosted/versions/2.13.1)
under Apache-2.0. See the [transport notes](docs/validation.md#p4c61-transport-source)
before updating the core.

Report library problems at the
[WirelessTagTiny issue tracker](https://github.com/Wireless-TAG-Maker/WirelessTagTiny/issues).
