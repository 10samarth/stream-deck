# Stream Deck Companion for macOS

Stream Deck Companion is a native, standalone macOS app that sends live Mac
data to the ESP32-S3 deck over its composite USB serial connection. It provides:

- local time and date
- total CPU and memory utilization
- default output-device volume and mute state
- Mac battery percentage
- current weather from Open-Meteo when coordinates are enabled
- optional, read-only USVSB status from a paired local Chrome extension

The app has a native settings window, remembers its configuration, reconnects
automatically after the deck is unplugged or reset, and can open at login. It
does not require Accessibility permission. Weather coordinates are stored only
in the app's local macOS preferences.

Closing the main window keeps the companion running so telemetry continues.
Click its Dock icon to reopen the window. Use **Stream Deck Companion > Quit
Stream Deck Companion** or press Command-Q when you want to stop it completely.

It also configures the deck's four default pages and can expand the layout to 16
pages of four buttons each. Each slot can be empty, open a Mac application,
open a website, or open the on-device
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

## Context mode

Swipe up from any launcher page to open Context. Swipe down or sideways to
return to the page you came from. Context uses the focused Mac app and shows
your first launcher page when the app has no profile or the companion disconnects.
The mode requires the updated companion and firmware.

In **Deck Buttons → Context mode**, click **Allow Keyboard Shortcuts** and enable
Stream Deck Companion in **System Settings → Privacy & Security → Accessibility**.
Enable it once for Firefox, VS Code, and ChatGPT shortcuts. In ChatGPT desktop,
assign **Search chats** to **⌘⇧K** in **Settings → Keyboard Shortcuts** to use the
Search Chats button.

| Context | Buttons |
| --- | --- |
| Firefox | Bookmarks Sidebar, Close Other Tabs, Reopen Tab, Add/Remove Bookmark |
| Firefox media | Play or Pause, Mute, Volume Down, Volume Up |
| VS Code | Start/Continue Debugging, Toggle Breakpoint, Terminal, Quick Open |
| ChatGPT desktop | New Chat, Temporary Chat, Search Chats, Sidebar |
| ChatGPT in Firefox | New Chat, Search Chats, Find in Page, Reopen Tab |

Bookmarks Sidebar opens or closes Firefox’s native Bookmarks sidebar. Close
Other Tabs keeps the active tab and closes every other tab in its window,
including pinned tabs. Add/Remove Bookmark saves the current page or removes
its existing bookmarks from Firefox. Closing tabs and changing bookmarks require
the paired add-on and its tab and bookmark permissions.

For Firefox tab and bookmark actions, media, and ChatGPT tab detection, enable
**Enable Firefox context add-on** in the companion and copy the pairing key.
In Firefox, open `about:debugging#/runtime/this-firefox`, click **Load Temporary Add-on**,
and select [the add-on manifest](../firefox-context/manifest.json). Open
**Stream Deck Context → Preferences** in `about:addons`, paste the key, and
save. The add-on’s Preferences show whether it is connected and detecting
playback. Reload any tabs that were already open. Firefox removes the temporary
add-on on restart. Use **Load Temporary Add-on** again after restarting Firefox.

Playback controls prefer HTML audio or video in the active Firefox tab, including
embedded players, and can also follow playback in another Firefox tab. Active
playback shows the media buttons even while another Mac app has focus. When
playback pauses, apps with their own Context profile can show their shortcuts
again. Volume buttons adjust your Mac’s output. The add-on sends playback state
and an opaque target ID over the local connection on port 3978.

## Configure deck buttons

The updated firmware must be uploaded to the deck once before configuration
sync is available.

For the first upload, hold the board's **BOOT** button, tap **RESET**, release
**BOOT**, wait for `/dev/cu.usbmodem…` to reappear, and then run the exact
Arduino CLI command from the project root:

```sh
arduino-cli upload \
  --fqbn "esp32:esp32:esp32s3:USBMode=default,CDCOnBoot=default,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,PSRAM=opi" \
  --port /dev/cu.usbmodemXXXX \
  --upload-property upload.speed=115200 \
  --input-dir /tmp/stream-deck-firmware-build .
```

The companion intentionally does not enable TinyUSB's automatic upload-reset
handshake: macOS toggles DTR/RTS during a normal serial open, which can look
like a bootloader request. Repeat the BOOT/reset sequence for later firmware
uploads.

1. Open the **Deck Buttons** section in the companion.
2. Choose a page or click **Add Page** to append four empty buttons. Select a
   button in the 2-by-2 preview. Additional pages require updated firmware.
