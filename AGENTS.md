# Stream Deck Project Guide

## Project overview

This is an Arduino touchscreen stream deck for the LCDWiki ES3C28P board that
controls macOS through USB HID keyboard actions. The board combines an ESP32-S3
with an ILI9341V display and an FT6336G capacitive-touch controller.

Keep the sketch modular. Do not move all implementation back into
`stream-deck.ino`.

## Source layout

- `stream-deck.ino`: Arduino lifecycle, hardware startup order, and main loop.
- `src/config/`: pin assignments, display geometry, and compile-time settings.
- `src/core/`: shared display and USB keyboard instances.
- `src/drivers/`: touch-controller and display-power hardware integration.
- `src/ui/`: main deck layout, drawing, navigation, and touch hit testing.
- `src/apps/`: self-contained dashboard, Pomodoro, and settings screens.
- `src/actions/`: stable action identifiers and macOS action execution.
- `src/services/`: host communication and timestamped live-data state.
- `src/assets/icons/`: generated RGB565 icon and transparency-mask data.
- `assets/icons/`: editable icon source PNGs.
- `tools/png_to_rgb565.py`: icon conversion utility.
- `macos-companion/`: native Swift telemetry and weather companion.

Put new behavior in the module that owns the responsibility. Keep the `.ino`
file limited to orchestration.

## Target hardware

The target is the touchscreen version of the LCDWiki 2.8-inch ESP32-S3 display:

- Board/SKU: ES3C28P (the ES3N28P variant has no touch screen).
- MCU module: ESP32-S3 N16R8, with 16 MB SPI flash and 8 MB OPI PSRAM.
- Display: 2.8-inch IPS TFT, native 240 x 320 resolution, ILI9341V controller,
  4-wire SPI, RGB565 normally used by this project.
- Touch: 2.8-inch capacitive panel, FT6336G controller, I2C interface, project
  address `0x38`.
- Power/programming: USB Type-C; the board also has a connector and charging
  circuit for a 3.7 V lithium-polymer battery.
- Vendor reference: https://www.lcdwiki.com/2.8inch_ESP32-S3_Display

The display's native portrait geometry becomes a logical 320 x 240 landscape
surface when the project applies rotation `3`.

### Project pin map

| Function | ESP32-S3 pin | Electrical/usage detail |
| --- | ---: | --- |
| LCD chip select | GPIO10 | Active low |
| LCD data/command | GPIO46 | High for data, low for command |
| LCD SPI clock | GPIO12 | SCLK |
| LCD SPI write data | GPIO11 | MOSI |
| LCD SPI read data | GPIO13 | MISO |
| LCD reset | EN/shared reset | Not driven by a separate GPIO in this project |
| LCD backlight | GPIO45 | Active high |
| Touch I2C data | GPIO16 | SDA; shared with the external I2C connector |
| Touch I2C clock | GPIO15 | SCL; shared with the external I2C connector |
| Touch reset | GPIO18 | Active low |
| Touch interrupt | GPIO17 | Active low; configured as input with pull-up |

Keep these definitions centralized in `src/config/DeckConfig.h`. The display is constructed
with no software-controlled reset pin because LCD reset is shared with the
ESP32-S3 reset line.

### Other on-board resources

Treat these pins as already assigned by the board when adding peripherals:

- Addressable RGB status LED: GPIO42.
- MicroSD SDIO: GPIO38 clock, GPIO40 command, and GPIO39/GPIO41/GPIO48/GPIO47
  for DATA0 through DATA3.
- Audio: GPIO1 enable (active low), GPIO4 master clock, GPIO5 bit clock, GPIO6
  output data, GPIO7 left/right clock, and GPIO8 input data.
- BOOT key: GPIO0; battery-voltage ADC: GPIO9.
- UART0: GPIO43 RX and GPIO44 TX.
- Expansion connector: GPIO2, GPIO3, GPIO14, and GPIO21.

The external I2C connector shares GPIO16/GPIO15 with the touch controller. Do
not reconfigure that bus or introduce an address conflict when attaching an I2C
peripheral.

## Hardware and behavior invariants

Preserve these values unless the user explicitly requests a hardware change:

- Display SPI frequency: 40 MHz.
- Display rotation: `3`.
- Display inversion: enabled.
- Touch I2C frequency: 400 kHz.
- Touch mapping for rotation 3: `screenX = 319 - rawY`, `screenY = rawX`.
- Main-loop delay: 1 ms while touch is available.
- A physical touch triggers only once and unlocks after release.
- Page changes repaint the header and buttons directly; do not clear the entire
  screen because that introduces flicker.
- Normal button taps have no redraw or pressed animation.
- Preserve existing HID delays unless testing demonstrates that macOS reliably
  accepts shorter timings.

Pin assignments and screen dimensions belong in `src/config/DeckConfig.h`. Avoid scattering
hardware constants through implementation files.

## Adding or changing buttons

When adding an action:

1. Add its identifier to `src/actions/ActionIds.h` without renumbering existing actions.
2. Add its background color and icon drawing case in `src/ui/DeckUI.cpp`.
3. Place it in `PAGE_ACTIONS` in `src/ui/DeckUI.cpp`.
4. Add its behavior to `MacActions::run()` in `src/actions/MacActions.cpp`.
5. Add or generate the corresponding `*_icon.h` if required.

Keep `PAGE_ACTIONS`, `PAGE_COUNT`, and the physical button layout consistent.
Every action shown by the UI must have both a drawing case and an execution case.

## Performance and memory

- Prefer compile-time constants and fixed-size arrays.
- Avoid dynamic allocation, Arduino `String`, and work inside the polling loop
  that is not required for the current touch sample.
- Keep icon data in generated headers with `PROGMEM`.
- Avoid extra full-screen draws, animation delays, and additional I2C reads.
- Module boundaries should remain zero-cost or negligible compared with display,
  I2C, and HID operations.

## Validation

After changes:

1. Compile using the user's configured Arduino board and installed libraries.
2. Treat compiler warnings as issues to investigate.
3. On hardware, verify touch detection, all four hit regions, page wrapping in
   both directions, and one action per physical tap.
4. Exercise every action and confirm application names and URLs still work on
   macOS.
5. Confirm page switching remains flicker-free.

If the Arduino CLI or the exact board configuration is unavailable, run the
strongest local syntax check possible and clearly state that a firmware compile
and hardware test remain outstanding.

## Editing generated assets

Do not hand-edit the large bitmap arrays in `src/assets/icons/*_icon.h`. Update
the source PNG in `assets/icons/` and regenerate the header with
`tools/png_to_rgb565.py`, then verify its dimensions and
mask visually on the device.
