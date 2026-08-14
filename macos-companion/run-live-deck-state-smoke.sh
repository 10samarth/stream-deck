#!/bin/zsh

set -euo pipefail

SCRIPT_DIR="${0:A:h}"
PORT_PATH="${1:-/dev/cu.usbmodem1101}"
BUILD_DIR="$(mktemp -d /tmp/stream-deck-live-deck-state.XXXXXX)"
trap 'rm -rf "$BUILD_DIR"' EXIT

if command -v lsof >/dev/null 2>&1 && lsof -t "$PORT_PATH" >/dev/null 2>&1; then
    print -u2 "USB CDC port is already open: $PORT_PATH"
    print -u2 "Quit Stream Deck Companion before running the exclusive live smoke."
    exit 2
fi

COMPATIBLE_SDK="/Library/Developer/CommandLineTools/SDKs/MacOSX14.5.sdk"
if [[ -z "${SDKROOT:-}" && -d "$COMPATIBLE_SDK" ]]; then
    export SDKROOT="$COMPATIBLE_SDK"
fi
export CLANG_MODULE_CACHE_PATH="$BUILD_DIR/module-cache"

swiftc -parse-as-library \
    "$SCRIPT_DIR/Sources/StreamDeckCompanion/CodexProtocol.swift" \
    "$SCRIPT_DIR/Sources/StreamDeckCompanion/DeckProtocol.swift" \
    "$SCRIPT_DIR/Sources/StreamDeckCompanion/SerialDeckLink.swift" \
    "$SCRIPT_DIR/SourceTests/LiveDeckStateSmoke.swift" \
    -o "$BUILD_DIR/live-deck-state-smoke"
"$BUILD_DIR/live-deck-state-smoke" "$PORT_PATH"
