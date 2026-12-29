# SMN OS

![SMN OS — building a new mobile OS](docs/media/banner.jpg)

**An independently developed Linux-based mobile operating system.**

SMN OS combines the Linux kernel with a custom boot environment, system supervisor, graphics engine, mobile shell and application runtime. The goal is a responsive, distinctive mobile experience with translucent, layered interfaces — built with performance in mind.

The mobile prototype is under active development on the `mobile-dev` branch. It currently runs on ARM64 in QEMU, not on physical smartphones. The earlier x86_64 system remains on [main](https://github.com/smnOSdev/smn-os/tree/main).

[Architecture](docs/mobile/ARCHITECTURE.md) · [Build and run](docs/mobile/BUILD.md) · [Contributing](CONTRIBUTING.md) · [Telegram](https://t.me/smnOSdev)

## Interface

<p align="center">
  <img src="docs/media/lock.jpg" alt="SMN lock screen in QEMU" width="23%">
  <img src="docs/media/home.jpg" alt="SMN home screen in QEMU" width="23%">
  <img src="docs/media/control-center.jpg" alt="SMN Control Center in QEMU" width="23%">
  <img src="docs/media/second-page.jpg" alt="SMN second home page in QEMU" width="23%">
</p>

These are cropped captures of the December 2026 QEMU development prototype. The header banner is illustrative product artwork, not a photograph of a supported phone.

## What works today

| Component | Implementation |
| --- | --- |
| Boot | ARM64 Linux 6.6.0, BusyBox initramfs, automatic mobile shell startup |
| SMN Core | Custom PID 1, child supervision, development console, logging and controlled shutdown/reboot |
| Storage | Verified, uniquely labelled ext4 `SMN_DATA` mount at `/mnt/data`; optional disk |
| Networking | Basic DHCP configuration for supported virtual network interfaces |
| Graphics | Native C rendering engine, DRM/KMS, double buffering, fbdev fallback and damage-aware presentation |
| SMN Home | Lock screen, home pages, folders, launcher, Control Center, settings and gesture navigation |
| App runtime | Separate trusted Files and Settings worker processes; asynchronous IPC and shared pixel surfaces |
| Task manager | Recent apps, background retention, same-process resume and closing tasks |
| File Manager | Real directory navigation, storage information, paging and text/binary previews |

Not every icon represents a working app. The application runtime currently registers Files and Settings. Battery and weather information depend on available system data.

## How it is built

```mermaid
flowchart TD
    K["Linux kernel · ARM64"] --> B["Early init · storage and runtime"]
    B --> C["SMN Core · PID 1"]
    C --> H["SMN Home · shell and task manager"]
    C --> S["Supervised services"]
    H --> G["SMN graphics · DRM/KMS or fbdev"]
    H --> I["Input · evdev"]
    H <-->|"Async IPC + shared surfaces"| F["Files worker"]
    H <-->|"Async IPC + shared surfaces"| A["Settings worker"]
```

SMN Home owns the display and input. Workers have independent address spaces and can retain their application state in the background. This is an early runtime, not yet a general-purpose or sandboxed third-party application platform.

See [architecture](docs/mobile/ARCHITECTURE.md) and [IPC protocol](mobile/ui/home/APP_IPC.md).

## Try the prototype

Clone the mobile development branch:

```bash
git clone --branch mobile-dev https://github.com/smnOSdev/smn-os.git
cd smn-os
```

Run the host-side tests with GCC and Make:

```bash
make -C mobile/ui/home host test
```

On a prepared ARM64 development environment with the required kernel and BusyBox inputs:

```bash
./mobile/boot/build-initramfs.sh
bash scripts/run-mobile.sh none
```

The mobile boot environment also supports a persistent test disk. See the [build guide](docs/mobile/BUILD.md) for required artifacts, storage preparation and launch options. A completely self-contained ARM64 clean-clone build is not yet documented or verified.

The historical x86_64 release is available as [v0.6-dev](https://github.com/smnOSdev/smn-os/releases/tag/v0.6-dev). It is not the current mobile image.

## Validation

The mobile host test suite has passed across four interface sizes (240×320, 360×640, 536×960, 720×1280). It covers input, lock gestures, rendering, motion, simulated KMS sessions, filesystem navigation and asynchronous application lifecycle behavior.

Simulated KMS testing at 90 Hz checks scheduled transitions and coherent frames. This is not a claim of measured 90 FPS on a physical device. Hardware compatibility, sustained performance, thermal behavior and battery life remain unverified.

## Roadmap

- [x] Linux boot, initramfs and persistent storage
- [x] ARM64 QEMU mobile shell and graphics engine
- [x] SMN Core process supervision
- [x] DRM/KMS and mobile input infrastructure
- [x] Lock screen, launcher, Control Center and Settings
- [x] Separate application workers, async IPC and task management
- [x] Functional File Manager prototype
- [ ] Reproducible clean-clone ARM64 build and CI
- [ ] Independent application service and stronger process isolation
- [ ] Application manifests, permissions and packaging
- [ ] Notifications, audio and power management
- [ ] GPU/compositor performance and real-device profiling
- [ ] Physical smartphone selection, touchscreen and driver bring-up
- [ ] Cellular connectivity and broader app ecosystem

## Get involved

SMN OS is an experimental project. Contributions, reproducible bug reports, architecture feedback and testing are welcome.

- [GitHub issues](https://github.com/smnOSdev/smn-os/issues)
- [Contribution guide](CONTRIBUTING.md)
- [Development updates and community on Telegram](https://t.me/smnOSdev)

## License

See the repository [LICENSE](LICENSE) (GNU GPL v3) and the applicable upstream and third-party licenses for bundled components.

---

**SMN OS — built step by step.**
