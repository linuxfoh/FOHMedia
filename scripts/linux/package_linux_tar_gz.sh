#!/usr/bin/env bash
set -euo pipefail

EXE_PATH="${1:-}"
OUTPUT_TAR="${2:-}"
SOURCE_DIR="${3:-}"
QMAKE_PATH="${4:-}"

if [ -z "$EXE_PATH" ] || [ -z "$OUTPUT_TAR" ] || [ -z "$SOURCE_DIR" ]; then
    echo "Usage: $0 <ExecutablePath> <OutputTarGzPath> <SourceDir> [QMakePath]"
    exit 1
fi

STAGING_DIR="$(mktemp -d /tmp/fohmedia_linux_staging.XXXXXX)"
trap 'rm -rf "$STAGING_DIR"' EXIT

APP_DIR="$STAGING_DIR/FOHMedia-Linux"
mkdir -p "$APP_DIR/usr/bin"
mkdir -p "$APP_DIR/usr/share/applications"
mkdir -p "$APP_DIR/usr/share/icons/hicolor/192x192/apps"

echo "Staging AppDir contents at $APP_DIR..."

# Copy executable
cp "$EXE_PATH" "$APP_DIR/usr/bin/FOHMedia"

# Copy resources required next to the binary
cp "${SOURCE_DIR}/Media/logo0.png" "$APP_DIR/usr/bin/" 2>/dev/null || true
cp "${SOURCE_DIR}/Media/BebasNeue-Regular.ttf" "$APP_DIR/usr/bin/" 2>/dev/null || true

# Use 192x192 icon to comply with linuxdeploy icon size validation
mkdir -p "$APP_DIR/usr/share/icons/hicolor/192x192/apps"
cp "${SOURCE_DIR}/Media/logo0_192.png" "$APP_DIR/usr/share/icons/hicolor/192x192/apps/FOHMedia.png" 2>/dev/null || true

# Copy desktop file
if [ -f "${EXE_PATH%/*}/FOHMedia.desktop" ]; then
    cp "${EXE_PATH%/*}/FOHMedia.desktop" "$APP_DIR/usr/share/applications/" 2>/dev/null || true
else
    cp "${SOURCE_DIR}/FOHMedia.desktop" "$APP_DIR/usr/share/applications/" 2>/dev/null || true
fi

LINUXDEPLOY_URL="https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage"
LINUXDEPLOY_QT_URL="https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage"

LINUXDEPLOY_BIN="$STAGING_DIR/linuxdeploy-x86_64.AppImage"
LINUXDEPLOY_QT_BIN="$STAGING_DIR/linuxdeploy-plugin-qt-x86_64.AppImage"

echo "Downloading linuxdeploy and qt plugin..."
wget -q -c -O "$LINUXDEPLOY_BIN" "$LINUXDEPLOY_URL"
wget -q -c -O "$LINUXDEPLOY_QT_BIN" "$LINUXDEPLOY_QT_URL"
chmod a+x "$LINUXDEPLOY_BIN" "$LINUXDEPLOY_QT_BIN"

echo "Extracting linuxdeploy tools to avoid FUSE issues..."
cd "$STAGING_DIR"
"$LINUXDEPLOY_BIN" --appimage-extract >/dev/null
mv squashfs-root linuxdeploy-ext
"$LINUXDEPLOY_QT_BIN" --appimage-extract >/dev/null
mv squashfs-root linuxdeploy-plugin-qt-ext
cd - >/dev/null

export PATH="$STAGING_DIR/linuxdeploy-ext/usr/bin:$STAGING_DIR/linuxdeploy-plugin-qt-ext/usr/bin:$PATH"

echo "Running linuxdeploy..."
REAL_QMAKE="${QMAKE_PATH:-$(command -v qmake6 || command -v qmake || true)}"
if [ -n "$REAL_QMAKE" ] && [ -x "$REAL_QMAKE" ]; then
    QT_PLUGINS_DIR="$("$REAL_QMAKE" -query QT_INSTALL_PLUGINS)"
    QT_LIBS_DIR="$("$REAL_QMAKE" -query QT_INSTALL_LIBS)"

    # Qt 6.x official Linux binaries link optional imageformats plugins (e.g. libqtiff.so -> libtiff.so.5)
    # against older distro SONAMEs absent on Ubuntu 24.04+/26.04 (libtiff.so.6). Shadow QT_INSTALL_PLUGINS
    # inside staging and omit any optional imageformats plugin whose host dependencies are missing.
    if [ -d "$QT_PLUGINS_DIR/imageformats" ]; then
        SHADOW_PLUGINS_DIR="$STAGING_DIR/qt_plugins"
        mkdir -p "$SHADOW_PLUGINS_DIR/imageformats"
        for entry in "$QT_PLUGINS_DIR"/*; do
            base="$(basename "$entry")"
            if [ "$base" != "imageformats" ]; then
                ln -s "$entry" "$SHADOW_PLUGINS_DIR/$base"
            fi
        done
        for plugin in "$QT_PLUGINS_DIR/imageformats"/*.so; do
            [ -e "$plugin" ] || continue
            missing_deps="$(LD_LIBRARY_PATH="${QT_LIBS_DIR}:${LD_LIBRARY_PATH:-}" ldd "$plugin" 2>/dev/null | grep '=> not found' || true)"
            if [ -n "$missing_deps" ]; then
                echo "Skipping optional Qt imageformat plugin $(basename "$plugin") due to missing host dependency:"
                echo "$missing_deps"
            else
                cp -a "$plugin" "$SHADOW_PLUGINS_DIR/imageformats/"
            fi
        done

        QMAKE_WRAPPER="$STAGING_DIR/qmake-wrapper.sh"
        cat > "$QMAKE_WRAPPER" <<EOF
#!/usr/bin/env bash
if [ "\${1:-}" = "-query" ] && [ "\${2:-}" = "QT_INSTALL_PLUGINS" ]; then
    echo "$SHADOW_PLUGINS_DIR"
elif [ "\${1:-}" = "-query" ] && [ \$# -eq 1 ]; then
    "$REAL_QMAKE" -query | sed "s|^QT_INSTALL_PLUGINS:.*|QT_INSTALL_PLUGINS:$SHADOW_PLUGINS_DIR|"
else
    exec "$REAL_QMAKE" "\$@"
fi
EOF
        chmod +x "$QMAKE_WRAPPER"
        export QMAKE="$QMAKE_WRAPPER"
    else
        export QMAKE="$REAL_QMAKE"
    fi
fi

# Include multimedia, qml, and svg (for inline SVG images in QML) explicitly
export EXTRA_QT_MODULES="multimedia;qml;svg"
export QML_SOURCES_PATHS="${SOURCE_DIR}/qml"

linuxdeploy --appdir "$APP_DIR" \
    -e "$APP_DIR/usr/bin/FOHMedia" \
    -d "$APP_DIR/usr/share/applications/FOHMedia.desktop" \
    -i "$APP_DIR/usr/share/icons/hicolor/192x192/apps/FOHMedia.png" \
    --plugin qt

echo "Creating compressed tar.gz at $OUTPUT_TAR..."
rm -f "$OUTPUT_TAR"
tar -czf "$OUTPUT_TAR" -C "$STAGING_DIR" FOHMedia-Linux

echo "Successfully created tar.gz at $OUTPUT_TAR"
