# Stream Deck Companion for macOS

Stream Deck Companion is a native, standalone macOS app that sends live Mac
data to the ESP32-S3 deck over its composite USB serial connection. It provides:

- local time and date
- total CPU and memory utilization
- default output-device volume and mute state
- Mac battery percentage
- current weather from Open-Meteo when coordinates are enabled

The app has a native settings window, remembers its configuration, reconnects
automatically after the deck is unplugged or reset, and can open at login. It
does not require Accessibility permission. Weather coordinates are stored only
in the app's local macOS preferences.

It also configures all 16 touchscreen slots across the deck's four pages. Each
slot can be empty, open a Mac application, open a website, or open the on-device
Pomodoro, Settings, or Dashboard screen. Labels, icon choices, and colors are
editable.

## Requirements

- macOS 13 Ventura or later
- Xcode Command Line Tools with Swift 6.1 or later to build the app

Install the command-line tools, if needed, with:

```sh
xcode-select --install
```

## Build the standalone app

From this directory, run:

```sh
./build-app.sh
```

The script compiles a release binary, creates the app icon, assembles the app
bundle, and applies an ad-hoc local code signature. Its output is:

```text
.build/Stream Deck Companion.app
```

Double-click that app to run it. To keep it permanently, drag it into the
`Applications` folder before enabling **Open Stream Deck Companion when I log
in**.

Because this is a locally built app rather than an App Store release, macOS may
ask for confirmation the first time it opens. Control-click the app, choose
**Open**, and confirm if a normal double-click is blocked.

## Configure it

1. Connect the deck to the Mac over USB-C.
2. Leave automatic device detection enabled for the usual single-deck setup.
3. Optionally enable weather and enter latitude and longitude.
4. Click **Save & Restart Connection**.
5. Wait for the status card to turn green and show the `/dev/cu.usbmodem…`
   device path.

## Configure deck buttons

The updated firmware must be uploaded to the deck once before configuration
sync is available.

1. Open the **Deck Buttons** section in the companion.
2. Choose one of the four pages and select a button in the 2-by-2 preview.
3. Use **Apply Preset** for a built-in choice, or select **Open application** or
   **Open website** and enter a custom target.
4. Edit the label, icon, and color as desired.
5. Click **Save & Send to Deck**.

Application targets use the app's macOS display name, such as `Safari`,
`Spotify`, or `Visual Studio Code`. They are opened through Spotlight by the
deck's USB keyboard interface. Use **Choose App…** to select an installed
application without typing its name. Website targets must be complete `http://`
or `https://` URLs and open in Firefox.

Labels are limited to 15 basic ASCII characters, while targets are limited to
96 characters. The app validates the complete profile before sending it. The
deck commits all 16 buttons as one transaction and stores the profile in
non-volatile memory, preventing a partial layout if transmission is interrupted.

Use **Restore Defaults**, followed by **Save & Send to Deck**, to recover the
original layout. The companion automatically resends its locally saved profile
after future USB reconnects.

If multiple USB modem devices are connected, disable automatic detection and
enter the exact serial path. List candidate paths in Terminal with:

```sh
ls /dev/cu.usbmodem*
```

The app retries the device every two seconds, so it can remain open while the
deck resets or reconnects.

## Firmware board settings

Compile the Arduino sketch with:

- USB Mode: `USB-OTG (TinyUSB)`
- USB CDC On Boot: `Disabled`
- 16 MB flash
- OPI PSRAM

The sketch instantiates CDC explicitly alongside keyboard and consumer-control
HID. Opening the serial channel is configured not to reboot the deck.

The application has no third-party Swift package dependencies.
