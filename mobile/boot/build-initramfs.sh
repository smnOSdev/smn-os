#!/usr/bin/env bash
set -euo pipefail

export LC_ALL=C

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
BUILD="$ROOT/build-arm64/mobile-graphics"
BASE="$ROOT/rootfs"
HOME_SRC="$ROOT/mobile/ui/home"
OUT="$BUILD/initramfs-home-auto.cpio.gz"

mkdir -p "$BUILD"

echo "===== SMN ARM64 BUILD ====="

make -C "$HOME_SRC"
make -C "$ROOT/mobile/core"

BUSYBOX="$BASE/bin/busybox"
HOME_BIN="$BUILD/home/smn-home"
CORE_BIN="$BUILD/core/smn-core"

test -x "$BUSYBOX"
test -x "$HOME_BIN"
for app in smn-files-app smn-settings-app; do
    test -x "$BUILD/home/$app"
    file "$BUILD/home/$app" | grep 'ARM aarch64'
done
test -x "$CORE_BIN"

file "$BUSYBOX" | grep 'ARM aarch64'
file "$HOME_BIN" | grep 'ARM aarch64'
file "$CORE_BIN" | grep 'ARM aarch64'

sh -n "$ROOT/mobile/boot/init"

STAGE="$(mktemp -d "$BUILD/.initramfs-stage.XXXXXX")"
TMP=""

trap 'rm -rf -- "$STAGE"; if [ -n "$TMP" ]; then rm -f -- "$TMP"; fi' EXIT

TMP="$(mktemp "$BUILD/.initramfs-archive.XXXXXX")"

echo "===== ROOT FILESYSTEM ====="

mkdir -p "$STAGE"/{bin,sbin,etc,proc,sys,dev,root,tmp,mnt/data}
mkdir -p "$STAGE"/usr/{bin,sbin,local/bin,share/smn,share/udhcpc}

chmod 0755 "$STAGE"
chmod 1777 "$STAGE/tmp"
chmod 700 "$STAGE/root"

install -m 0755 "$BUSYBOX" "$STAGE/bin/busybox"

# Restore BusyBox applet links.
for dir in bin sbin usr/bin usr/sbin; do
    for entry in "$BASE/$dir/"*; do
        [ -L "$entry" ] || continue

        target="$(readlink "$entry")"

        if [ "${target##*/}" = "busybox" ]; then
            cp -a "$entry" "$STAGE/$dir/"
        fi
    done
done

for applet in bin/sh bin/mount bin/grep bin/cttyhack \
              usr/bin/awk usr/bin/setsid sbin/blkid sbin/ip
do
    if [ ! -L "$STAGE/$applet" ]; then
        echo "ERROR: Missing applet: $applet"
        exit 1
    fi
done

# System configuration.
for name in hostname os-release profile; do
    install -m 0644 "$BASE/etc/$name" "$STAGE/etc/$name"
done

for name in smn-help smn-info smn-log smn-net smn-perf; do
    install -m 0755 \
        "$BASE/usr/local/bin/$name" \
        "$STAGE/usr/local/bin/$name"
done

install -m 0755 \
    "$BASE/bin/smn-check" "$STAGE/bin/smn-check"

install -m 0755 \
    "$BASE/bin/sysinfo" "$STAGE/bin/sysinfo"

install -m 0755 \
    "$BASE/usr/share/udhcpc/default.script" \
    "$STAGE/usr/share/udhcpc/default.script"

# SMN boot and graphical shell.
install -m 0755 "$ROOT/mobile/boot/init" "$STAGE/init"
install -m 0755 "$HOME_BIN" "$STAGE/bin/smn-home"
for app in smn-files-app smn-settings-app; do
    install -m 0755 "$BUILD/home/$app" "$STAGE/bin/$app"
done
install -m 0755 "$CORE_BIN" "$STAGE/bin/smn-core"
install -m 0755 "$ROOT/mobile/core/smnctl" "$STAGE/bin/smnctl"

# Interface resources.
install -m 0644 "$HOME_SRC/fonts/"*.ttf "$STAGE/usr/share/smn/"
install -m 0644 "$HOME_SRC/fonts/DEJAVU-LICENSE" "$STAGE/usr/share/smn/"
install -m 0644 "$HOME_SRC/fonts/MANROPE-LICENSE" "$STAGE/usr/share/smn/"
install -m 0644 "$HOME_SRC/third_party/STB-LICENSE" "$STAGE/usr/share/smn/"

install -m 0644 \
    "$HOME_SRC/smn-wallpaper.ppm" \
    "$STAGE/usr/share/smn/wallpaper.ppm"

install -m 0644 "$HOME_SRC/assets/"tide-*.ppm "$STAGE/usr/share/smn/"

echo "===== PACKING INITRAMFS ====="

(
    cd "$STAGE"

    find . -print0 \
        | sort -z \
        | cpio --null -o --format=newc --owner=0:0
) | gzip -n -9 > "$TMP"

gzip -t "$TMP"

mv -f "$TMP" "$OUT"

echo "===== SMN BUILD SUCCESS ====="
ls -lh "$OUT"
sha256sum "$OUT"
