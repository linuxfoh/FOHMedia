#!/usr/bin/env bash
set -euo pipefail

EXE_PATH="${1:-}"
OUTPUT_TAR="${2:-}"
SOURCE_DIR="${3:-}"
QMAKE_PATH="${4:-}"
COMPANION_TGZ="${5:-}"
COMPANION_TGZ_EXPLICIT=false
if [ -n "$COMPANION_TGZ" ]; then
    COMPANION_TGZ_EXPLICIT=true
fi

if [ -z "$EXE_PATH" ] || [ -z "$OUTPUT_TAR" ] || [ -z "$SOURCE_DIR" ]; then
    echo "Usage: $0 <ExecutablePath> <OutputTarGzPath> <SourceDir> [QMakePath] [CompanionTgzPath]"
    exit 1
fi

if [ "$COMPANION_TGZ_EXPLICIT" = true ] && [ ! -f "$COMPANION_TGZ" ]; then
    echo "Error: Companion module package not found at $COMPANION_TGZ"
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

    # Qt 6.x official Linux binaries link some optional plugins (e.g. imageformats/libqtiff.so -> libtiff.so.5,
    # or multimedia/libgstreamermediaplugin.so when GStreamer isn't installed on minimal CI hosts) against
    # libraries absent on the host. Shadow QT_INSTALL_PLUGINS inside staging and omit any optional plugin
    # in imageformats/ or multimedia/ whose host dependencies are missing.
    FILTERED_PLUGIN_DIRS=()
    for subdir in imageformats multimedia; do
        if [ -d "$QT_PLUGINS_DIR/$subdir" ]; then
            FILTERED_PLUGIN_DIRS+=("$subdir")
        fi
    done

    if [ ${#FILTERED_PLUGIN_DIRS[@]} -gt 0 ]; then
        SHADOW_PLUGINS_DIR="$STAGING_DIR/qt_plugins"
        mkdir -p "$SHADOW_PLUGINS_DIR"
        for entry in "$QT_PLUGINS_DIR"/*; do
            base="$(basename "$entry")"
            skip_link=false
            for subdir in "${FILTERED_PLUGIN_DIRS[@]}"; do
                if [ "$base" = "$subdir" ]; then
                    skip_link=true
                    break
                fi
            done
            if [ "$skip_link" = false ]; then
                ln -s "$entry" "$SHADOW_PLUGINS_DIR/$base"
            fi
        done
        for subdir in "${FILTERED_PLUGIN_DIRS[@]}"; do
            mkdir -p "$SHADOW_PLUGINS_DIR/$subdir"
            for plugin in "$QT_PLUGINS_DIR/$subdir"/*.so; do
                [ -e "$plugin" ] || continue
                missing_deps="$(LD_LIBRARY_PATH="${QT_LIBS_DIR}:${LD_LIBRARY_PATH:-}" ldd "$plugin" 2>/dev/null | grep '=> not found' || true)"
                if [ -n "$missing_deps" ]; then
                    echo "Skipping optional Qt $subdir plugin $(basename "$plugin") due to missing host dependency:"
                    echo "$missing_deps"
                else
                    cp -a "$plugin" "$SHADOW_PLUGINS_DIR/$subdir/"
                fi
            done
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

# Include multimedia, qml, svg, and Wayland/EGL graphics plugins so standalone Linux bundles run
# natively on Wayland (wayland-egl) with zero-copy VA-API DMA-BUF video instead of falling back to XWayland
export EXTRA_QT_MODULES="multimedia;qml;svg"
EXTRA_PLUGIN_LIST=()
if [ -n "${QT_PLUGINS_DIR:-}" ] && [ -d "${QT_PLUGINS_DIR}" ]; then
    for pdir in wayland-graphics-integration-client wayland-shell-integration xcbglintegrations; do
        if [ -d "${QT_PLUGINS_DIR}/${pdir}" ]; then
            EXTRA_PLUGIN_LIST+=("${pdir}")
        fi
    done
    for wl_qpa in "${QT_PLUGINS_DIR}"/platforms/libqwayland*.so; do
        if [ -f "$wl_qpa" ]; then
            EXTRA_PLUGIN_LIST+=("platforms/$(basename "$wl_qpa")")
        fi
    done
fi
if [ ${#EXTRA_PLUGIN_LIST[@]} -gt 0 ]; then
    IFS=';' eval 'export EXTRA_QT_PLUGINS="${EXTRA_PLUGIN_LIST[*]}"'
fi
export QML_SOURCES_PATHS="${SOURCE_DIR}/qml"

linuxdeploy --appdir "$APP_DIR" \
    -e "$APP_DIR/usr/bin/FOHMedia" \
    -d "$APP_DIR/usr/share/applications/FOHMedia.desktop" \
    -i "$APP_DIR/usr/share/icons/hicolor/192x192/apps/FOHMedia.png" \
    --plugin qt

if [ -z "$COMPANION_TGZ" ]; then
    for candidate in "${EXE_PATH%/*}"/companion/*.tgz; do
        if [ -f "$candidate" ]; then
            COMPANION_TGZ="$candidate"
            break
        fi
    done
fi

if [ -n "$COMPANION_TGZ" ] && [ -f "$COMPANION_TGZ" ]; then
    TGZ_BASENAME="$(basename "$COMPANION_TGZ")"
    echo "Bundling Bitfocus Companion module package ($TGZ_BASENAME)..."
    mkdir -p "$APP_DIR/companion" "$APP_DIR/usr/share/fohmedia/companion"
    cp "$COMPANION_TGZ" "$APP_DIR/companion/$TGZ_BASENAME"
    cp "$COMPANION_TGZ" "$APP_DIR/usr/share/fohmedia/companion/$TGZ_BASENAME"
    chmod 644 "$APP_DIR/companion/$TGZ_BASENAME" "$APP_DIR/usr/share/fohmedia/companion/$TGZ_BASENAME"
fi

echo "Creating compressed tar.gz at $OUTPUT_TAR..."
rm -f "$OUTPUT_TAR"
tar -czf "$OUTPUT_TAR" -C "$STAGING_DIR" FOHMedia-Linux

echo "Successfully created tar.gz at $OUTPUT_TAR"
