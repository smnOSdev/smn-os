#!/bin/bash
set -e

cd ~/smn-os

# Пересборка init
aarch64-linux-gnu-gcc -static -O2 -o rootfs/init rootfs/init.c

# Пересборка initramfs
cd rootfs
echo "init" | cpio -H newc -o | gzip > ../initramfs.cpio.gz
cd ..

# Запуск в QEMU
qemu-system-aarch64 \
  -M virt \
  -cpu cortex-a53 \
  -m 512M \
  -nographic \
  -kernel kernel/linux/arch/arm64/boot/Image \
  -initrd initramfs.cpio.gz \
  -append "console=ttyAMA0 rdinit=/init"
