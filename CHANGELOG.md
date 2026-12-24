# WirelessTagTiny changes

## 1.0.0

This release includes 17 examples for six Wireless-Tag TINY boards and
the storage, display, touch and camera drivers introduced during 0.3–0.5
development. It preserves the original eight Tiny methods and global object.
See [Validation](docs/validation.md) for device coverage and the intermittent
P4X startup failure.

- Add local WiFiTCPServer and WiFiTCPClient examples and extend WiFiStatusRGB
  to S31 and P4C61. Use the standard Wi-Fi API with C61 SDIO setup on P4C61.
- Add P4FlashC61 for C61 maintenance over HUSB. Check the bridge with host
  tests and check the Wi-Fi transport in the P4C61 linker maps.
- Check saved device logs for camera startup, frame progression, touch and SD access.
- Build a versioned Arduino library ZIP and verify its contents in CI.
- Keep the tested dependency pair at Arduino-ESP32 4.0.0 and WT_BSP v2.0.
- Prevent tearing in CameraDisplay with `beginPreview()` and `present()`.
  The default `begin()` still uses a single display buffer.
- Target 60 fps in CameraDisplay with a dedicated SC2336 mode, hardware
  scaling and rotation, and a single frame handover on the same core.
  Keep the default P4 camera mode at 30 fps.
- Add RGBEffects, WiFiStatusRGB, SDReadWrite, CameraSnapshotSD and
  CameraDisplaySnapshot. Both snapshot examples verify the complete
  BMP before publishing it. Existing library APIs are unchanged.

## 0.5.0

- Add 720p RGB565 capture for the P4 family's SC2336 and the S31's GC2145.
  An application borrows one frame at a time and returns it before shutdown.
- Use the SC2336 ISP profile for automatic gain, exposure, white balance and
  gamma. Keep the P4 CSI callback context in internal RAM.
- Provide CameraCapture, CameraLifecycle and CameraDisplay. Compile the board
  matrix in parallel and run sensor failure tests on the host.

## 0.4.0

- Add 480 × 640 ST7102 DSI output, brightness commands and ST7123 touch.
- Keep the shared camera control line active in DisplayTouch to avoid I²C
  failures when both modules are connected.

## 0.3.0

- Add four-bit SDMMC on S31 and an explicit four-bit option on P4C61.
  Retain the SPI default on P4C61 and enable the required I/O supply.
- Add a read-only 20 / 40 / 20 MHz remount example. An early P4C61 test
  used a P4X board with the P4C61 configuration. P4C61 hardware remains open.

## 0.2.0

- Separate board defaults and drivers, add optional debounced button events
  and check all six Arduino variants against WT_BSP v2.0.
