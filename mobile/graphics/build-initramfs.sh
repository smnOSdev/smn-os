#!/bin/sh
set -eu

PROJECT_DIR="$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)"
SRC="$PROJECT_DIR/build-arm64/mobile-graphics/initramfs-src"
OUT="$PROJECT_DIR/build-arm64/mobile-graphics/initramfs-splash-auto.cpio.gz"
TMP="${OUT}.tmp"

echo "[SMN] Building ARM64 graphical initramfs"

# Check source directory
if [ ! -d "$SRC" ]; then
    echo "[ERROR] Initramfs source directory not found: $SRC"
    exit 1
fi

# Check required files
for file in "$SRC/init" "$SRC/bin/busybox" "$SRC/bin/smn-splash"; do
    if [ ! -f "$file" ]; then
        echo "[ERROR] Missing required file: $file"
        exit 1
    fi
done

# Check init script syntax
sh -n "$SRC/init"
echo "[OK] Init syntax"

# Build archive
(
    cd "$SRC"
    find . -print0 | cpio --null -o --format=newc 2>/dev/null
) | gzip -9 > "$TMP"

# Verify archive
gzip -t "$TMP"
mv "$TMP" "$OUT"

echo "[OK] Initramfs created:"
echo "$OUT"
sha256sum "$OUT"
