#!/bin/zsh

set -euo pipefail

SCRIPT_DIR="${0:A:h}"
BUILD_DIR="$(mktemp -d /tmp/stream-deck-source-tests.XXXXXX)"
trap 'rm -rf "$BUILD_DIR"' EXIT

COMPATIBLE_SDK="/Library/Developer/CommandLineTools/SDKs/MacOSX14.5.sdk"
if [[ -z "${SDKROOT:-}" && -d "$COMPATIBLE_SDK" ]]; then
    export SDKROOT="$COMPATIBLE_SDK"
fi
export CLANG_MODULE_CACHE_PATH="$BUILD_DIR/module-cache"

swiftc -parse-as-library \
    "$SCRIPT_DIR/Sources/StreamDeckCompanion/CodexProtocol.swift" \
    "$SCRIPT_DIR/Sources/StreamDeckCompanion/DeckProtocol.swift" \
    "$SCRIPT_DIR/SourceTests/ProtocolSourceTests.swift" \
    -o "$BUILD_DIR/protocol-tests"
"$BUILD_DIR/protocol-tests"

swiftc -parse-as-library \
    "$SCRIPT_DIR/Sources/StreamDeckCompanion/AutomationModels.swift" \
    "$SCRIPT_DIR/Sources/StreamDeckCompanion/AutomationStore.swift" \
    "$SCRIPT_DIR/Sources/StreamDeckCompanion/LoopScheduleCalculator.swift" \
    "$SCRIPT_DIR/SourceTests/AutomationSourceTests.swift" \
    -o "$BUILD_DIR/automation-tests"
"$BUILD_DIR/automation-tests"

swiftc -parse-as-library \
    "$SCRIPT_DIR/Sources/StreamDeckCompanion/GoalVerifier.swift" \
    "$SCRIPT_DIR/SourceTests/GoalVerifierSourceTests.swift" \
    -o "$BUILD_DIR/goal-verifier-tests"
"$BUILD_DIR/goal-verifier-tests"
