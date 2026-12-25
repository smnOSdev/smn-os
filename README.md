# SMN OS

**A lightweight x86_64 operating system built from the ground up.**

SMN OS is an experimental Linux-based operating system designed to explore low-level system development, boot processes, initramfs, storage management, and command-line environments.

The project is currently under active development.

## Project Information

- **Version:** 0.6-dev
- **Architecture:** x86_64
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

## Download

Download the latest development release:

[SMN OS v0.6-dev](https://github.com/smnOSdev/smn-os/releases/tag/v0.6-dev)

Release assets:

- `smn-os-x86_64.iso` — bootable operating system image.
- `disk.img` — ext4 data disk image with the `SMN_DATA` label.

## Running in QEMU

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

## System Commands

| Command | Description |
|---|---|
| `smn-info` | Display system information |
| `smn-help` | Show available commands |
| `smn-check` | Check system components and storage |
| `smn-net` | Display network information |
| `smn-log` | Work with system logs |

## Testing

The v0.6-dev release has been tested in QEMU.

Verified:
- Linux kernel boot.
- Interactive shell startup.
- proc, sys, and dev filesystem mounting.
- VirtIO disk detection.
- Automatic `SMN_DATA` mounting.
- Basic system diagnostic commands.

Not yet verified:
- Physical hardware compatibility.
- Network connectivity.
- Compatibility with different computer configurations.

## Project Structure

```text
smn-os/
├── docs/
├── rootfs/
│   ├── bin/
│   ├── etc/
│   ├── init
│   └── usr/
├── scripts/
├── images/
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
- [x] QEMU testing
- [ ] Physical hardware testing
- [ ] Network testing
- [ ] Improved hardware compatibility
- [ ] More system utilities

## Contributing

Contributions, bug reports, suggestions, and testing feedback are welcome.

Feel free to open an issue or submit a pull request.

## License

This project is distributed under the license specified in the `LICENSE` file.

---

**SMN OS — Built step by step.**


