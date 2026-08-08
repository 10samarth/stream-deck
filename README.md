# ESP32-S3 macOS Stream Deck

A touchscreen macro deck for the LCDWiki ES3C28P. It uses the board's
ESP32-S3, ILI9341V display, and FT6336G capacitive touch controller to launch
macOS applications and websites through USB HID keyboard input.

The interface provides four pages of touch targets, flicker-free
page navigation, one action per physical tap, an on-device Pomodoro timer, and
persistent screen-brightness and idle-power settings. A macOS companion can
also supply live clock, CPU, RAM, volume, and weather data to an on-device
dashboard over the same USB cable.

## Hardware

- LCDWiki ES3C28P touchscreen board (the ES3N28P does not include touch)
- ESP32-S3 N16R8: 16 MB flash and 8 MB OPI PSRAM
- 2.8-inch 240 x 320 ILI9341V SPI display
- FT6336G capacitive touch controller at I2C address `0x38`
- USB-C connection to a Mac

The sketch rotates the display into a logical 320 x 240 landscape layout. All
board pin assignments are centralized in `DeckConfig.h`.

## Features

- Launch Firefox, ChatGPT, Visual Studio Code, GitHub Desktop, Slack, Outlook,
  and Chrome through Spotlight
- Open LeetCode, YouTube, and YouTube Music in Firefox
- Run a 25/5/15-minute Pomodoro timer directly on the deck
- Adjust backlight brightness and automatic dim/screen-off behavior on-device
- Enable an always-on display mode when automatic dimming is not wanted
- Wake instantly on touch without accidentally triggering a deck action
- Navigate between pages with horizontal swipes
- Render RGB565 icons from generated, flash-resident bitmap data
- Show live macOS CPU, RAM, system volume, local time, and weather
- Adjust macOS output volume from the dashboard

## Software requirements

