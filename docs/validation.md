# Hardware acceptance

## Scope

Build with Espressif Arduino-ESP32 4.0.0, select the exact board variant
and enable PSRAM when testing a display or camera. Confirm the model printed
on the PCB before flashing. The USB chip revision and the board name reported
by a sketch cannot distinguish a P4X from a P4C61 running the same firmware.

| Model | RGB and button | Socket | Screen and touch | Camera |
| --- | --- | --- | --- | --- |
| C3, C5 | Required | — | — | — |
| P4, P4X | Required | SDMMC | ST7102 and ST7123 | SC2336 CSI |
| P4C61 | Required | SPI and SDMMC | ST7102 and ST7123 | SC2336 CSI |
| S31 | Required | SDMMC | — | GC2145 DVP |

A passing build for an unavailable peripheral only verifies the unsupported
path. Disconnect power before changing connectors. Follow the [display
wiring guide](../README.md#st7102-display-and-st7123-touch) for the correct cable.

## Device procedure

1. Save a separate complete 115200 baud log for each boot. Record the board
   marking, core, module, card and library commit with the results.
2. Run BoardInfo, RGBButton and ButtonEvents. Verify the selected model and
   memory, three LED channels, raw button state and short and long presses.
3. Insert a known FAT card. Run FourBitSD first and check all three native
   mounts. Then run SDCard to list the root. On P4C61 this switches to SPI.
   Power cycle the card before returning from SPI to native mode. FourBitSD
   tests the requested clock limits and never writes card data.
4. Run DisplayTouch. Check the six bars, touch the corners and center, and
   verify that white marks follow the contacts. Repeat with the camera fitted.
5. Run CameraLifecycle. Each of the two cycles holds the first frame for
   400 ms and verifies an unchanged CRC, then checks that the second frame
   has a later timestamp. The CRC may differ between cycles. Check the
   pixels and timestamps in CameraCapture.
6. On P4 boards run CameraDisplay. Check exposure after settling, neutral
   surfaces, a saturated color target, movement, orientation and touch response.
   Compare the submitted frame rate with the panel refresh rate over a
   sustained run. At 60 Hz a panel can show the same page more than once.
   Check that the frame counter keeps increasing and note any pauses.
   Move a straight edge across the field of view. Check that the edge stays
   aligned across the screen while the three display buffers rotate. The
   serial frame counter alone cannot detect tearing.
7. Run RGBEffects. Check the blue breathing effect, red/green fade and
   rainbow. Wait for automatic changes and press the button to advance.
   On C3, C5, S31 and P4C61, set credentials in a private copy of WiFiStatusRGB.
   Check green when connected, red on loss of the access point, automatic
   recovery and button-triggered reconnection.
8. Use a writable FAT card with space for two photos and a temporary file.
   Run SDReadWrite and look for the matching temporary filename, a 57-byte
   readback and `PASS SDReadWrite`. Check that existing files are untouched.
9. Run CameraSnapshotSD with a suitable subject in view. Press the board
   button. On the P4 family, also run CameraDisplaySnapshot and tap the
   panel once. Check for one distinct `Saved` path per action, 2,764,854
   verified bytes per photo and increasing preview counts during and
   after a save. Sending `s` is an alternative trigger and does not test
   the physical input. On a PC check image orientation and colors if the
   subject is suitable for viewing.
10. Test cold starts, USB resets and several stop/start cycles. Save each
   failure even if an automatic reboot recovers.

11. On C3, C5, S31 and P4C61, run the [LAN test](../README.md#wi-fi-and-local-tcp)
    with a private copy of each sketch. Check exact five-byte replies, reject
    a malformed request and repeat a valid exchange on a new connection.
    Stop the listener, restart it and check that the client retries.
12. On P4C61, use the [USB bridge](../README.md#p4c61-transport-and-firmware-maintenance)
    and `flash-id` to identify the C61. This check requires no flash write
    on the C61. Record that result separately from the Wi-Fi test.

Run the serial checks from a repository checkout. Replace the log paths
and board name with those for the board under test.

```sh
python3 tools/check_device_log.py --board p4x --case sd FourBitSD.log
python3 tools/check_device_log.py --board p4x --case display DisplayTouch.log
python3 tools/check_device_log.py --board p4x --case camera CameraLifecycle.log
python3 tools/check_device_log.py --board p4x --case preview CameraDisplay.log
```

These checks reject a panic followed by a successful boot. Only FourBitSD
prints the selected model. For the other examples, `--board` checks whether
the board supports the test. The preview check requires two increasing frame
reports and checks the bounds of any touch coordinates present. Record the
duration, touch response, color, brightness, flashing and tearing separately.

## P4C61 transport source

For Arduino-ESP32 4.0.0, `src/drivers/WiFi/HostedC61.c` builds a single
translation unit with the C61 target. Its anchor in `TinyWiFi::prepare()`
causes the linker to select this member of `WirelessTagTiny.a` before the
SDK transport. Keep `dot_a_linkage=true` and retain the chip ID assertion.

The `hosted/` subdirectory contains byte-for-byte copies of the private
headers needed by `host/drivers/transport/transport_drv.c` from the
[2.13.1 component archive](https://components-file.espressif.com/components/espressif/esp_hosted/2.13.1/espressif__esp_hosted-v2.13.1.zip)
(SHA-256 `6ee844ccba09f37fe541de1d24cf756877ab117257b4fb5fcae689b19cc5492d`).
The headers retain their basenames. That C file is included unchanged as
`transport_drv.inc`. Public headers and the remaining objects come from the SDK.
The other C6 SDK configuration remains unchanged. Do not rely on its
coprocessor name fallback to select firmware for an update.

CI sets dummy parameters only in an extracted copy of the ZIP so the
compiler retains the Wi-Fi path. Run `tests/check_wifi_examples.py --check-maps`
with the directory containing the three P4C61 Wi-Fi build folders.
Recheck transport sources, ABI, linker maps and actual hardware for any
SDK upgrade. If the SDK already targets C61, only the pin setup is needed.

## Results during development

- WT9932P4C61-TINY, P4 revision 3.2, Arduino-ESP32 4.0.0. The HUSB bridge
  reported ESP32-C61HF4 revision 1.0 and 4 MB flash at 115200 baud with
  `--no-stub flash-id`. The C61 firmware was left intact. No C61 write or
  high-speed programming was tested.
- Using a local WPA2 access point and the existing C61 SDIO firmware,
  WiFiTCPServer replied to two valid requests with an invalid one in between.
  WiFiTCPClient retried after a refused connection and exchanged two messages.
  WiFiStatusRGB obtained an IP address, detected access point loss, waited
  one second, timed out, waited two seconds and reconnected automatically.
  Button-triggered Wi-Fi reconnection remains untested on this board.
- P4X, ESP32-P4 revision 3.2, 16 MiB flash and 32 MiB PSRAM. Native SD root
  checks passed at requested 20 / 40 / 20 MHz. A separate read-only sketch
  reported those clock rates and matching data from the first 512 bytes
  of the same file. Sustained writes were outside this test.
- The six color bars and white marks were confirmed on the physical screen.
  Serial output contained valid coordinates. With both modules connected,
  driving GPIO0 high before I²C setup eliminated the observed touch read
  errors in the control run.
- Two camera start/stop cycles passed the CRC hold checks. The initial raw
  implementation produced dark, tinted frames. With the SC2336 ISP profile
  enabled, the tester confirmed normal color, brightness and smooth movement.
  The scene was not a calibrated color target.
- In a P4X comparison with the same camera settings and 10 fps preview cap,
  a moving edge showed tearing with one display buffer. The tester confirmed
  that the edge stayed intact with triple buffering.
- In the P4X 720p60 preview test, a diagnostic build acquired and submitted
  2,763 frames in 46.068 s (59.98 fps). The display DMA completed 2,764
  scans. On-device CRC samples from eight rows changed between consecutive
  camera frames. The tester confirmed smooth motion, intact moving edges,
  correct orientation and normal color and brightness on the screen.
- A separate P4X diagnostic tracked the source page of each DSI DMA transfer.
  Over 70.163 s after startup, 4,209 completed scans carried 4,209 consecutive
  submissions (59.99 fps). The three pages rotated in order. CRC samples of
  the scaled image changed on every transition and held until page reuse.
  This measures transfers to the panel. Low-light performance remains untested.
- In five P4X start/stop cycles on the same I²C bus, alternating
  `camera.beginPreview()` and `camera.begin()` produced 60, 30, 60, 30
  and 60 fps. Free PSRAM after shutdown was identical across all five cycles.
- On P4X, RGBEffects cycled automatically and responded to the board button.
  SDReadWrite verified 57 bytes after append and removed its temporary file.
  CameraSnapshotSD and CameraDisplaySnapshot saved distinct 1280 × 720
  BMPs on a button press and a screen touch. Each file matched all
  2,764,854 expected bytes on the card. In this run, only the board read back
  the photos.
  A short tap was missed with the original 50 ms interval. Checking for
  initial contact every frame and clearing the LED at startup gave a clear
  response to a short tap in the retest. The third photo passed readback.
  The two reporting windows around the save measured 56.42 and 58.06 fps.
  A subsequent sample returned to about 60 fps. Card speeds can vary.
- WiFiStatusRGB compiled with the Wi-Fi station code on C3 and C5.
  Empty credentials, reconnection, backoff and the button were exercised
  with simulated Wi-Fi status. A real network test on these boards is pending.
- Two of six USB resets of the 0.3.0 FourBitSD firmware triggered a store
  access fault before Arduino setup. Both recovered on automatic reboot.
  The trace enters FreeRTOS idle-task creation. Eight resets of a minimal
  core-only build did not reproduce it. This resembles
  [ESP-IDF issue 19369](https://github.com/espressif/esp-idf/issues/19369).
  The cause remains unconfirmed. Keep this item open for hardware acceptance.
- In later 1.0.0-rc.1 tests with Arduino-ESP32 4.0.0, P4C61, P4X and S31
  passed FourBitSD, SDReadWrite, ButtonEvents and CameraLifecycle. P4C61 and
  P4X also passed the DisplayTouch and CameraDisplay serial checks. The host
  verified three 1280 × 720 BMPs per board against the recorded CRC32 values.
- The first P4C61 card failed to mount over SPI. After a power cycle and card
  replacement, the SPI tests passed. One P4X CameraSnapshotSD boot hit a
  store access fault. The board saved a photo after an automatic reboot and
  reached the ready prompt on three subsequent resets. The cause remains open.
- Hardware coverage is partial. C3, C5 and the original P4 still need device
  tests. S31 Wi-Fi and repeated P4X startup checks remain open.
