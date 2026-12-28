# Cardputer ADV board support

Native ESP-IDF drivers, with no Arduino, M5Unified, LVGL, or PSRAM dependency.
Only the ADV's TCA8418 keyboard is supported. A standard Cardputer uses a
different keyboard circuit and must not be selected as this board.

| Function | GPIO |
| --- | --- |
| LCD reset, DC, MOSI, clock, CS, backlight | 33, 34, 35, 36, 37, 38 |
| Keyboard SDA, SCL, interrupt | 8, 9, 11 |

The LCD uses SPI3, 40 MHz, ST7789, 240×135, landscape, inverted colors, BGR,
and a rotated controller gap of (40, 53). Rendering uses a single 8-row DMA
strip, 3,840 bytes. The buffer is reused only after the transfer callback.
The board does not allocate a full-screen buffer and leaves SPI2 available
for a future microSD adapter (CS12/MOSI14/CLK40/MISO39).

The keyboard uses the new ESP-IDF I2C master driver at address `0x34`,
400 kHz. A bounded FIFO poll reads physical press/release events; releases,
invalid coordinates and duplicate presses cannot initiate an install.
Physical arrow legends (`;` up, `.` down, `,` left, `/` right) and digits
1/2/3 only keep the one-screen menu active; 0.7.0 has one unified DualBoot package.
The startup mode is selected on Switch; navigation and theme selection never
write microSD.
FIFO overflow is drained without replaying commands. Three consecutive I2C
failures disable input and show a keyboard error until the device restarts.

Reference hardware sources (consulted 2026-12-05):

- [Official Cardputer ADV pin map](https://docs.m5stack.com/en/core/Cardputer-Adv).
- [M5Cardputer ADV keyboard mapping](https://github.com/m5stack/M5Cardputer/blob/bf64d3178ab43928fa02365fbe3937cec99716ad/src/utility/Keyboard/KeyboardReader/TCA8418.cpp).
- [M5Cardputer physical key layout](https://github.com/m5stack/M5Cardputer/blob/bf64d3178ab43928fa02365fbe3937cec99716ad/src/utility/Keyboard/Keyboard.h).
- [M5GFX panel parameters](https://github.com/m5stack/M5GFX/blob/504242a08f9f0518455596316cd83e92c66aeb10/src/board_detect/m5/generated/esp32s3_board_data.hpp).
- [Espressif SPI LCD API](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-reference/peripherals/lcd/spi_lcd.html).

The implementation was written for this branch using the documented hardware
registers and wiring. It does not vendor the M5Stack/Adafruit drivers. Native
rendering tests cover pixels and key mapping, but physical display orientation,
colors, key scanning, and simultaneous Wi-Fi operation still require a test on
a Cardputer ADV.

## Launcher runtime boundaries

The board and UI components never call partition-write, OTA-selection, NVS,
or flash-erase APIs. Changing a theme only changes RAM. Escape/Backspace
cancels a running install or search and returns to the first screen when cancellation is accepted; it is not a reboot or Launcher-return action.
Returning to the existing Launcher uses its own power-on boot flow. A serial
`reboot` requests a software reset and can boot the same selected OTA app.
The existing Launcher bootloader and its protected `app/test` partition must
be preserved during installation. A label such as `app0` is insufficient to
identify that protected partition; inspect its type and subtype.

The application uses USB Serial/JTAG, not USB mass storage. Its USB device can
therefore enumerate differently from Launcher after an app switch. This does
not alter a data partition. For an application installed alongside Launcher,
keep PHY calibration persistence and Wi-Fi NVS persistence disabled and do not
initialize or erase the shared NVS partition. These settings are enforced by
the firmware profile, outside this board component.

Espressif documents forward application compatibility with an older
[ESP32-S3 bootloader](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-guides/bootloader.html).
Still test the built application against the exact preserved bootloader:
rebuilding a new bootloader is not a substitute for that compatibility check.
