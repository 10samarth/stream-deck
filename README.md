# ESP32-S3 macOS Stream Deck

A touchscreen macro deck for the LCDWiki ES3C28P. It uses the board's
ESP32-S3, ILI9341V display, and FT6336G capacitive touch controller to launch
macOS applications and websites through USB HID keyboard input.

The interface starts with four pages of touch targets and supports up to 16.
It provides flicker-free page navigation, one action per physical tap, an on-device Pomodoro timer, and
persistent screen-brightness and idle-power settings. A macOS companion can
also supply live clock, CPU, RAM, volume, Mac battery, and weather data to an on-device
dashboard over the same USB cable.

## Hardware

- LCDWiki ES3C28P touchscreen board (the ES3N28P does not include touch)
- ESP32-S3 N16R8: 16 MB flash and 8 MB OPI PSRAM
- 2.8-inch 240 x 320 ILI9341V SPI display
- FT6336G capacitive touch controller at I2C address `0x38`
- USB-C connection to a Mac

The sketch rotates the display into a logical 320 x 240 landscape layout. All
board pin assignments are centralized in `src/config/DeckConfig.h`.

## Features

- Launch Firefox, ChatGPT, Visual Studio Code, GitHub Desktop, Slack, Outlook,
  and Chrome through Spotlight
- Open LeetCode, YouTube, and YouTube Music in Firefox
- Add pages and configure four buttons per page from the native macOS companion,
  including custom app names, website URLs, shell scripts, labels, icons, and colors
- Run a 25/5/15-minute Pomodoro timer directly on the deck
- Adjust backlight brightness and automatic dim/screen-off behavior on-device
- Enable an always-on display mode when automatic dimming is not wanted
- Wake instantly on touch without accidentally triggering a deck action
- Navigate between pages with horizontal swipes
- Render RGB565 icons from generated, flash-resident bitmap data
- Show live macOS CPU, RAM, system volume, battery, local time, and weather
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

- a digital LCD clock with day, date, battery, and temperature status
- animated CPU and RAM gauges with a scrolling history graph
- an animated macOS output-volume dial with mute and volume controls
- an animated weather illustration and current conditions
- a USVSB status page with the next check, active stage, booking state, attention,
  and snapshot age

Swipe down on any widget page to return to the deck. Animations are non-blocking
and redraw only the regions that change. The clock shows unavailable markers
for stale battery or weather readings.

## macOS live-widget companion

The companion is a native macOS app with saved settings, live connection
status, automatic USB reconnection, weather configuration, and an optional
launch-at-login setting. Build the standalone `.app` bundle:

```sh
cd macos-companion
./build-app.sh
```

The app is created at:

```text
macos-companion/.build/Stream Deck Companion.app
```

Double-click it, optionally move it into `Applications`, and configure weather
and deck buttons from its window. In **Deck Buttons**, click **Add Page** to
append four empty buttons. Select a page and button, apply a preset or choose an
action, then edit its label, icon, color, and any application name, URL, or shell
script. Click **Save & Send to Deck** to apply the complete layout. Additional
pages require the updated firmware.

The firmware stores the received profile in non-volatile storage, so configured
application, website, and on-device buttons continue to work when the companion
is closed. Shell command buttons require updated firmware, a USB connection, and
the running companion, which executes the saved script on macOS. The companion
resends its saved profile whenever the deck reconnects. Custom applications open
through Spotlight, and custom websites open in Firefox.

Swipe up from a launcher page for [Context mode](macos-companion/README.md#context-mode).
The deck shows controls for the focused Mac app, including Firefox media when
the Firefox add-on is paired.

Weather coordinates are not inferred, stored by the firmware, or committed to
this repository. The companion automatically reconnects to the first
`/dev/cu.usbmodem*` device unless a specific path is configured. See
`macos-companion/README.md` for full build and setup instructions.

The Pomodoro screen has four controls:

- `EXIT` returns to the deck
- `START` / `PAUSE` controls the timer
- `RESET` restarts the current phase
- `SKIP` advances to the next phase

The Settings button is on the fourth deck page. Its main screen adjusts normal
brightness in 5% steps. Under `ROTATION`, `NORMAL` uses the default landscape
orientation and `FLIPPED` rotates the display and touch controls by 180 degrees.
Tap `ADV` to change dim brightness, the idle time before dimming, or the idle
time before the backlight turns off. `DEFAULTS` restores:

- Normal brightness: 65%
- Dim brightness: 20%
- Dim after: 5 minutes
- Backlight off after: 25 minutes
- Rotation: Normal

Settings are saved in ESP32 non-volatile storage. The first touch while dimmed
or off restores normal brightness and is consumed as a wake gesture; release it
before tapping the intended deck control.

Advanced Settings also provides an `AOD ON` / `AOD OFF` toggle. When always-on
display is enabled, both automatic dimming and backlight shutoff are disabled.
The backlight uses 20 kHz PWM to avoid visible rolling bands at reduced levels.

## Project structure

The root stays intentionally small. Arduino requires the primary `.ino` file
to remain in the sketch directory and recursively compiles firmware sources
under `src/`.

| Path | Responsibility |
| --- | --- |
| `stream-deck.ino` | Hardware startup order and Arduino lifecycle |
| `src/config/` | Board pins, display geometry, and compile-time configuration |
| `src/core/` | Shared display and USB device instances |
| `src/drivers/` | Touch input and display-power hardware integration |
| `src/actions/` | Stable action IDs and macOS action execution |
| `src/apps/` | Dashboard, Pomodoro, and Settings application screens |
| `src/services/` | USB host link and live telemetry state |
| `src/ui/` | Main deck layout, drawing, navigation, and hit testing |
| `src/assets/icons/` | Generated RGB565 icon headers compiled into firmware |
| `assets/icons/` | Editable source PNGs for generated icons |
| `tools/` | Development utilities such as the icon converter |
| `macos-companion/` | Native Swift telemetry and weather companion |

## Adding an action

Normal app and website changes no longer require a firmware edit. Use the Deck
Buttons editor in the macOS companion. The steps below are only for adding a
new built-in action or bitmap icon to the firmware itself.

1. Append a stable identifier to `src/actions/ActionIds.h`; do not renumber existing IDs.
2. Add the button color and icon drawing case in `src/ui/DeckUI.cpp`.
3. Place the action in `PAGE_ACTIONS` and keep the four-button pages consistent.
4. Add its behavior to `MacActions::run()` in `src/actions/MacActions.cpp`.
5. Generate and include an icon header if the action needs one.

To regenerate an icon from a PNG:

```sh
python3 tools/png_to_rgb565.py assets/icons/chatgpt.png chatgpt_icon
```

This writes `src/assets/icons/chatgpt_icon.h`. Do not manually edit the
generated bitmap arrays.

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
