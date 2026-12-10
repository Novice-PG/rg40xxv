#!/bin/bash
# A156: fetch the upstream standalone PPSSPP (aarch64 AppImage) and unpack it
# into the image's /opt/ppsspp, so the launcher's "PPSSPP (PSP)" tile can open
# the real emulator UI (rendering multiplier, texture filtering, ...).
#
# Debian/Armbian has no ppsspp package, and the libretro core alone has no
# settings UI.  The official AppImage bundles its own glibc and SDL, which is
# what makes it work on this older rootfs.
#
# Usage: fetch-ppsspp.sh <rootfs-mountpoint> [cache-dir]
# Exit status is 0 even when the download fails (the image stays usable with
# the libretro core); a warning is printed instead.
set -u

TARGET="${1:-}"
CACHE="${2:-/tmp/opencode}"
if [ -z "$TARGET" ]; then
    echo "usage: $0 <rootfs-mountpoint> [cache-dir]" >&2
    exit 2
fi

DEST="$TARGET/opt/ppsspp"
IMG="$CACHE/PPSSPP-aarch64.AppImage"
URL="https://github.com/hrydgard/ppsspp/releases/download/v2.0/PPSSPP-v2.0-anylinux-aarch64.AppImage"
MIRRORS="https://gh-proxy.com/$URL https://ghproxy.net/$URL"
SIZE=60875810
SHA256=994ab3a104e15b383ed9cd9882ef069b5c70b5276eb3268b5599ab2c3a8e3324

if [ -x "$DEST/AppDir/AppRun" ] || [ -x "$DEST/root/AppRun" ]; then
    echo "PPSSPP already unpacked in $DEST"
    exit 0
fi

have_image() {
    [ -f "$IMG" ] || return 1
    [ "$(stat -c %s "$IMG" 2>/dev/null || echo 0)" -ge "$SIZE" ] || return 1
    echo "$SHA256  $IMG" | sha256sum -c - >/dev/null 2>&1
}

fetch_image() {
    mkdir -p "$CACHE"
    if have_image; then
        return 0
    fi
    for src in $MIRRORS; do
        echo "downloading PPSSPP AppImage from $src"
        rm -f "$IMG.part"
        if command -v aria2c >/dev/null 2>&1; then
            aria2c -c -x8 -s8 -k1M --file-allocation=none --console-log-level=warn \
                -d "$CACHE" -o "$(basename "$IMG").part" "$src" || continue
        else
            curl -fL --retry 3 --retry-delay 2 --max-time 900 -o "$IMG.part" "$src" \
                || continue
        fi
        mv "$IMG.part" "$IMG"
        have_image && return 0
        rm -f "$IMG"
    done
    return 1
}

if ! fetch_image; then
    echo "WARNING: could not download the PPSSPP AppImage; standalone UI disabled" >&2
    exit 0
fi

TMP="$CACHE/ppsspp-extract.$$"
rm -rf "$TMP"
mkdir -p "$TMP"
chmod +x "$IMG"
if ! (cd "$TMP" && "$IMG" --appimage-extract >/dev/null 2>&1); then
    echo "WARNING: PPSSPP AppImage extraction failed; standalone UI disabled" >&2
    rm -rf "$TMP"
    exit 0
fi

APPDIR="$TMP/squashfs-root"
# The PPSSPP AppImage is built with an AppDir/ tree and a squashfs-root
# symlink pointing at it; moving the symlink would leave a dangling
# AppDir -> ./AppDir in the image (seen on v21).  Prefer the real tree.
if [ -d "$TMP/AppDir" ]; then
    APPDIR="$TMP/AppDir"
elif [ -L "$APPDIR" ]; then
    APPDIR="$(readlink -f "$APPDIR")"
fi
if [ ! -x "$APPDIR/AppRun" ]; then
    echo "WARNING: unpacked AppImage has no AppRun; standalone UI disabled" >&2
    rm -rf "$TMP"
    exit 0
fi

rm -rf "$DEST"
mkdir -p "$DEST"
mv "$APPDIR" "$DEST/AppDir"
# The launcher session tries both paths (old extraction layout used a
# symlink named "root").
ln -sfn AppDir "$DEST/root"
chown -R 1000:1000 "$DEST" 2>/dev/null || true
rm -rf "$TMP"
echo "PPSSPP unpacked into $DEST/AppDir ($(du -sh "$DEST/AppDir" | cut -f1))"

# A160: seed the memstick with the stock card's gamepad mapping and the
# Panfrost-friendly settings, so a fresh image does not depend on the user
# opening the UI once and does not inherit PPSSPP's trigger-as-L/R guess.
# The launcher's xinit still enforces the graphics/audio keys on every run.
SRC_DIR="$(cd "$(dirname "$0")" && pwd)"
SYS_DIR="$TARGET/home/anbernic/.local/share/ppsspp-memstick/PSP/SYSTEM"
install -d -m 755 "$SYS_DIR"
for pair in "ppsspp.ini.seed:ppsspp.ini" "ppsspp-controls.ini.seed:controls.ini"; do
    seed="${pair%%:*}"
    name="${pair##*:}"
    if [ -f "$SRC_DIR/$seed" ] && [ ! -f "$SYS_DIR/$name" ]; then
        install -m 644 "$SRC_DIR/$seed" "$SYS_DIR/$name"
    fi
done
chown -R 1000:1000 "$TARGET/home/anbernic/.local/share/ppsspp-memstick" 2>/dev/null || true
echo "PPSSPP memstick seeded in $SYS_DIR"
