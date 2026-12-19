#!/bin/bash
set -e

ROOT_DIR="$HOME/smn-os"

if [ -d "$ROOT_DIR/busybox/_install" ] && [ ! -f "$ROOT_DIR/rootfs/bin/busybox" ]; then
  cp -a "$ROOT_DIR/busybox/_install/"* "$ROOT_DIR/rootfs/"
fi

mkdir -p "$ROOT_DIR/rootfs/proc" "$ROOT_DIR/rootfs/sys" "$ROOT_DIR/rootfs/dev" \
         "$ROOT_DIR/rootfs/etc" "$ROOT_DIR/rootfs/tmp" "$ROOT_DIR/rootfs/root"

(
  cd "$ROOT_DIR/rootfs"
  find . -print0 | cpio --null -o --format=newc | gzip -9 > "$ROOT_DIR/initramfs.cpio.gz"
)

qemu-system-aarch64 \
  -M virt \
  -cpu cortex-a53 \
  -m 512M \
  -nographic \
  -kernel "$ROOT_DIR/kernel/linux/arch/arm64/boot/Image" \
  -initrd "$ROOT_DIR/initramfs.cpio.gz" \
  -netdev user,id=net0 \
  -device virtio-net-device,netdev=net0 \
  -drive file="$ROOT_DIR/images/disk.img",if=none,id=hd0,format=raw \
  -device virtio-blk-device,drive=hd0 \
  -append "console=ttyAMA0 rdinit=/init"
