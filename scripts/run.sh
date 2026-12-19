#!/bin/bash
set -e

cd ~/smn-os/rootfs
find . -print0 | cpio --null -o --format=newc | gzip -9 > ~/smn-os/initramfs.cpio.gz
cd ~/smn-os

qemu-system-aarch64 \
  -M virt \
  -cpu cortex-a53 \
  -m 512M \
  -nographic \
  -kernel kernel/linux/arch/arm64/boot/Image \
  -initrd initramfs.cpio.gz \
  -append "console=ttyAMA0 rdinit=/init"
