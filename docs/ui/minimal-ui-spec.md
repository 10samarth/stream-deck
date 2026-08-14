# Implement Minimal UI for ES3C28P Agent Controller

## Goal

Redesign the ES3C28P stream deck UI and corresponding macOS companion UI for a local-first agent controller.

The ES3C28P has a **320 × 240 rectangular landscape display**.

The deck UI must be extremely minimal and optimized for a physically small 2.8-inch screen. Do not design it like a miniature desktop dashboard.

The visual direction is:

* black/dark background;
* generous empty space;
* large, highly legible status text;
* one primary accent color per state;
* one primary action per screen whenever possible;
* minimal secondary text;
* subtle rounded controls;
* simple geometric/vector icons;
* no decorative clutter;
* no emojis anywhere.

The user should be able to understand the current state in roughly one glance.

---

# Product Capabilities

The overall system supports:

* capturing a spoken task from the ES3C28P onboard microphone;
* sending audio to the Mac;
* transcribing U.S. English (`en-US`) locally on the Mac;
* starting a Codex task in a selected workspace;
* continuing an existing Codex task;
* task states:

  * queued
  * running
  * waiting
  * completed
  * failed
  * cancelled
* cancelling the current Codex turn;
* cancelling the entire task;
* responding to Codex questions;
* responding to command/tool approvals;
* persistent scheduled Loops;
* bounded persistent Goals that continue until their acceptance condition is satisfied;
* completion notifications that can appear regardless of which deck screen is currently open.

Do not try to display all of these capabilities on one screen.

---

# Core UX Principle

The Mac handles complexity.

The ES3C28P acts as a:

**glanceable status display + physical agent controller**

Every deck screen should answer only:

1. What is happening?
2. Is anything required from me?
3. What is the most important action I can take?

Avoid tables, dashboards, dense cards, long metadata lists, and desktop-style navigation.

---

# ES3C28P Layout

Target resolution:

**320 × 240 landscape**

Use three conceptual regions.

### Top

Approximately 10–15% of the display.

Show only small contextual information such as:

`TASK #1294                         02:14`

or:

`VOICE                              00:07`

or:

`GOAL                              ACTIVE`

Typography here should be small and subdued.

---

### Center

Approximately 65–70% of the display.

This is the primary visual area.

Examples:

`Running`

`Listening`

`Transcribing`

`Waiting`

`Done`

`Failed`

Use large typography with significant whitespace.

A short secondary line may appear beneath it, for example:

`Improving API latency`

Never place several paragraphs or multiple metrics here.

---

### Bottom

Approximately 15–20%.

Show only actions relevant to the current state.

Prefer one action.

Use two actions only when the user genuinely needs a binary choice, such as:

`Reject    Approve`

Do not permanently display navigation controls while a task is active.

---

# Visual System

Base background:

Near-black or true black.

Primary text:

Near-white.

Secondary text:

Muted gray.

Suggested state accents:

* Ready / Running / Completed: green
* Listening: green
* Transcribing / Question: blue
* Queued / Waiting / Approval: amber/yellow
* Failed / destructive actions: red
* Loops / automation: purple or blue
* Cancelled: neutral gray

Accent colors should be restrained.

Do not create colorful dashboard-style screens.

---

# Icons

Do not use emoji characters.

Examples of forbidden UI:

* microphone emoji
* checkmark emoji
* warning emoji
* sparkle emoji

Instead use:

* primitive-drawn microphone icon;
* primitive checkmark;
* simple exclamation symbol/icon;
* waveform lines;
* progress bars/rings;
* circular-arrow loop icon;
* simple target/goal icon;
* small geometric notification animation.

If this firmware uses Adafruit_GFX or similar embedded drawing APIs, prefer icons drawn using primitives or small monochrome bitmap assets.

Do not depend on emoji fonts.

---

# Required Deck Screens

## 1. Home / Ready

Top:

`AGENT                             READY`

Center:

Minimal microphone icon.

Primary text:

`Speak a task`

Optional secondary text:

`Tap to start`

Bottom:

Three understated navigation items:

`Tasks      Loops      Goals`

The microphone interaction should visually dominate the screen.

---

## 2. Listening

Top:

`VOICE                              00:07`

Center:

`Listening`

Display a simple animated waveform.

Secondary:

`Speak naturally`

Bottom:

Single destructive action:

`Stop`

Avoid additional buttons unless technically necessary.

---

## 3. Local Transcription

Top:

`LOCAL                              en-US`

Center:

`Transcribing`

Use three animated dots or a minimal waveform/loading indicator.

Secondary:

`Processing on your Mac`

No actions are necessary unless cancellation is important.

---

## 4. Task Preview

Top:

`NEW TASK                      agent-app`

Center:

Display the transcribed task.

Example:

`Add dark mode and remember the user's preference.`

The task text should get the majority of the available space.

Bottom:

`Workspace                       Start`

The selected workspace can also be shown subtly in the top bar rather than using a separate card.

---

## 5. Queued

Top:

`TASK #1294                     agent-app`

Center:

`Queued`

Secondary:

`Position 3`

Bottom:

`Cancel`

Nothing else.

---

## 6. Running

Top:

`TASK #1294                       02:14`

Center:

Small:

`Turn 3`

Large:

`Running`

Secondary:

`Improving API latency`

Optionally show an extremely minimal animated activity indicator.

Bottom:

`Cancel`

Tapping Cancel may open a secondary confirmation allowing the user to choose between cancelling the current turn and the whole task if both concepts are supported.

Do not put three permanent action buttons on the running screen.

---

## 7. Waiting for Approval

