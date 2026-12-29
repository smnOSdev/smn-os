# Contributing to SMN OS

Thank you for helping build SMN OS. The current target is an ARM64 mobile Linux prototype in QEMU. Feedback about architecture, rendering, usability, reliability and testing is valuable.

## Start here

- Read the [mobile architecture](docs/mobile/ARCHITECTURE.md) and [build guide](docs/mobile/BUILD.md).
- Browse [issues](https://github.com/smnOSdev/smn-os/issues) or discuss an idea in the [Telegram community](https://t.me/smnOSdev).
- Base mobile changes on `mobile-dev`, not the historical x86_64 `main` branch.

Fork the repository on GitHub, then clone your fork:

```bash
git clone --branch mobile-dev https://github.com/YOUR-USERNAME/smn-os.git
cd smn-os
git switch -c feature/my-change
```

Replace `YOUR-USERNAME` with your own GitHub username.

## Submit changes

1. Keep each change focused; explain why it is needed.
2. Run `make -C mobile/ui/home host test` for mobile shell/runtime changes.
3. Add a regression test when practical.
4. If you can build the ARM64 image, verify the relevant behavior in QEMU.
5. Report what you tested and what remains untested.
6. Open a pull request targeting `mobile-dev`.

Avoid committing build artifacts, local disk images, credentials, personal data or unlicensed assets. Preserve existing license notices. Do not claim hardware support or FPS without measurements.

## Useful bug reports

Include the commit, host environment, QEMU version and launch configuration, expected and observed behavior, steps to reproduce, and relevant logs. Screenshots or screen recordings help with UI issues.

Early contribution ideas include improving build reproducibility, graphics benchmarking, automated tests and documenting the app runtime. Discuss major architecture changes before starting them.

SMN OS is an early development project, so features and interfaces may change.
