#!/usr/bin/env bash
set -euo pipefail

LAB_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
INITRAMFS_DIR="${LAB_ROOT}/build/initramfs"
OUTPUT_IMG="${LAB_ROOT}/build/initramfs.cpio.gz"

BUSYBOX_BIN="$(command -v busybox || true)"
if [[ -z "${BUSYBOX_BIN}" ]]; then
    echo "[build-initramfs] ERROR: busybox not found. Install busybox-static." >&2
    exit 1
fi

rm -rf "${INITRAMFS_DIR}"
mkdir -p "${INITRAMFS_DIR}"/{bin,sbin,etc,proc,sys,dev,tmp,lab,root,usr/bin,usr/sbin}

cp "${BUSYBOX_BIN}" "${INITRAMFS_DIR}/bin/busybox"
chmod 755 "${INITRAMFS_DIR}/bin/busybox"

for cmd in sh ash mount umount insmod rmmod lsmod dmesg cat grep sed awk sleep poweroff reboot uname mkdir ls echo touch rm cp mv head tail wc clear find; do
    ln -sf busybox "${INITRAMFS_DIR}/bin/${cmd}"
done

cat > "${INITRAMFS_DIR}/init" << 'EOF'
#!/bin/sh
export PATH=/bin:/sbin:/usr/bin:/usr/sbin

mount -t proc none /proc
mount -t sysfs none /sys
mount -t devtmpfs none /dev
mount -t tmpfs none /tmp
mount -t debugfs none /sys/kernel/debug 2>/dev/null || true

if ! mount -t 9p -o trans=virtio,version=9p2000.L,ro labshare /lab; then
    echo "[init] ERROR: failed to mount 9p VirtFS share at /lab"
    exec /bin/sh
fi

TARGET=""
for arg in $(cat /proc/cmdline); do
    case "$arg" in
        lab_autorun=*)
            TARGET="${arg#lab_autorun=}"
            ;;
    esac
done

if [ -n "$TARGET" ]; then
    echo "================================================================"
    echo " Rust for Linux Side-by-Side Lab (target: ${TARGET})"
    echo " Kernel: $(uname -srm)"
    echo "================================================================"
    if /bin/sh /lab/scripts/guest-runner.sh "$TARGET"; then
        echo "[LAB-RESULT] PASS"
    else
        echo "[LAB-RESULT] FAIL"
    fi
    poweroff -f
    reboot -f
    exit 0
fi

cat << 'BANNER'
================================================================
 Rust for Linux 横並び学習ラボ - 対話シェル
 Host の rust-for-linux-lab が /lab にマウント済みです
================================================================
 クイックコマンド例:
   /bin/sh /lab/scripts/guest-runner.sh all
   insmod /lab/labs/01_lifecycle/c/c_lifecycle.ko slots=3 fail_at=2
   insmod /lab/labs/01_lifecycle/rust/rust_lifecycle.ko slots=3 fail_at=2
   insmod /lab/labs/03_miscdev/c/c_vault.ko
   insmod /lab/labs/03_miscdev/rust/rust_vault.ko
   /lab/userspace/bin/vault_ctl /dev/c_vault
   /lab/userspace/bin/vault_ctl /dev/rust_vault
   insmod /lab/labs/04_concurrency_ffi/c/c_inspector.ko
   insmod /lab/labs/04_concurrency_ffi/rust/rust_inspector.ko
   /lab/userspace/bin/concurrency_stress /dev/rust_inspector
   dmesg | tail -n 30
 終了方法: poweroff -f  (または Ctrl-A X)
================================================================
BANNER

exec /bin/sh
EOF
chmod 755 "${INITRAMFS_DIR}/init"

(
    cd "${INITRAMFS_DIR}"
    find . -print0 | cpio --null -ov --format=newc 2>/dev/null | gzip -9 > "${OUTPUT_IMG}"
)

ls -lh "${OUTPUT_IMG}"
echo "[build-initramfs] Created ${OUTPUT_IMG}"
