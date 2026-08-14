# Local Agent Harness Plan

## Outcome

Turn the ES3C28P stream deck and its macOS companion into a local-first agent
controller with these capabilities:

- capture a spoken task from the deck's onboard microphone;
- transcribe U.S. English (`en-US`) audio locally on the Mac;
- start and continue Codex tasks in a selected workspace;
- show queued, running, waiting, completed, failed, and cancelled states;
- cancel a running turn or answer questions and approvals;
- run persistent scheduled Loops;
- run bounded persistent Goals until their acceptance condition is met; and
- show completion notifications on the deck from any screen.

The ESP32 remains the fast input/display surface. The macOS companion owns
speech recognition, Codex, schedules, goal orchestration, persistence, and
security decisions.

## Confirmed feasibility

### Local speech processing

Yes. The deck can capture PCM audio using the ES8311/I2S audio path and send it
to the Mac over the existing USB connection. The Mac performs transcription.

The only supported speech locale will be U.S. English (`en-US`). The
transcriber will use Apple's Speech framework with:

- `supportsOnDeviceRecognition` checked for `en-US`; and
- `requiresOnDeviceRecognition = true` on every recognition request.

Apple documents that an unsupported recognizer may require a network
connection, so the companion must check support before enabling voice capture.
If on-device `en-US` recognition is unavailable, voice capture is disabled
with a clear error rather than silently uploading audio or changing locale.

References:

