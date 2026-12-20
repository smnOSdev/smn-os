# SMN OS — Состояние проекта (v0.5)

## Структура
- `kernel/` — исходники и сборка ядра Linux 6.6.0
- `busybox/` — минимальный userspace
- `rootfs/` — файловая система initramfs (`/init` обновлён до v0.5)
- `images/` — образы дисков (`disk.img` для QEMU)
- `scripts/` — скрипты запуска и патчинга
- `docs/` — документация (`v0.3-qemu.md`, `v0.4-storage.md`, `state.md`)
- `build-arm64/` / `build-x86_64/` — артефакты сборок под обе архитектуры

## Что работает в v0.5
- Загрузка Linux 6.6.0 + `initramfs.cpio.gz` до шелла `@smn-os:/#` в QEMU (`aarch64`, `-M virt -cpu cortex-a53`).
- Чистая гигиена `/init`:
  - `/dev/pts` (`devpts rw,relatime,mode=600,ptmxmode=000`)
  - `/tmp` (`tmpfs rw,nosuid,nodev,relatime,size=65536k`)
  - `/mnt/data` (`ext4 rw,nosuid,nodev,noatime` с автопоиском раздела по метке `SMN_DATA`, `/dev/sda2`, `/dev/sdb2`, `/dev/vda`).
- Сеть: поднятие `lo` и `eth0` (с попыткой `udhcpc`).
- Сборка x86_64 готова к проверке на тестовой флешке 32 ГБ.

## Команда запуска ARM64 в QEMU
`~/smn-os/scripts/run.sh`

## Следующий шаг
Проверка обновлённого `initramfs` (`SMN OS v0.5`) на реальном железе с USB-флешки 32 ГБ (x86_64).
