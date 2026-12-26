#!/usr/bin/env bash
set -euo pipefail

APP_BUNDLE="${1:-}"
OUTPUT_DMG="${2:-}"
ICON_PATH="${3:-}"
VOL_NAME="${4:-FOHMedia}"
COMPANION_TGZ="${5:-}"
COMPANION_TGZ_EXPLICIT=false
if [ -n "$COMPANION_TGZ" ]; then
    COMPANION_TGZ_EXPLICIT=true
fi

if [ -z "$APP_BUNDLE" ] || [ -z "$OUTPUT_DMG" ]; then
    echo "Usage: $0 <AppBundlePath> <OutputDmgPath> [IconPath] [VolumeName] [CompanionTgzPath]"
    exit 1
fi

if [ "$COMPANION_TGZ_EXPLICIT" = true ] && [ ! -f "$COMPANION_TGZ" ]; then
    echo "Error: Companion module package not found at $COMPANION_TGZ"
    exit 1
fi

STAGING_DIR="$(mktemp -d /tmp/fohmedia_dmg_staging.XXXXXX)"
trap 'rm -rf "$STAGING_DIR"' EXIT

STAGING_APP="$STAGING_DIR/$(basename "$APP_BUNDLE")"

echo "Staging DMG contents at $STAGING_DIR..."
cp -R "$APP_BUNDLE" "$STAGING_APP"
ln -s /Applications "$STAGING_DIR/Applications"

# Auto-detect Companion .tgz inside app bundle Resources/companion if not explicitly passed
if [ -z "$COMPANION_TGZ" ]; then
    for candidate in "$APP_BUNDLE"/Contents/Resources/companion/*.tgz; do
        if [ -f "$candidate" ]; then
            COMPANION_TGZ="$candidate"
            break
        fi
    done
fi

# Bundle Companion .tgz both inside FOHMedia.app/Contents/Resources/companion/ (permanent installation)
# and in a top-level Companion/ folder on the DMG (directly selectable in browser file dialogs)
if [ -n "$COMPANION_TGZ" ] && [ -f "$COMPANION_TGZ" ]; then
    TGZ_BASENAME="$(basename "$COMPANION_TGZ")"
    echo "Bundling Bitfocus Companion module package ($TGZ_BASENAME)..."
    rm -rf "$STAGING_APP/Contents/Resources/companion"
    mkdir -p "$STAGING_APP/Contents/Resources/companion"
    cp "$COMPANION_TGZ" "$STAGING_APP/Contents/Resources/companion/$TGZ_BASENAME"
    chmod 644 "$STAGING_APP/Contents/Resources/companion/$TGZ_BASENAME"

    mkdir -p "$STAGING_DIR/Companion"
    cp "$COMPANION_TGZ" "$STAGING_DIR/Companion/$TGZ_BASENAME"
    chmod 644 "$STAGING_DIR/Companion/$TGZ_BASENAME"
fi

# Ensure PkgInfo and Bundle attribute are set on the application
echo -n "APPL????" > "$STAGING_APP/Contents/PkgInfo"
SetFile -a B "$STAGING_APP" 2>/dev/null || true

if [ -n "$ICON_PATH" ] && [ -f "$ICON_PATH" ]; then
    echo "Setting DMG volume icon and application icon from $ICON_PATH..."
    cp "$ICON_PATH" "$STAGING_DIR/.VolumeIcon.icns"
    SetFile -c icnC "$STAGING_DIR/.VolumeIcon.icns" 2>/dev/null || true
    SetFile -a C "$STAGING_DIR" 2>/dev/null || true

    # Explicitly set icon on staged .app bundle so Finder recognizes it immediately
    swift -e 'import Cocoa; NSWorkspace.shared.setIcon(NSImage(contentsOfFile: CommandLine.arguments[1]), forFile: CommandLine.arguments[2], options: [])' "$ICON_PATH" "$STAGING_APP" 2>/dev/null || true
    SetFile -a C "$STAGING_APP" 2>/dev/null || true
fi

# Clean any non-executable resource files accidentally placed in Contents/MacOS
find "$STAGING_DIR" -path "*/Contents/MacOS/*" ! -name "FOHMedia" -type f -name "*.ttf" -delete 2>/dev/null || true
find "$STAGING_DIR" -path "*/Contents/MacOS/*" ! -name "FOHMedia" -type f -name "*.png" -delete 2>/dev/null || true
find "$STAGING_DIR" -path "*/Contents/MacOS/*" ! -name "FOHMedia" -type f -name "*.json" -delete 2>/dev/null || true
find "$STAGING_DIR" -path "*/Contents/MacOS/*" ! -name "FOHMedia" -type f -name "*.yaml" -delete 2>/dev/null || true

# Ensure all files and directories in the DMG are world-readable (mktemp creates 0700 which prevents iconservicesagent from reading icons)
chmod -R ugo+rX "$STAGING_DIR"
if [ -f "$STAGING_DIR/.VolumeIcon.icns" ]; then
    chmod 644 "$STAGING_DIR/.VolumeIcon.icns"
fi

echo "Re-signing app bundle after modifications to ensure Gatekeeper does not reject it as damaged..."
xattr -cr "$STAGING_APP"
codesign --force --deep -s - "$STAGING_APP"


rm -f "$OUTPUT_DMG"
echo "Creating compressed UDZO DMG at $OUTPUT_DMG..."
hdiutil create -volname "$VOL_NAME" -srcfolder "$STAGING_DIR" -ov -format UDZO "$OUTPUT_DMG"

if [ -n "$ICON_PATH" ] && [ -f "$ICON_PATH" ]; then
    echo "Setting icon on DMG file..."
    swift -e 'import Cocoa; NSWorkspace.shared.setIcon(NSImage(contentsOfFile: CommandLine.arguments[1]), forFile: CommandLine.arguments[2], options: [])' "$ICON_PATH" "$OUTPUT_DMG" 2>/dev/null || true
fi

echo "Successfully created DMG at $OUTPUT_DMG"
