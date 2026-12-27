#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

MODE="${1:-data}"
DRIVE=()

case "$MODE" in
    data)
        DISK="images/mobile-data-test.img"

        test -f "$DISK"

        DRIVE=(
            -drive "if=none,file=$DISK,format=raw,id=smndata"
            -device virtio-blk-device,drive=smndata
        )
        ;;

    none)
        echo "SMN: testing without data disk"
        ;;

    foreign)
        DISK="images/mobile-foreign-test.img"

        if [ ! -e "$DISK" ]; then
            qemu-img create -f raw "$DISK" 32M
            mkfs.ext4 -F -L NOT_SMN_DATA "$DISK"
        fi

        test "$(blkid -s LABEL -o value "$DISK")" = "NOT_SMN_DATA"

        DRIVE=(
            -drive "if=none,file=$DISK,format=raw,id=smndata,snapshot=on"
            -device virtio-blk-device,drive=smndata
        )
        ;;

    duplicate)
        DISK1="images/mobile-data-test.img"
        DISK2="images/mobile-duplicate-test.img"

        test -f "$DISK1"

        if [ ! -e "$DISK2" ]; then
            qemu-img create -f raw "$DISK2" 32M
            mkfs.ext4 -F -L SMN_DATA "$DISK2"
        fi

        test "$(blkid -s LABEL -o value "$DISK1")" = "SMN_DATA"
        test "$(blkid -s LABEL -o value "$DISK2")" = "SMN_DATA"

        DRIVE=(
            -drive "if=none,file=$DISK1,format=raw,id=data1,snapshot=on"
            -device virtio-blk-device,drive=data1
            -drive "if=none,file=$DISK2,format=raw,id=data2,snapshot=on"
            -device virtio-blk-device,drive=data2
        )
        ;;

    *)
        echo "Usage: $0 [data|none|foreign|duplicate]"
        exit 1
        ;;
esac

REBOOT_ARGS=(-no-reboot)

if [ "${SMN_ALLOW_REBOOT:-0}" = "1" ]; then
    REBOOT_ARGS=()
fi

exec qemu-system-aarch64 \
    -accel tcg,thread=multi \
    -machine virt \
    -cpu cortex-a57 \
    -smp 2 \
    -m 1024 \
    -kernel build-arm64/mobile-graphics/arch/arm64/boot/Image \
    -initrd build-arm64/mobile-graphics/initramfs-home-auto.cpio.gz \
    -append "console=ttyAMA0,115200 loglevel=7 video=Virtual-1:540x960M@60" \
    -device virtio-gpu-pci,edid=on,xres=540,yres=960 \
    -device virtio-keyboard-pci \
    -device virtio-mouse-pci \
    "${DRIVE[@]}" \
    -display gtk,zoom-to-fit=off,keep-aspect-ratio=on \
    -serial stdio \
    -monitor none \
    "${REBOOT_ARGS[@]}"