- [Apple: supportsOnDeviceRecognition](https://developer.apple.com/documentation/speech/sfspeechrecognizer/supportsondevicerecognition)
- [Apple: requiresOnDeviceRecognition](https://developer.apple.com/documentation/speech/sfspeechrecognitionrequest/requiresondevicerecognition)

### Codex integration

Use `codex app-server` over local stdio JSONL as the primary integration.
Official OpenAI documentation describes app-server as the interface for rich
clients that need conversation history, approvals, and streamed agent events.
It supports thread and turn lifecycle events, `turn/interrupt`, approval
requests, and `tool/requestUserInput`.

Do not make `codex exec --json` the main controller. It is useful for simple
non-interactive jobs and diagnostics, but app-server matches this product's
interactive requirements better.

References:

- [OpenAI Docs: Codex app-server](https://learn.chatgpt.com/docs/app-server)
- [OpenAI Docs: codex exec](https://learn.chatgpt.com/docs/developer-commands#codex-exec)

The installed Codex CLI currently exposes `codex app-server`, local stdio
transport, generated protocol schemas, thread/turn APIs, and streamed events.

### Implementation checkpoint — August 13, 2026

- Tested Codex CLI: `codex-cli 0.147.0-alpha.6.5`.
- A real read-only app-server smoke turn completed successfully in this
  repository, and a second smoke check proved that the returned thread can be
  reopened with `thread/resume` after restarting the app-server process.
- `run-codex-smoke.sh` now makes that start/stream/resume check repeatable from
  the production `CodexAppServerClient` sources.
- The observed useful sequence was `thread/started`, `turn/started`, item
  start/completion events, `item/agentMessage/delta`, and `turn/completed`.
- Additional startup, MCP, token-usage, rate-limit, and thread-status
  notifications were present and are intentionally ignored when they are not
  needed for the compact deck state.
- The macOS companion now has typed task submission, streamed status/recap,
  cancellation, approval handling, question answering, protocol-v2 framing,
  a full-duplex serial read loop, and reconnect snapshot synchronization.
- The firmware now accepts protocol-v2 task snapshots, keeps nine fixed-size
  task records, exposes an Agent deck action, and provides paged
  list/detail/cancel UI.
- The companion persists versioned task, Loop, Goal, and notification records
  with atomic replacement and restrictive local permissions. Interrupted tasks
  restore as visibly stopped rather than pretending to still run. Monotonic
  save revisions prevent a delayed older snapshot from replacing newer state.
- Structured hourly, daily, weekday, and one-shot Loops are implemented with
  deterministic execution ids, next-run persistence before dispatch, one
  collapsed missed run, overlap prevention, and pause after three failures.
- Fixed `en-US` on-device Apple Speech handling is implemented for 16 kHz,
  16-bit mono PCM. It requires on-device recognition and fails closed.
- Completed deck speech is correlated to its capture session and returned to
  the deck for explicit Send, Retry, or Cancel. Send enters the same typed-task
  pipeline; when exactly one non-secret free-text question is pending, it
  answers that correlated request instead.
- ES8311 capture is implemented with bounded I2S reads and eight fixed 20 ms
  buffers. A full queue is treated as an overrun instead of silently dropping
  capture data, and release pads the final partial chunk before USB drain. The
  Agent screen uses press-and-hold capture and sends one USB audio chunk per
  update, with a 20-second limit and overrun stop.
- Speech recognition callbacks are correlated to a monotonically increasing
  capture generation, so a cancelled Apple Speech task cannot overwrite a new
  capture session's transcript or availability state.
- A completion overlay now wakes the screen, renders above every surface,
  dismisses or opens the matching task, and redraws the owning surface.
- The onboard RGB LED remains lit for the newest unread completion. Dismiss/open
  sends a persisted acknowledgement to the companion, and an unacknowledged
  completion is resent after USB reconnect.
- Correlated approval and question payloads are implemented in both directions.
  The deck accepts up to three complete multiple-choice labels. Only short,
  unchained, allowlisted diagnostic/build commands can be accepted on the deck;
  the command must run inside the task workspace and offer a one-time Accept.
  File-change, network, extra-permission, truncated, and ambiguous approvals
  remain on the Mac.
- Bounded Goals now persist their Codex thread, resume it after restart, persist
  before every iteration, pause for people, run optional verification through a
  no-network workspace-write sandbox, and stop on success, confirmation,
  deadline, iteration cap, cancellation, or three identical verification
  failures.
- Goal verification now limits reads to the selected workspace, required system
  and toolchain paths, and temporary storage; a source regression test proves a
  sibling outside the workspace is unreadable.
- Workspace selections are canonicalized through symlinks before they are
  stored or sent to Codex, so approval and verification boundaries refer to the
  same on-disk directory.
- Goal retries use bounded exponential backoff. Restart recovery does not spend
  an extra iteration merely to rejoin an existing in-progress turn, while a
  normal retry resumes the thread and starts a new turn instead of reusing the
  preceding completed turn.
- The firmware compiles with ESP32 Arduino core 3.3.11 for the ESP32-S3 N16R8
  profile (16 MB flash, OPI PSRAM, TinyUSB). Physical microphone, touch-latency,
  reconnect, and offline transcription tests remain required.
- Account rate-limit snapshots are read from the local Codex app-server and
  refreshed from its live updates. The deck now has a Usage screen showing
  remaining percentage and reset date for the primary and secondary windows.
- The companion now mirrors active tasks from the Codex desktop app's local
  state database and rollout records. This is read-only: it brings the
  desktop app's title, running/completed state, elapsed time, and latest
  activity to the deck while keeping task controls on the desktop app. The
  monitor is intentionally isolated so a Codex storage-format change can be
  replaced without changing the companion-owned task pipeline.
- The signed release companion app builds locally. The installed Command Line
  Tools currently contain a Swift compiler and Swift Testing framework from
  incompatible patch releases, so the test sources are retained but a fresh
  `swift test` run remains blocked until the tools installation is repaired.
- Standalone checks using the production sources pass for protocol framing and
  request correlation, Loop scheduling and Goal persistence, and sandboxed Goal
  verification success, failure output, and timeout.
- `check-codex-schema.sh` regenerates the installed app-server schema and checks
  both its CLI version and SHA-256 against the audited lock.
- A pseudo-terminal source test covers framed serial reception and the
  hangup-to-searching reconnect transition; physical unplug/replug remains
  required on the deck.
- The connected board is visible over USB. Firmware uploads use the physical
  BOOT/reset sequence because macOS toggles DTR/RTS during a normal CDC open;
  leaving TinyUSB's upload-reset handshake enabled would reboot the deck during
  ordinary companion reconnects.
- USB/HID/CDC startup now occurs before display, touch, and audio peripheral
  setup, so a slow or unavailable peripheral cannot hide the control link.
- The corrected firmware image was flashed and verified. With the companion
  process stopped so it could not consume the shared CDC stream, the physical
  HELLO/PING smoke passed on the real deck. The full companion should own the
  port during normal use; the dedicated smoke is intentionally exclusive.
- A second exclusive live smoke now sends every task state plus approval,
  question, notification, and voice-result payloads, then verifies PING still
  echoes. This validates framed state delivery on the real firmware; physical
  touch and microphone behavior still require a person.
- The latest source hardening treats a full audio queue as an explicit overrun,
  reads both ES8311 I2S slots when producing mono capture, rejects stale speech
  callbacks, and updates Agent elapsed times without repainting the full TFT
  surface. The ES8311 capture path now follows the vendor ES3C28P echo demo:
  I2S port 1, GPIO6 codec-to-ESP32 input, GPIO8 ESP32-to-codec output, and
  6.144 MHz (384x) MCLK. Its ADC output is kept in the normal ADC+ADC slot
  configuration, and the Agent meter observes short raw I2S slices before USB
  chunking.
  Reflash the firmware with the documented BOOT/reset sequence before treating
  those changes as hardware-validated.

## Scope boundaries

### Included

- One connected Mac.
- Codex as the first agent.
- USB CDC for control, state, and microphone audio.
- Local transcription by default.
- A companion UI for workspace, speech, Loop, Goal, and safety configuration.
- Deck controls for status, cancel, safe approvals, multiple-choice answers,
  and voice answers.
- Persistent state across companion restarts and USB reconnects.

### Deferred

- Other agent engines.
- Remote computers and a cloud relay.
- Dollar-cost estimates derived from changing model prices.
- Full transcript rendering on the 320 x 240 display.
- Speaking responses aloud.
- Unrestricted or automatic approval bypass.

## Architecture

```text
ES3C28P firmware
  Touch + microphone + status UI + notification overlay
                         |
                         | versioned USB frames
                         v
macOS companion
  DeckLink <-> TaskOrchestrator <-> CodexAppServerClient
                   |                    |
                   |                    +-> local codex app-server
                   +-> CodexDesktopStatusMonitor (read-only local mirror)
                   |
                   +-> LocalSpeechTranscriber
                   +-> LoopScheduler
                   +-> GoalRunner
                   +-> AutomationStore
```

### Ownership rules

Firmware owns:

- audio capture and bounded buffering;
- touch gestures and hit testing;
- compact task snapshots;
- notification rendering; and
- reconnect-safe protocol sequencing.

The companion owns:

- fixed `en-US` transcription;
- Codex process lifecycle and JSON-RPC correlation;
- full task and question text;
- schedules, goals, retries, and acceptance checks;
- permissions and approval policy; and
- durable state.

The deck never stores Codex credentials, full transcripts, or repository data.

## State model

Each task has a stable local `taskId` and, after Codex starts, a `threadId` and
current `turnId`.

```text
draft
  -> transcribing
  -> queued
  -> running
  -> waitingForApproval | waitingForAnswer
  -> running
  -> completed | failed | cancelled | stoppedByLimit
```

The Mac is authoritative. The deck receives replaceable snapshots, not an
event history, so a reconnect can rebuild the screen without replaying every
event.

## USB protocol v2

The current newline protocol and 192-byte firmware line buffer are appropriate
for telemetry but not PCM audio or structured questions. Add a framed binary
protocol while retaining v1 commands during migration.

Each frame contains:

- magic and protocol version;
- message type;
- sequence number;
- payload length;
- bounded payload; and
- checksum for corruption detection and stream resynchronization.

The implemented byte layout is:

| Offset | Size | Field |
| ---: | ---: | --- |
| 0 | 2 | Magic `A5 5A` |
| 2 | 1 | Version `02` |
| 3 | 1 | Message type |
| 4 | 2 | Sequence, little-endian |
| 6 | 2 | Payload length, little-endian; maximum 1,024 bytes |
| 8 | N | Payload |
| 8 + N | 2 | CRC-16/CCITT-FALSE, little-endian |

The CRC starts at the version byte and ends at the last payload byte. It uses
polynomial `0x1021` and initial value `0xFFFF`; `123456789` produces `0x29B1`.
Decoders retain partial frames and scan forward to the next magic pair after
an invalid version, oversized length, unknown type, or bad checksum.

The first task-snapshot payload is a compact binary schema rather than JSON:
schema byte, 32-bit local task id, state byte, 32-bit elapsed seconds, three
one-byte text lengths, then bounded UTF-8 title (31 bytes), activity (63), and
recap (95). This keeps parsing deterministic and allocation-free on firmware.

Initial message types:

| Direction | Message |
| --- | --- |
| Both | `HELLO`, `PING`, `ERROR` |
| Deck -> Mac | `AUDIO_BEGIN`, `AUDIO_CHUNK`, `AUDIO_END`, `VOICE_ACTION` |
| Deck -> Mac | `TASK_CANCEL`, `QUESTION_ANSWER`, `APPROVAL_DECISION`, `NOTIFICATION_ACK` |
| Mac -> Deck | `TASK_SNAPSHOT`, `QUESTION`, `APPROVAL`, `NOTIFICATION`, `VOICE_RESULT` |
| Mac -> Deck | existing telemetry and button configuration equivalents |

Audio target for the first implementation:

- signed 16-bit mono PCM;
- 16 kHz sample rate;
- 20 ms chunks;
- bounded capture duration; and
- no blocking writes from the touch loop.

The firmware queues audio chunks from I2S DMA. USB transmission is drained in
small bounded work units from the main loop so the 1 ms touch behavior remains
intact.

An I2S queue overrun sends a session-correlated `ERROR`, cancels the matching
Mac transcription, and returns a Retry result instead of silently accepting
truncated audio.

`AUDIO_BEGIN`, `VOICE_RESULT`, and `VOICE_ACTION` carry a capture session id so
late transcription cannot be sent as a newer task or answer. Notification
acknowledgements carry the stable task id and are persisted by the companion.

## Firmware modules

### New

- `src/drivers/AudioCodec.h/.cpp`
  - configure the ES8311 without disrupting the shared I2C bus;
  - start and stop I2S capture;
  - expose bounded PCM reads; and
  - report overrun and unavailable states.
- `src/services/AgentData.h/.cpp`
  - fixed-size task snapshots, question state, and version counters.
- `src/apps/AgentApp.h/.cpp`
  - task list, task detail, voice capture, cancel, and answer surfaces.
- `src/ui/NotificationOverlay.h/.cpp`
  - draw, dismiss, expire, and restore the owning screen without a global
    animated redraw.

### Modified

- `src/config/DeckConfig.h`
  - centralize audio pins and capture constants.
- `src/services/HostLink.h/.cpp`
  - add framed full-duplex parsing and sending;
  - preserve v1 configuration/telemetry during migration.
- `src/actions/ActionIds.h` and `src/actions/ActionConfig.cpp`
  - append an Agent action without renumbering existing identifiers.
- `src/ui/DeckUI.cpp`
  - route AgentApp touches and redraws while preserving one action per physical
    tap, swipe behavior, and normal no-animation taps.
- `stream-deck.ino`
  - orchestration calls only; no feature implementation moves into the sketch.

## macOS companion modules

### CodexAppServerClient

Responsibilities:

- spawn `codex app-server --listen stdio://` using `Process`;
- perform `initialize` and `initialized` exactly once per connection;
- correlate JSON-RPC request ids;
- start, resume, and read threads;
- start and steer turns;
- stream item and turn notifications;
- send `turn/interrupt` for cancellation;
- respond to command/file approval requests; and
- respond to `tool/requestUserInput`.

At development time, generate the JSON schema from the installed CLI and save
the version used to implement the Swift decoder. Runtime decoding remains
forward compatible by ignoring unknown notification and item types.

### TaskOrchestrator

A serialized `@MainActor` controller (with actors for durable storage and Goal
verification) owns:

- task lifecycle and serialization;
- the mapping between task, thread, and turn ids;
- conversion of detailed Codex events into compact deck snapshots;
- pending approvals/questions;
- final recap selection; and
- reconnect synchronization.

The first recap is the final agent message, shortened on the Mac for the deck.
Do not add a second model call solely to generate a recap in the MVP.

### LocalSpeechTranscriber

Use one Apple on-device Speech implementation fixed to `en-US`. There is no
locale picker and no local-model fallback in the initial scope.

The transcriber receives PCM from the deck, produces partial text for the Mac
UI, and emits only the final confirmed text to TaskOrchestrator. Retain the
latest bounded PCM capture locally and provide a Mac-only playback control so
audio can be verified independently of recognition.

Add `NSSpeechRecognitionUsageDescription` to the app bundle before requesting
authorization. `NSMicrophoneUsageDescription` is needed only if a later option
captures from the Mac's own microphone; audio arriving from the deck does not
use the Mac microphone device.

### AutomationStore

Store small, versioned JSON documents under the app's Application Support
directory using a single-writer actor and atomic replacement.

Persist:

- task metadata and Codex thread ids;
- Loop definitions, last run, next run, and missed-run policy;
- Goal definition, acceptance rule, iteration count, and limit state;
- workspace bookmarks/paths; and
- notification acknowledgement state.

Use restrictive local file permissions. Keep authentication in Codex's own
credential store and any companion-owned secrets in Keychain.

### LoopScheduler

The first release uses structured schedules configured in the companion:

- hourly interval;
- daily time;
- selected weekdays and time; or
- one-shot date and time.

Voice-created schedules are added after the structured scheduler is reliable.
The deck or companion must show the parsed schedule and require confirmation
before saving it.

Rules:

- each scheduled occurrence gets a deterministic execution id;
- never run the same occurrence twice;
- after Mac sleep, run one missed occurrence by default, not every missed tick;
- do not overlap runs of the same Loop unless explicitly enabled;
- persist `nextRun` before starting the task; and
- pause a Loop after repeated failures and notify the user.

### GoalRunner

A Goal is not an unrestricted infinite prompt. It contains:

- objective;
- workspace;
- Codex thread id;
- optional verification command;
- maximum iterations;
- wall-clock deadline;
- approval policy; and
- failure/backoff state.

Execution cycle:

1. Start or resume the Goal's Codex thread.
2. Run one turn with the objective and latest verification result.
3. If human input or approval is needed, persist and wait.
4. If a verification command exists, run it under the configured sandbox.
5. Complete on verification exit code zero.
6. Otherwise continue only when iteration and time limits permit.
7. Stop and notify on success, cancellation, required input, repeated failure,
   or a reached limit.

Goals without a machine-checkable verification command require user
confirmation before being marked complete.

## Deck interaction design

### Agent screen

Show up to three compact rows at once:

- state icon and task name;
- elapsed time;
- current activity; and
- completion/failure marker.

Tap a row for details. Swipe horizontally between task pages. Swipe down to
return to the deck, matching the dashboard pattern.

### Voice capture

- Enter AgentApp from a configurable deck button.
- Double-tap or press-and-hold the capture region to start recording.
- Show an input-level indicator and hard duration limit.
- Tap Stop or use silence detection to finish.
- Display the transcript on the Mac and a shortened confirmation on the deck.
- Allow Send, Retry, or Cancel.

Voice gestures are scoped to AgentApp so existing deck taps keep their current
single-trigger behavior.

### Cancel and questions

- Running task: `Cancel` maps to `turn/interrupt`.
- Multiple-choice question: show up to three complete options; longer or larger
  requests remain on the Mac so the small screen never hides answer context.
- Free-text question: answer through another voice capture or the Mac UI.
- Approval: deck offers Accept Once, Decline, and Cancel.

Do not offer Accept for Session on the small deck screen. Full commands,
filesystem roots, and network destinations remain visible in the companion;
the deck shows a safe summary and directs the user to the Mac when details do
not fit.

### Completion notification

The companion sends a `NOTIFICATION` frame containing task id, outcome, title,
and bounded recap.

The firmware:

- shows a high-contrast overlay from any screen;
- uses the RGB LED as an optional persistent unread indicator;
- dismisses on tap or timeout;
- opens AgentApp details when selected; and
- restores the underlying surface directly without a whole-screen animation.

An external speaker can add a tone later, but it is not required for screen
completion notification.

## Safety policy

- Default Codex filesystem policy: workspace-write.
- Never use `dangerously-bypass-approvals-and-sandbox`.
- Destructive, network-expanding, permission-changing, and out-of-workspace
  actions require an explicit decision.
- The deck can approve only a single request, never a blanket future class.
- Loops and Goals pause instead of inventing answers to approval or user-input
  requests.
- Each Goal has iteration and wall-clock limits before its first run.
- Repository paths are allowlisted in the companion.
- Audio is deleted after transcription unless the user enables diagnostics.
- Full prompts and results are not sent to or persisted on the ESP32.

## Known risks and mitigations

| Risk | Mitigation |
| --- | --- |
| App-server protocol changes with Codex updates | Record the tested CLI version, generate its schema, decode unknown events safely, and fail with an upgrade message instead of guessing |
| USB audio causes UI lag | Measure in Phase 0, use I2S DMA and bounded non-blocking USB work, and stop capture on overrun |
| On-device Apple `en-US` recognition is unavailable | Check support before recording, disable voice capture, and keep typed task submission available |
| The companion is not running at a scheduled time | Keep the app alive after closing its window, support launch at login, and apply the documented missed-run policy |
| A small screen hides important approval context | Allow only one-time low-ambiguity decisions on deck and require the Mac UI for incomplete or high-risk context |
| A Goal loops without meaningful progress | Require iteration/deadline limits, detect repeated identical failures, back off, and stop with a visible reason |

## Delivery phases

### Phase 0: protocol and hardware spikes

Work:

- generate and inspect the installed app-server JSON schema;
- run a harmless read-only Codex turn and record the actual event sequence;
- prove start, completion, interrupt, approval, and user-input handling;
- capture ten seconds of PCM from the onboard microphone;
- prove sustained USB transfer without touch lag; and
- verify Apple on-device recognition for fixed `en-US`.

Exit criteria:

- no architectural unknown remains for Codex events, microphone capture, or
  local transcription;
- measured audio framing and buffer sizes are documented.

### Phase 1: full-duplex deck protocol

Work:

- implement protocol v2 framing on firmware and Swift;
- add capability negotiation and v1 fallback;
- add companion read loop and reconnect tests; and
- keep existing telemetry and deck configuration working.

Exit criteria:

- repeated unplug/replug cycles recover automatically;
- malformed or truncated frames do not corrupt later messages;
- touch polling and current dashboards remain responsive.

### Phase 2: typed Codex vertical slice

Work:

- implement CodexAppServerClient and TaskOrchestrator;
- add workspace selection and typed task submission in the companion;
- add AgentData and AgentApp; and
- stream status and final recap to the deck.

Exit criteria:

- a typed task reaches Codex in the selected repository;
- the deck shows queued -> running -> completed/failed;
- a reconnect restores the authoritative state.

### Phase 3: cancel, approvals, and answers

Work:

- implement `turn/interrupt`;
- implement approval request correlation and safe summaries;
- implement multiple-choice deck answers; and
- implement free-text answers in the companion.

Exit criteria:

- cancel reliably ends the correct turn;
- stale answers cannot resolve a newer request;
- declined actions complete visibly instead of leaving a spinner.

### Phase 4: local voice task capture

Work:

- implement AudioCodec and firmware capture UI;
- stream PCM to LocalSpeechTranscriber;
- retain and replay the latest received recording locally;
- add partial/final transcript states;
- add Send, Retry, and Cancel; and
- add voice responses to pending questions.

Exit criteria:

- audio remains on the deck and Mac;
- unavailable on-device `en-US` recognition disables voice rather than using
  cloud transcription;
- a spoken task reaches the same typed-task pipeline;
- no missed touches or repeated actions occur while recording/transferring.

### Phase 5: persistent Loops

Work:

- implement AutomationStore and LoopScheduler;
- add Loop editor, enable/disable, and next-run display;
- add launch-at-login recovery and sleep/wake behavior; and
- show Loop runs in AgentApp like ordinary tasks.

Exit criteria:

- schedules survive app restart and deck disconnect;
- an occurrence runs at most once;
- missed and overlapping runs follow the documented policy.

### Phase 6: bounded persistent Goals

Work:

- implement GoalRunner;
- add verification commands and limit configuration;
- resume Goal threads after app restart;
- pause on human input; and
- expose progress and stop reason on Mac and deck.

Exit criteria:

- a test-driven Goal stops when its verification command passes;
- failure, iteration limit, deadline, approval, and cancellation each stop or
  pause deterministically;
- no Goal can run without configured bounds.

### Phase 7: completion notifications and hardening

Work:

- add NotificationOverlay and unread state;
- add RGB indication and optional external-speaker tone;
- add protocol fuzz tests, persistence recovery tests, and long-run soak tests;
- compile firmware with the configured board profile; and
- complete physical hardware verification.

Exit criteria:

- completion appears from every firmware surface;
- dismiss/open behavior restores the correct screen;
- all existing actions, dashboards, settings, swipes, and touch invariants pass.

## Validation matrix

| Area | Required validation |
| --- | --- |
| Firmware build | Exact ESP32-S3 N16R8 board settings; investigate warnings |
| Touch | All hit regions, page wrapping, swipe direction, one action per tap |
| Audio | Silence, normal speech, clipping, overrun, maximum duration |
| USB | Partial frames, reconnect, reset, audio plus telemetry load |
| Speech | `en-US` works offline; unavailable on-device recognition fails closed |
| Codex | Start, resume, stream, interrupt, approval, question, failure |
| Loop | restart, sleep/wake, duplicate prevention, overlap prevention |
| Goal | pass, fail, limit, cancel, input required, verification timeout |
| Notification | every screen, timeout, tap dismiss, tap open, reconnect |
| Regression | all 16 actions, Pomodoro, settings, dashboard, flicker behavior |

## Physical handoff checklist

After the latest firmware upload, complete these checks on the connected deck:

1. Open the signed companion and grant macOS Speech Recognition permission when
   prompted. Confirm the Agent Harness card reports the local `en-US` recognizer
   as ready; it must not offer a cloud fallback.
2. Open Agent on the deck, hold Mic, speak a short English task, release, and
   confirm the transcript appears. Exercise Send, Retry, and Cancel, then run
   one typed task to compare the same status path.
3. Tap every Agent list/detail control, approval/question option, notification
   dismiss/open region, and the existing dashboard, settings, Pomodoro, page,
   and swipe controls. Confirm one action per physical touch.
4. Unplug and reconnect the deck during idle and during a visible task state.
   Confirm the companion returns to connected and the deck receives its latest
   task snapshot and unread notification state.

## Recommended first implementation slice

Implement Phases 0 through 2 before microphone or scheduling work. That creates
one reliable typed path through the complete architecture:

```text
Companion task -> Codex app-server -> streamed state -> deck -> final recap
```

Voice, questions, Loops, and Goals then reuse this path instead of introducing
separate execution systems.
