# SMN Mobile — Initial Architecture

## 1. Project Vision

SMN Mobile is an independent mobile operating system
built on the Linux kernel.

It will have its own system services, user interface,
application environment and device integration.

It is not intended to be an Android launcher or theme.

## 2. Development Principles

- Linux kernel with ARM64 as the primary target.
- Independent system userspace.
- Own system service architecture.
- Own graphical user environment.
- Modular hardware support.
- Reproducible builds and automated testing.
- Preserve existing SMN OS development history.

## 3. System Architecture

### Kernel Layer
- Linux ARM64 kernel
- Device Tree
- Memory and process management
- Device drivers
- Power management

### SMN Core
- PID 1 and system initialization
- Filesystem management
- Device management
- Logging
- User and permission management
- Service supervision

### SMN Services
- Display service
- Input service
- Network service
- Audio service
- Power service
- Storage service
- Notification service

### SMN Graphics
- DRM/KMS
- GPU support
- Graphics rendering
- Wayland-based graphics architecture evaluation

### SMN UI
- Home screen
- Lock screen
- Settings
- Notifications
- Touch navigation
- Application launcher

### SMN Apps
- Application model
- Application permissions
- System APIs
- Developer SDK

## 4. Initial Development Platform

QEMU ARM64 virt.

This is a development and testing platform.
It does not represent compatibility with physical smartphones.

## 5. Development Milestones

1. Audit and recover existing ARM64 components.
2. Establish a reproducible ARM64 build.
3. Boot SMN Core in QEMU.
4. Implement system service supervision.
5. Establish graphics and input infrastructure.
6. Develop SMN UI.
7. Select a physical smartphone and investigate its hardware.
8. Develop device-specific support.

## 6. Current Limitations

- Smartphone model not selected.
- Physical device support not established.
- Mobile graphics stack not implemented.
- Touchscreen support not established.
- Cellular modem integration not implemented.
- Application framework not implemented.

## 7. Existing Project Preservation

The existing x86_64 SMN OS v0.6-dev remains preserved
on the main branch.

Mobile development takes place on mobile-dev.
Existing ARM64 artifacts must be audited before reuse.
