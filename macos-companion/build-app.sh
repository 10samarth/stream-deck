#!/bin/zsh

set -euo pipefail

SCRIPT_DIR="${0:A:h}"
BUILD_DIR="$SCRIPT_DIR/.build"
APP_BUNDLE="$BUILD_DIR/Stream Deck Companion.app"
CONTENTS_DIR="$APP_BUNDLE/Contents"
ICONSET_DIR="$BUILD_DIR/AppIcon.iconset"
MASTER_ICON="$BUILD_DIR/AppIcon-1024.png"
MODULE_CACHE="$BUILD_DIR/module-cache"
COMPATIBLE_SDK="/Library/Developer/CommandLineTools/SDKs/MacOSX14.5.sdk"

export CLANG_MODULE_CACHE_PATH="$MODULE_CACHE"
export SWIFTPM_MODULECACHE_OVERRIDE="$MODULE_CACHE"

# The app only uses macOS 13 APIs. Prefer the broadly compatible 14.5 SDK when
# it is installed; this also avoids compiler/SDK patch mismatches after a macOS
# update. An explicitly supplied SDKROOT always takes precedence.
if [[ -z "${SDKROOT:-}" && -d "$COMPATIBLE_SDK" ]]; then
    export SDKROOT="$COMPATIBLE_SDK"
fi

cd "$SCRIPT_DIR"
swift build -c release --disable-sandbox
BIN_DIR="$(swift build -c release --disable-sandbox --show-bin-path)"

rm -rf "$APP_BUNDLE" "$ICONSET_DIR"
mkdir -p "$CONTENTS_DIR/MacOS" "$CONTENTS_DIR/Resources" "$ICONSET_DIR"
cp "$BIN_DIR/stream-deck-companion" "$CONTENTS_DIR/MacOS/stream-deck-companion"
cp "$SCRIPT_DIR/Resources/Info.plist" "$CONTENTS_DIR/Info.plist"

swift "$SCRIPT_DIR/Scripts/generate-app-icon.swift" "$MASTER_ICON"

make_icon() {
    local pixels="$1"
    local filename="$2"
    /usr/bin/sips -z "$pixels" "$pixels" "$MASTER_ICON" --out "$ICONSET_DIR/$filename" >/dev/null
}

make_icon 16 icon_16x16.png
make_icon 32 icon_16x16@2x.png
make_icon 32 icon_32x32.png
make_icon 64 icon_32x32@2x.png
make_icon 128 icon_128x128.png
make_icon 256 icon_128x128@2x.png
make_icon 256 icon_256x256.png
make_icon 512 icon_256x256@2x.png
make_icon 512 icon_512x512.png
cp "$MASTER_ICON" "$ICONSET_DIR/icon_512x512@2x.png"

swift "$SCRIPT_DIR/Scripts/package-icns.swift" \
    "$CONTENTS_DIR/Resources/AppIcon.icns" \
    icp4 "$ICONSET_DIR/icon_16x16.png" \
    icp5 "$ICONSET_DIR/icon_32x32.png" \
    icp6 "$ICONSET_DIR/icon_32x32@2x.png" \
    ic07 "$ICONSET_DIR/icon_128x128.png" \
    ic08 "$ICONSET_DIR/icon_256x256.png" \
    ic09 "$ICONSET_DIR/icon_512x512.png" \
    ic10 "$ICONSET_DIR/icon_512x512@2x.png" \
    ic11 "$ICONSET_DIR/icon_16x16@2x.png" \
    ic12 "$ICONSET_DIR/icon_32x32@2x.png" \
    ic13 "$ICONSET_DIR/icon_128x128@2x.png" \
    ic14 "$ICONSET_DIR/icon_256x256@2x.png"
/usr/bin/codesign --force --deep --sign - "$APP_BUNDLE"

print "Built: $APP_BUNDLE"
