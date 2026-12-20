from pathlib import Path

p = Path.home() / "smn-os/rootfs/init"
text = p.read_text()

if "SMN_DATA" in text:
    print("SKIP: rootfs/init already patched for SMN_DATA")
    raise SystemExit(0)

old_block = """if [ -b /dev/vda ]; then
  mkdir -p /mnt/data
  if ! grep -q " /mnt/data " /proc/mounts; then
    if mount -t ext4 /dev/vda /mnt/data 2>/dev/null; then
      echo "smn: mounted /dev/vda on /mnt/data"
    if [ -x /bin/smn-log ]; then
      /bin/smn-log "boot: mounted /dev/vda on /mnt/data" >/dev/null 2>&1 || true
    fi
    else
      echo "smn: warn - failed to mount /dev/vda"
    fi
  fi
fi"""

new_block = """DATA_DEV=""
for cand in /dev/disk/by-label/SMN_DATA /dev/sda2 /dev/sdb2 /dev/vda; do
  if [ -b "$cand" ]; then
    DATA_DEV="$cand"
    break
  fi
done

if [ -z "$DATA_DEV" ] && command -v blkid >/dev/null 2>&1; then
  DATA_DEV="$(blkid -L SMN_DATA 2>/dev/null || true)"
fi

if [ -n "$DATA_DEV" ]; then
  mkdir -p /mnt/data
  if ! grep -q " /mnt/data " /proc/mounts; then
    if mount -t ext4 "$DATA_DEV" /mnt/data 2>/dev/null; then
      echo "smn: mounted $DATA_DEV on /mnt/data"
      if command -v smn-log >/dev/null 2>&1; then
        smn-log "boot: mounted $DATA_DEV on /mnt/data" >/dev/null 2>&1 || true
      fi
    else
      echo "smn: warn - failed to mount $DATA_DEV"
    fi
  fi
fi"""

if old_block in text:
    p.write_text(text.replace(old_block, new_block, 1))
    print("OK: patched rootfs/init for USB label lookup")
else:
    raise SystemExit("ERROR: old_block not matched (check rootfs/init mount block)")
