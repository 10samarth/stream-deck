# macOS Stream Deck Companion

This native Swift command-line companion sends local macOS telemetry to the
deck over its composite USB serial interface. It supplies:

- local time
- local day and date
- total CPU utilization
- memory utilization
- default output-device volume and mute state
- Mac battery percentage
- current weather through Open-Meteo when coordinates are configured

The companion does not require Accessibility permission. Weather coordinates
are never inferred or stored by the firmware.

## Build

```sh
cd macos-companion
swift build -c release
```

## Run

The companion automatically reconnects to the first `/dev/cu.usbmodem*`
device:

```sh
.build/release/stream-deck-companion
```

Enable weather by providing a latitude, longitude, and preferred unit:

```sh
.build/release/stream-deck-companion \
  --latitude 37.7749 \
  --longitude -122.4194 \
  --temperature-unit fahrenheit
```

Use `--port /dev/cu.usbmodem...` if more than one USB modem is connected. The
program retries the device every two seconds, so it can remain running while
the deck resets or reconnects.

## Firmware board settings

Compile the sketch with:

- USB Mode: `USB-OTG (TinyUSB)`
- USB CDC On Boot: `Disabled`
- 16 MB flash
- OPI PSRAM

The sketch instantiates CDC explicitly alongside keyboard and consumer-control
HID. Opening the serial channel is configured not to reboot the deck.
