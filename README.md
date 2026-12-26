# SMN OS

**A lightweight Linux-based operating system built step by step.**

SMN OS is an experimental operating system project focused on low-level system development, Linux kernel integration, boot processes, initramfs, storage management, and custom user interfaces.

The project is currently under active development, with x86_64 and experimental ARM64 development targets.

## Project Information

- **Version:** 0.6-dev
- **Primary Architecture:** x86_64
- **Experimental Architecture:** ARM64
- **Kernel:** Linux 6.6.0
- **Status:** Experimental

## Features

- Linux kernel-based system.
- Custom initramfs and initialization process.
- Interactive BusyBox shell.
- Automatic detection of the `SMN_DATA` storage partition.
- Automatic mounting of data storage at `/mnt/data`.
- Basic system information and diagnostic commands.
- Network configuration support through DHCP.
- UEFI boot support.
- Experimental ARM64 graphics support.
- Custom framebuffer-based SMN startup splash.

## Download

Download the latest development release:

[SMN OS v0.6-dev](https://github.com/smnOSdev/smn-os/releases/tag/v0.6-dev)

Release assets:

- `smn-os-x86_64.iso` — bootable operating system image.
- `disk.img` — ext4 data disk image with the `SMN_DATA` label.

## Running in QEMU — x86_64

Run the following command from the project directory:

```bash
qemu-system-x86_64 \
  -m 2048 \
  -cdrom build-x86_64/smn-os-x86_64.iso \
  -drive file=images/disk.img,format=raw,if=virtio \
  -boot order=d \
  -nic none \
  -display none \
  -serial stdio
```

The interactive shell should appear after booting.

To exit QEMU, press `Ctrl+A`, then `X`.

## ARM64 Mobile Graphics Prototype

SMN OS includes an experimental ARM64 development target for exploring graphical startup and future mobile interface development.

### Current capabilities

- ARM64 Linux kernel booting in QEMU.
- VirtIO GPU framebuffer initialization.
- Framebuffer device detection through `/dev/fb0`.
- Custom SMN graphical splash screen.
- Automatic splash execution during initramfs startup.
- Interactive shell available after the splash screen.

### Graphics design

The current splash prototype explores:

- Dark navy visual theme.
- Blue and violet accents.
- Translucent interface elements.
- Custom SMN branding.
- Framebuffer-based rendering.

This is an early graphics prototype, not a complete desktop or mobile interface.

### Build ARM64 initramfs

From the project directory:

```bash
./mobile/graphics/build-initramfs.sh
```

The script checks the init script, verifies required files, builds the compressed initramfs archive, and checks archive integrity.

Output:

```text
build-arm64/mobile-graphics/initramfs-splash-auto.cpio.gz
```

### Run ARM64 prototype in QEMU

```bash
qemu-system-aarch64 \
  -M virt \
  -cpu cortex-a53 \
  -m 768M \
  -accel tcg,thread=multi \
  -display gtk,gl=off \
  -serial stdio \
  -monitor none \
  -no-reboot \
  -kernel build-arm64/mobile-graphics/arch/arm64/boot/Image \
  -initrd build-arm64/mobile-graphics/initramfs-splash-auto.cpio.gz \
  -device virtio-gpu-pci \
  -device virtio-keyboard-pci \
  -device virtio-tablet-pci \
  -nic user,model=virtio-net-pci \
  -append "console=ttyAMA0,115200 rdinit=/init loglevel=3"
```

The graphical splash should appear automatically during startup, followed by the interactive shell in the QEMU terminal.

**Note:** ARM64 graphics support is experimental and currently tested in QEMU. Physical ARM64 hardware compatibility has not yet been established.

## System Commands

| Command | Description |
|---|---|
| `smn-info` | Display system information |
| `smn-help` | Show available commands |
| `smn-check` | Check system components and storage |
| `smn-net` | Display network information |
| `smn-log` | Work with system logs |

## Testing

### x86_64

The v0.6-dev release has been tested in QEMU.

Verified:

- Linux kernel boot.
- Interactive shell startup.
- proc, sys, and dev filesystem mounting.
- VirtIO disk detection.
- Automatic `SMN_DATA` mounting.
- Basic system diagnostic commands.

### ARM64

The experimental mobile graphics prototype has been tested in QEMU.

Verified:

- ARM64 Linux kernel boot.
- VirtIO GPU framebuffer initialization.
- Custom graphical splash rendering.
- Automatic splash startup through initramfs.
- Interactive shell availability after splash.

Not yet verified:
- Physical ARM64 hardware compatibility.
- Production mobile graphics performance.
- Complete graphical user interface.
- Touchscreen support on physical devices.

## Project Structure

```text
smn-os/
├── docs/
├── mobile/
│   └── graphics/
│       ├── smn-splash.c
│       └── build-initramfs.sh
├── rootfs/
│   ├── bin/
│   ├── etc/
│   ├── init
│   └── usr/
├── scripts/
├── images/
├── build-arm64/
├── build-x86_64/
├── README.md
└── LICENSE
```

## Roadmap

- [x] Initial x86_64 boot environment
- [x] Interactive shell
- [x] Basic system utilities
- [x] Storage detection
- [x] Automatic data partition mounting
- [x] x86_64 QEMU testing
- [x] ARM64 kernel boot in QEMU
- [x] ARM64 framebuffer initialization
- [x] Custom graphical splash screen
- [x] Automatic splash startup
- [x] ARM64 initramfs build script
- [ ] Physical hardware testing
- [ ] Network testing
- [ ] Improved hardware compatibility
- [ ] Touchscreen input support
- [ ] Graphical user interface
- [ ] Mobile window and application system
- [ ] More system utilities

## Contributing

Contributions, bug reports, suggestions, and testing feedback are welcome.

Feel free to open an issue or submit a pull request.

## License

This project is distributed under the license specified in the `LICENSE` file.

---

**SMN OS — Built step by step.**