- Arduino IDE 2.x or Arduino CLI
- Espressif ESP32 Arduino core with USB HID support
- [Adafruit ILI9341](https://github.com/adafruit/Adafruit_ILI9341)
- Adafruit GFX Library (installed as a dependency of Adafruit ILI9341)

The icon conversion utility additionally requires Python 3 and Pillow:

```sh
python3 -m pip install Pillow
```

## Build and upload

1. Open `stream-deck.ino` in the Arduino IDE.
2. Select an ESP32-S3 board configuration compatible with the N16R8 module.
3. Configure 16 MB flash, 8 MB OPI PSRAM, and USB OTG/TinyUSB HID support.
4. Install the libraries listed above.
5. Connect the ES3C28P over USB-C, select its port, and upload the sketch.
6. Keep the board connected to the Mac so it can act as a USB keyboard.

For live widgets, keep `USB CDC On Boot` disabled. The sketch explicitly adds
a CDC serial interface to the existing keyboard and consumer-control HID
interfaces, forming one composite USB device.

After reset, the deck waits one second for macOS to recognize the HID device.
If the touch controller is not detected, the display shows `Touch not found`.

> The precise Arduino board-menu labels vary between ESP32 core versions. Keep
> the flash, PSRAM, and native USB settings consistent with the ES3C28P N16R8.

## Using the deck

Tap a button once to run its action. A tap is committed on release so the deck
can distinguish it from a swipe, and a single physical touch cannot trigger an
action repeatedly. Swipe left for the next page or right for the previous page;
the pages wrap in both directions.

The Dashboard button is on the fourth page beside Settings. The dashboard uses
five dedicated full-screen widget pages instead of fitting every value onto one
screen. Swipe horizontally between:

- an analog and digital clock
- animated CPU and RAM gauges with a scrolling history graph
- an animated macOS output-volume dial with mute and volume controls
- an animated weather illustration and current conditions
- a circular Pomodoro timer with start, pause, reset, and skip controls

Tap `X` in the upper-left corner of any widget page to return to the deck. Page
dots show the current position. Animations are non-blocking and redraw only the
regions that change. The connection indicator is green while live host updates
are arriving and amber when the companion is disconnected. Individual widgets
show unavailable or stale states instead of retaining old readings forever.

## macOS live-widget companion

Build the native Swift companion:

```sh
cd macos-companion
swift build -c release
```

Run it without weather:

```sh
.build/release/stream-deck-companion
```

To enable weather, supply coordinates and a temperature unit. Coordinates are
not inferred, stored by the firmware, or committed to this repository:

```sh
.build/release/stream-deck-companion \
  --latitude 37.7749 \
  --longitude -122.4194 \
  --temperature-unit fahrenheit
```

The companion automatically reconnects to the first `/dev/cu.usbmodem*`
device. See `macos-companion/README.md` for all options.

The Pomodoro screen has four controls:

- `EXIT` returns to the deck
- `START` / `PAUSE` controls the timer
- `RESET` restarts the current phase
- `SKIP` advances to the next phase

The Settings button is on the fourth deck page. Its main screen adjusts normal
brightness in 5% steps. Tap `ADV` to change dim brightness, the idle time before
dimming, or the idle time before the backlight turns off. `DEFAULTS` restores:

- Normal brightness: 65%
- Dim brightness: 20%
- Dim after: 5 minutes
- Backlight off after: 25 minutes

Settings are saved in ESP32 non-volatile storage. The first touch while dimmed
or off restores normal brightness and is consumed as a wake gesture; release it
before tapping the intended deck control.

Advanced Settings also provides an `AOD ON` / `AOD OFF` toggle. When always-on
display is enabled, both automatic dimming and backlight shutoff are disabled.
The backlight uses 20 kHz PWM to avoid visible rolling bands at reduced levels.

## Project structure

| File | Responsibility |
| --- | --- |
| `stream-deck.ino` | Hardware startup order and Arduino lifecycle |
| `DeckConfig.h` | Pin assignments and display geometry |
| `Hardware.h/.cpp` | Shared display and USB keyboard instances |
| `TouchController.h/.cpp` | FT6336G initialization and coordinate reads |
| `DeckUI.h/.cpp` | Page drawing, navigation, and hit testing |
| `DashboardApp.h/.cpp` | Live-widget dashboard drawing and controls |
| `HostLink.h/.cpp` | Fixed-buffer USB CDC host-message parser |
| `LiveData.h/.cpp` | Timestamped clock, metrics, volume, and weather state |
| `DisplayPower.h/.cpp` | PWM brightness, saved preferences, idle dim/off, and wake handling |
| `ActionIds.h` | Stable action identifiers |
| `MacActions.h/.cpp` | macOS application, shortcut, and URL actions |
| `PomodoroApp.h/.cpp` | On-device focus and break timer |
| `SettingsApp.h/.cpp` | Brightness and advanced idle-power settings UI |
| `*_icon.h` | Generated RGB565 icon pixels and transparency masks |
| `png_to_rgb565.py` | PNG-to-header conversion utility |
| `macos-companion/` | Native Swift telemetry and weather companion |

## Adding an action

1. Append a stable identifier to `ActionIds.h`; do not renumber existing IDs.
2. Add the button color and icon drawing case in `DeckUI.cpp`.
3. Place the action in `PAGE_ACTIONS` and keep the four-button pages consistent.
4. Add its behavior to `MacActions::run()`.
5. Generate and include an icon header if the action needs one.

To regenerate an icon from a PNG:

```sh
python3 png_to_rgb565.py icon.png icon_name
```

This writes `icon_name.h`. Do not manually edit the generated bitmap arrays.

## Pin map

| Function | GPIO |
| --- | ---: |
| LCD CS | 10 |
| LCD DC | 46 |
| LCD SCLK | 12 |
| LCD MOSI | 11 |
| LCD MISO | 13 |
| LCD backlight | 45 |
| Touch SDA | 16 |
| Touch SCL | 15 |
| Touch reset | 18 |
| Touch interrupt | 17 |

The display reset is shared with the ESP32-S3 reset line and therefore is not
assigned a software-controlled GPIO.

## License

No license has been selected yet.