Top:

`TASK #1294                     WAITING`

Center:

Small accent text:

`Approval required`

Then display only the critical requested operation.

Example:

`Allow Codex to run`

`npm run build`

Bottom:

`Reject                  Approve`

This is one of the few screens where two equally prominent actions are appropriate.

---

## 8. Codex Question

Top:

`CODEX                         QUESTION`

Center:

Display the question.

Example:

`Which theme should be the default?`

Bottom:

If there are short predefined answers:

`Light                         Dark`

If the answer requires arbitrary text, provide a `Reply` action that enters the voice-response workflow.

Do not cram long possible answers onto the display.

---

## 9. Completed

Top:

`TASK #1294                       2m 34s`

Center:

Simple primitive checkmark.

Large:

`Done`

Secondary:

`All checks passed`

Bottom:

`View`

Allow the user to return naturally after a timeout or dismiss action.

---

## 10. Failed

Top:

`TASK #1293                       TURN 3`

Center:

Simple failure icon.

Large:

`Failed`

Secondary:

Show one concise reason.

Example:

`Build failed`

Bottom:

`Logs                         Retry`

Avoid dumping console output on the deck.

Detailed logs belong on the Mac.

---

## 11. Cancelled

Top:

Task identifier.

Center:

`Cancelled`

Secondary:

`Cancelled by you`

Bottom:

`Dismiss`

Use neutral gray rather than alarming red.

---

## 12. Loop

Top:

`LOOP                            ACTIVE`

Center:

Simple circular-loop icon.

Name:

`Daily Digest`

Secondary:

`Tomorrow · 9:00 AM`

Bottom:

Primary:

`Run now`

A secondary `Pause` action can be available if space permits.

The main Loops list should remain simple and show only loop name, next run, and enabled state.

---

## 13. Goal

Top:

`GOAL                            ACTIVE`

Center:

`Dark Mode Rollout`

Display one thin progress bar.

Secondary:

`3 / 5 acceptance checks`

Bottom:

`Details`

Do not show the entire acceptance checklist on the main goal screen.

The Goal continues persistently until its acceptance criteria are satisfied or the user stops it.

---

# Global Completion Notification

A task completion notification must be able to appear from any deck screen.

Do not navigate the user away from what they are currently doing.

Implement it as a temporary lightweight overlay/toast.

Suggested presentation:

small geometric completion animation

`Task completed`

`api-latency`

Actions:

`Dismiss                          View`

It should automatically disappear after a reasonable period if ignored.

Only high-value events should interrupt the user:

* task completed;
* task failed;
* approval required;
* question requires user input;
* Goal completed.

Routine status changes should not generate intrusive overlays.

---

# Navigation

Do not show a persistent navigation bar on every screen.

Home may expose:

`Tasks | Loops | Goals`

Once inside a running workflow, prioritize the workflow.

Use simple gestures/touch regions/back navigation appropriate to the existing project architecture.

Keep the hierarchy shallow.

---

# Task List

If a task list is required, keep each row extremely compact.

Example:

`api-latency             Running`

`db-migration            Waiting`

`refactor-auth              Done`

Do not display columns for workspace, turn count, elapsed time, updated time, model, etc. simultaneously.

Those details belong in task detail or the Mac companion.

---

# Mac Companion App

The macOS application can contain more information than the deck, but should use the same restrained design language.

Suggested navigation:

* Tasks
* Loops
* Goals
* Workspaces
* Settings

The Mac application is responsible for:

* detailed task output;
* transcripts;
* logs;
* file changes;
* workspace management;
* Codex conversation history;
* creating/editing Loops;
* defining Goal acceptance criteria;
* detailed configuration.

The deck should not duplicate all of this.

---

# Implementation Requirements

Before modifying code:

1. Inspect the existing repository architecture.
2. Identify the existing deck screen/rendering system.
3. Identify how touch/buttons are currently handled.
4. Identify existing state models for tasks, Loops and Goals.
5. Reuse the existing architecture instead of replacing it unnecessarily.
6. Preserve existing functionality unless a UI change requires modification.
7. Avoid adding heavyweight libraries to the ESP32 firmware.
8. Optimize redraws to avoid visible flicker on the ILI9341 display.
9. Redraw only changed UI regions where practical.
10. Keep the implementation memory-conscious for ESP32-S3.
11. Prefer simple primitives over large image assets.
12. Avoid animations that require full-screen redraws.

---

# Visual Reference

I will provide screenshots/mockups alongside this prompt.

Treat them as **visual direction**, not literal layouts.

Important:

The original inspiration may include circular/watch-style interfaces.

Do NOT reproduce a circular screen.

Our hardware display is:

**320 × 240 rectangular landscape**

Translate the visual principles—dark background, whitespace, typography, restrained color, minimal controls—to the rectangular ES3C28P display.

---

# Acceptance Criteria

The implementation is successful when:

* every ES3C28P view fits cleanly within 320 × 240;
* text is readable on a physical 2.8-inch screen;
* there are no emojis anywhere in the deck UI;
* no screen feels like a desktop dashboard compressed onto the device;
* the current agent state is understandable within roughly one glance;
* each screen emphasizes one primary action;
* approvals and questions are easy to respond to;
* running tasks can be cancelled;
* Loops can be inspected and controlled;
* Goals clearly communicate progress toward acceptance;
* completion notifications work from any screen;
* UI transitions do not cause excessive flicker;
* the Mac companion contains detailed information rather than forcing it onto the deck.

Before implementing, briefly describe the proposed screen/state architecture and which existing files you intend to modify.

Then implement the changes and run the relevant build/tests.