3. Use **Apply Preset** for a built-in choice, or select **Open application**,
   **Open website**, or **Run shell command** and fill in its input.
4. Edit the label, icon, and color as desired.
5. Click **Save & Send to Deck**.

To remove a page, select it, click **Delete Page**, and confirm. The remaining
pages keep their buttons and move up in order. The deck requires at least four
pages. Click **Save & Send to Deck** to apply the change.

Application targets use the app's macOS display name, such as `Safari`,
`Spotify`, or `Visual Studio Code`. They are opened through Spotlight by the
deck's USB keyboard interface. Use **Choose App…** to select an installed
application without typing its name. Website targets must be complete `http://`
or `https://` URLs and open in Firefox.

**Run shell command** accepts a single command or a multiline script. The
updated firmware sends the button's command ID to the companion, which runs the
saved script with noninteractive `/bin/zsh` from your home directory. Keep the
companion running and the deck connected by USB. macOS may ask for Automation
permission when a command uses `osascript` to control an app.

Labels are limited to 15 basic ASCII characters. Application and website
targets are limited to 96 characters. The app stores shell scripts on the Mac
and validates the complete profile before sending it. The deck commits all
configured pages as one transaction and stores the profile in non-volatile
memory, preventing a partial layout if transmission is interrupted.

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
HID. Ordinary serial opens do not reboot the deck because the TinyUSB upload
reset handshake is intentionally disabled. Use the physical BOOT/reset sequence
above for every firmware upload.

The application has no third-party Swift package dependencies.

## USVSB local status display

The companion's receiver is off by default. In **Connection & Data**, enable
**Accept status from the Chrome extension**, enter the installed extension's
32-character ID, choose a loopback port (default `3977`), and click **Save &
Restart Connection**. Copy the generated pairing key into the extension's
**Local status display** setting and set its origin to
`http://127.0.0.1:3977` (or your chosen port). Regenerating the key requires
saving again and updating the extension.

The receiver binds only to `127.0.0.1`. It accepts authenticated JSON at
`POST /api/bookmyslot/status`, validates the documented version 1 snapshot,
and permits CORS only from the configured extension origin. The pairing key
stays in local preferences and is never sent to the deck. The deck receives a
compact status message over USB. It shows **STATUS STALE** after 120 seconds
without a fresh capture and suppresses any old Rapid Check claim.
Each accepted observer snapshot sends one USB status message; the companion
does not resend it on a timer.

The status page is the fifth dashboard page; swipe left from Weather. Swipe
down to return to the main deck. The extension must be installed and enabled
separately; this repository contains the Mac receiver and deck display.

## Agent Harness

The **Agent Harness** section runs Codex through the local Codex app-server and
uses the selected workspace with `workspace-write` sandboxing. It provides:

- typed tasks with streamed status, recap, cancellation, approvals, and answers
- deck microphone capture with fixed, on-device `en-US` transcription
- completion overlays on the deck from every firmware screen

Releasing the deck's Mic control finishes local transcription and returns a
shortened transcript to the deck. The Mac voice panel keeps the exact latest
PCM capture received from the deck and provides **Hear recording** for local
playback, even when transcription returns no speech. Send dispatches it through
the same typed-task pipeline; Retry records again, and Cancel discards it. If exactly one
non-secret free-text Codex question is pending, Send answers that request
instead. The deck can also answer a single multiple-choice request containing
up to three complete options. Larger, secret, or ambiguous requests stay in
the Mac UI.

Run the repeatable production-source checks with `./run-source-tests.sh` from
this directory. They cover protocol framing and correlation and task-state
persistence. The regular
`swift test` suite remains available when the installed Swift compiler and
Swift Testing framework are from compatible toolchain builds.

Run `./check-codex-schema.sh` after a Codex update. It fails if either the
tested CLI version or generated app-server schema differs from the audited
lock file.

Run `./run-codex-smoke.sh` for an opt-in live read-only check of app-server
initialization, streamed completion, and thread resume. It starts two harmless
turns in the current workspace and requires the local Codex CLI to be available.

Run `./run-serial-source-test.sh` to exercise protocol reception and USB-hangup
reconnect behavior through a local pseudo-terminal.

After flashing the deck, run `./run-live-deck-smoke.sh /dev/cu.usbmodemXXXX`
to verify a real firmware HELLO/PING exchange.

Run `./run-live-deck-state-smoke.sh /dev/cu.usbmodemXXXX` for an exclusive
hardware check of task states, approval/question payloads, completion
notification, voice-result rendering, and continued PING responsiveness. Quit
the companion before either live smoke because one process must own the CDC
stream.
