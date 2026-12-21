#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$(readlink -f "$0")")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
cd "$ROOT_DIR"

BIN="${BIN:-build/katsuji}"
OUT_APPIMAGE="${OUT_APPIMAGE:-$ROOT_DIR/Katsuji.AppImage}"
LINUXDEPLOY_DIR="${LINUXDEPLOY_DIR:-$ROOT_DIR}"

if [ ! -x "$BIN" ]; then
    echo "ERROR: $BIN not found or not executable. Build first with cmake --build build." >&2
    exit 1
fi

LINUXDEPLOY="$(command -v linuxdeploy-x86_64.AppImage || true)"
if [ -z "$LINUXDEPLOY" ] && [ -x "$LINUXDEPLOY_DIR/linuxdeploy-x86_64.AppImage" ]; then
    LINUXDEPLOY="$LINUXDEPLOY_DIR/linuxdeploy-x86_64.AppImage"
fi
if [ -z "$LINUXDEPLOY" ]; then
    echo "ERROR: linuxdeploy-x86_64.AppImage not found (set LINUXDEPLOY_DIR or add to PATH)." >&2
    exit 1
fi

export PATH="$LINUXDEPLOY_DIR:$PATH"
export QMAKE="${QMAKE:-$(command -v qmake6 || command -v qmake)}"
export APPIMAGE_EXTRACT_AND_RUN=1
export EXTRA_QT_PLUGINS="${EXTRA_QT_PLUGINS:-platforms;printsupport;imageformats;iconengines}"
export OUTPUT="$OUT_APPIMAGE"

rm -rf AppDir
"$LINUXDEPLOY" --appimage-extract-and-run \
    --appdir AppDir \
    --plugin qt \
    --executable "$BIN" \
    --icon-file "$ROOT_DIR/packaging/katsuji.png" \
    --desktop-file "$ROOT_DIR/packaging/katsuji.desktop" \
    --output appimage

# Bundle Hunspell en_US dictionary inside AppDir so spellcheck works 100% offline on any Linux box
if [ -f /usr/share/hunspell/en_US.aff ] && [ -f /usr/share/hunspell/en_US.dic ]; then
    mkdir -p AppDir/usr/share/katsuji/dicts
    cp -a /usr/share/hunspell/en_US.aff /usr/share/hunspell/en_US.dic AppDir/usr/share/katsuji/dicts/
    NEED_RESQUASH=1
else
    NEED_RESQUASH=0
fi

OFFSCREEN_SO="$(find /usr/lib -name libqoffscreen.so 2>/dev/null | head -n 1 || true)"
if [ -n "$OFFSCREEN_SO" ] && [ ! -f AppDir/usr/plugins/platforms/libqoffscreen.so ]; then
    mkdir -p AppDir/usr/plugins/platforms
    cp -a "$OFFSCREEN_SO" AppDir/usr/plugins/platforms/
    NEED_RESQUASH=1
fi
if [ "$NEED_RESQUASH" -eq 1 ]; then
    "$LINUXDEPLOY" --appimage-extract-and-run --appdir AppDir --output appimage
fi

chmod +x "$OUT_APPIMAGE"
rm -rf AppDir
echo "Built AppImage: $OUT_APPIMAGE ($(du -h "$OUT_APPIMAGE" | cut -f1))"
