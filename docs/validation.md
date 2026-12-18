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
7. Test cold starts, USB resets and several stop/start cycles. Save each
   failure even if an automatic reboot recovers.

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

## Results during development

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
- Two of six USB resets of the 0.3.0 FourBitSD firmware triggered a store
  access fault before Arduino setup. Both recovered on automatic reboot.
  The trace enters FreeRTOS idle-task creation. Eight resets of a minimal
  core-only build did not reproduce it. This resembles
  [ESP-IDF issue 19369](https://github.com/espressif/esp-idf/issues/19369).
  The cause remains unconfirmed. Keep this item open for hardware acceptance.
- Physical coverage on C3, C5, P4, P4C61 and S31 remains pending. Complete the
  device matrix and review startup stability before a stable release.
