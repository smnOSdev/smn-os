# Build and run the ARM64 mobile prototype

These instructions describe the existing development workflow on the `mobile-dev` branch. The source checkout alone is not yet guaranteed to contain all bootable artifacts.

## Host requirements

The development workflow uses Linux or WSL, GNU Make, GCC, an ARM64 cross compiler, and QEMU.

Typical Debian/Ubuntu host packages:

```bash
sudo apt install git build-essential gcc-aarch64-linux-gnu \
  libc6-dev-arm64-cross cpio gzip file qemu-system-arm qemu-system-gui \
  qemu-utils e2fsprogs util-linux
```

The GTK display requires a graphical session (for example WSLg). Package names may differ on other distributions.

```bash
git clone --branch mobile-dev https://github.com/smnOSdev/smn-os.git
cd smn-os
make -C mobile/ui/home host test
```

The host tests do not require booting the ARM64 VM.

## Required ARM64 inputs

Before building the boot archive, prepare:

- `build-arm64/mobile-graphics/arch/arm64/boot/Image`: compatible Linux ARM64 kernel with the QEMU virt storage, input, graphics and networking support used by the prototype.
- `rootfs/bin/busybox`: executable, statically linked ARM64 BusyBox with the required applets.
- The expected rootfs BusyBox links, system scripts and resources referenced by `mobile/boot/build-initramfs.sh`.

Check the inputs:

```bash
test -s build-arm64/mobile-graphics/arch/arm64/boot/Image
file rootfs/bin/busybox
```

BusyBox must report ARM aarch64 and static linking. If the kernel or rootfs artifacts are missing, stop here: the complete fresh-checkout provisioning procedure is still a roadmap item. Do not substitute an x86_64 binary.

## Build the mobile image

```bash
./mobile/boot/build-initramfs.sh
gzip -t build-arm64/mobile-graphics/initramfs-home-auto.cpio.gz
```

This builds and packages mobile userspace and its resources. It does not build the Linux kernel itself.

## Boot without persistent storage

```bash
bash scripts/run-mobile.sh none
```

This is useful to check startup and the shell without touching a data disk.

## Boot with a persistent test disk

Use a new image only if it does not already exist. Shut down any VM that is using the image first.

```bash
(
  set -e
  mkdir -p images
  disk=images/mobile-data-test.img
  if [ ! -e "$disk" ]; then
    qemu-img create -f raw "$disk" 64M
    mkfs.ext4 -F -L SMN_DATA "$disk"
  fi
  test "$(blkid -s LABEL -o value "$disk")" = SMN_DATA
)
```

If the label check passes:

```bash
bash scripts/run-mobile.sh data
```

The launch script also supports `foreign` and `duplicate` storage test modes (snapshot-backed test disks). These exercise rejection of wrong or ambiguous labels. The default launcher exits on reboot; use `SMN_ALLOW_REBOOT=1` when testing reboot lifecycle.

## Controls

| Input | Action |
| --- | --- |
| F2 | Lock |
| Enter / upward unlock gesture | Unlock |
| Home key / short tap bottom navigation strip | Home |
| F3 / swipe up from bottom navigation strip | Recent apps |
| Recent card / its X | Resume / close app |
| Esc | Navigate back or exit Home in the development session |

The QEMU serial terminal provides the development console when Home exits. Use `smnctl poweroff` from that console for controlled shutdown.

## Verification

Run host tests again after source changes. Record the exact commit, QEMU settings and serial logs when reporting a failure. Simulated refresh tests must not be reported as measured hardware FPS.

See [IPC and task manager tests](../../mobile/ui/home/APP_IPC.md).
