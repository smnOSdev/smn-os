# SMN OS mobile architecture

**Status:** experimental ARM64 mobile prototype in QEMU. This document describes the implemented development architecture, not a finished smartphone OS.

## 1. Design goals

- Use Linux kernel facilities rather than reimplement kernel scheduling, memory management or drivers.
- Keep the mobile shell responsive while applications perform their own work.
- Preserve a distinct visual identity with adaptive glass effects and predictable animation cost.
- Build a maintainable testable system before device-specific bring-up.

## 2. Runtime

```text
Linux kernel
  |
  /init (early userspace)
  |-- runtime filesystems and device discovery
  |-- validated optional SMN_DATA mount
  |
  exec /bin/smn-core (PID 1)
    |-- logging / service supervision
    |-- network setup
    |-- development console when appropriate
    |
    +-- /bin/smn-home
          |-- display: SMN GFX -> DRM/KMS or fbdev
          |-- input: Linux evdev
          |-- launcher / lock / Control Center / Recents
          |-- app manager and asynchronous IPC
          |     |-- Files worker
          |     +-- Settings worker
          +-- saved preferences and app snapshots
```

### Linux and early boot

The ARM64 target boots Linux 6.6.0 using an initramfs and BusyBox userspace. Early boot prepares the runtime environment, detects a uniquely labelled ext4 `SMN_DATA` filesystem, and mounts it at `/mnt/data`. When no unique matching filesystem is available, the system can continue without persistent storage.

### SMN Core

`mobile/core/smn-core.c` implements the PID 1 supervisor. It starts the shell, manages supervised processes, handles child exits and coordinates controlled shutdown and reboot. `smnctl` provides development control commands. Logging and basic network configuration are separate service or utility functions.

### Graphics and input

`mobile/graphics/engine/` contains the native graphics engine and KMS backend. The shell renders through DRM/KMS where available, using XRGB8888 buffers and page-flip handling, with a framebuffer fallback. Motion and damage-aware updates aim to reduce redundant work.

Linux evdev provides relative and absolute pointer input, along with keyboard events. Physical touchscreen behavior is still unverified.

### Interface

`mobile/ui/home/` contains the home shell, font rendering, lock screen, motion, Control Center, preferences and task view. The shell also owns display presentation and input routing. An isolated compositor or independent window server is not yet implemented.

## 3. Application runtime

The initial runtime supports two trusted built-in applications (Files and Settings). Each runs in its own executable and address space.

- Private Unix `SOCK_SEQPACKET` connections carry application messages.
- Protocol v2 validates magic, version, application ID and sequence.
- Sealed-size memfd surfaces carry rendered pixels. The shell maps them read-only and copies committed frames into private stable snapshots.
- One pending nonblocking request per application; IPC and input descriptors share the event loop.
- Worker replies never block the shell UI loop. A pending request has a 3500 ms monotonic deadline.
- Background tasks retain process identity and navigation state; idle workers normally sleep.
- Recent apps uses snapshots of committed application surfaces.
- A failed foreground worker causes recovery to Home; an exited background worker is removed.

See [APP_IPC.md](../../mobile/ui/home/APP_IPC.md) for protocol details, lifecycle and tests.

## 4. Storage and security boundaries

The optional data image is a development ext4 volume. Files supports directory traversal within its implemented scope, storage information, and text/binary preview; traversal and symlink rejection are tested.

Separate process address spaces and bounded IPC improve reliability, but do not constitute a permission sandbox. The prototype does not yet implement third-party app authorization, UID isolation, an app package manager, an SDK, an independent app service or a general multi-window compositor. Since the current app manager belongs to Home, a shell failure can lose retained tasks.

## 5. Validation and next steps

Host tests cover layout sizes, lock/input gestures, motion endpoints, realistic directory operations, IPC timeouts, frozen workers, process retention and crash recovery. The simulated KMS session tests coherent frames at a scheduled 90 Hz; actual screen refresh and sustained FPS require separate measurement.

Priority work:

1. Document and automate the full reproducible ARM64 kernel/rootfs build; run tests in CI.
2. Move application lifecycle management toward a dedicated service with a documented stable interface.
3. Establish app identities, permission checks and resource limits.
4. Profile end-to-end latency and actual frame pacing, then improve graphics and memory use.
5. Add system services for notifications, audio and power as required.
6. Select a smartphone and evaluate display, touch, storage, drivers and power management before attempting a port.

## 6. Source layout

| Path | Responsibility |
| --- | --- |
| `mobile/boot/` | Mobile early init and initramfs packaging |
| `mobile/core/` | PID 1 supervisor and system control |
| `mobile/graphics/engine/` | Rendering, framebuffer and KMS backend |
| `mobile/ui/home/` | Mobile shell, app runtime, workers, assets and tests |
| `rootfs/` | Basic userspace and system utilities |
| `scripts/run-mobile.sh` | ARM64 QEMU launch and storage scenarios |

The earlier x86_64 prototype is preserved on the main branch.
