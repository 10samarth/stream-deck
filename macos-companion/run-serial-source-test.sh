#!/bin/zsh

set -euo pipefail

SCRIPT_DIR="${0:A:h}"
BUILD_DIR="$(mktemp -d /tmp/stream-deck-serial-test.XXXXXX)"
trap 'rm -rf "$BUILD_DIR"' EXIT

COMPATIBLE_SDK="/Library/Developer/CommandLineTools/SDKs/MacOSX14.5.sdk"
if [[ -z "${SDKROOT:-}" && -d "$COMPATIBLE_SDK" ]]; then
    export SDKROOT="$COMPATIBLE_SDK"
fi
export CLANG_MODULE_CACHE_PATH="$BUILD_DIR/module-cache"

swiftc -parse-as-library \
    "$SCRIPT_DIR/Sources/StreamDeckCompanion/CodexProtocol.swift" \
    "$SCRIPT_DIR/Sources/StreamDeckCompanion/DeckProtocol.swift" \
    "$SCRIPT_DIR/Sources/StreamDeckCompanion/SerialDeckLink.swift" \
    "$SCRIPT_DIR/SourceTests/SerialDeckLinkSourceTests.swift" \
    -o "$BUILD_DIR/serial-link-tests"
"$BUILD_DIR/serial-link-tests"
