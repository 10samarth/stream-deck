#!/bin/zsh

set -euo pipefail

SCRIPT_DIR="${0:A:h}"
LOCK_FILE="$SCRIPT_DIR/CodexAppServerSchema.lock.json"
SCHEMA_DIR="$(mktemp -d /tmp/stream-deck-codex-schema-check.XXXXXX)"
trap 'rm -rf "$SCHEMA_DIR"' EXIT

if [[ -n "${CODEX_EXECUTABLE:-}" ]]; then
    CODEX_BIN="$CODEX_EXECUTABLE"
elif [[ -x "/Applications/ChatGPT.app/Contents/Resources/codex" ]]; then
    CODEX_BIN="/Applications/ChatGPT.app/Contents/Resources/codex"
else
    CODEX_BIN="$(command -v codex || true)"
fi

if [[ -z "$CODEX_BIN" || ! -x "$CODEX_BIN" ]]; then
    print -u2 "Could not find an executable Codex CLI."
    exit 1
fi

EXPECTED_VERSION="$(/usr/bin/jq -r '.cliVersion' "$LOCK_FILE")"
EXPECTED_HASH="$(/usr/bin/jq -r '.schemaSHA256' "$LOCK_FILE")"
ACTUAL_VERSION="$($CODEX_BIN --version 2>/dev/null | tail -n 1)"

if [[ "$ACTUAL_VERSION" != "$EXPECTED_VERSION" ]]; then
    print -u2 "Codex version changed: expected '$EXPECTED_VERSION', got '$ACTUAL_VERSION'."
    exit 1
fi

"$CODEX_BIN" app-server generate-json-schema --out "$SCHEMA_DIR" >/dev/null
SCHEMA_FILE="$SCHEMA_DIR/codex_app_server_protocol.schemas.json"
ACTUAL_HASH="$(/usr/bin/shasum -a 256 "$SCHEMA_FILE" | /usr/bin/awk '{print $1}')"

if [[ "$ACTUAL_HASH" != "$EXPECTED_HASH" ]]; then
    print -u2 "Codex app-server schema changed. Audit the generated schema before updating the lock."
    print -u2 "Expected: $EXPECTED_HASH"
    print -u2 "Actual:   $ACTUAL_HASH"
    exit 1
fi

while IFS= read -r method; do
    if ! /usr/bin/grep -Fq "\"$method\"" "$SCHEMA_FILE"; then
        print -u2 "Locked required method is missing from the schema: $method"
        exit 1
    fi
done < <(/usr/bin/jq -r '.requiredMethods[]' "$LOCK_FILE")

print "Codex app-server schema lock passed ($ACTUAL_VERSION)."
