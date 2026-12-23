#!/usr/bin/env bash
set -euo pipefail

if [[ "$(uname -s)" != "Linux" ]]; then
    cat >&2 << 'MSG'
[setup-linux] ERROR: Linux v7.4 カーネルのビルドには大文字小文字を区別する Linux 環境が必要です。
macOS では次のコマンドで Docker コンテナ経由のビルド＆検証を行ってください:
  make -C rust-for-linux-lab docker-test
  make -C rust-for-linux-lab docker-shell

なお、コード比較ビューアは macOS / Linux どちらでも python3 だけで即座に動作します:
  make -C rust-for-linux-lab diff LAB=01
  make -C rust-for-linux-lab diff3 LAB=01
MSG
    exit 1
fi

MISSING=()
for tool in clang ld.lld rustc bindgen qemu-system-x86_64; do
    if ! command -v "${tool}" >/dev/null 2>&1; then
        MISSING+=("${tool}")
    fi
done
if [[ "${#MISSING[@]}" -gt 0 ]]; then
    echo "[setup-linux] ERROR: 必要なツールが見つかりません: ${MISSING[*]}" >&2
    echo "[setup-linux] Ubuntu/Debian では次を実行してください: make -C rust-for-linux-lab install-deps" >&2
    exit 1
fi

LAB_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
LINUX_DIR="${LAB_ROOT}/linux"
LINUX_TAG="${LINUX_TAG:-v7.4}"

if [[ ! -d "${LINUX_DIR}/.git" ]]; then
    echo "[setup-linux] Cloning torvalds/linux (${LINUX_TAG})..."
    git clone --depth 1 --branch "${LINUX_TAG}" https://github.com/torvalds/linux.git "${LINUX_DIR}"
else
    echo "[setup-linux] Existing Linux tree found at ${LINUX_DIR}"
fi

echo "[setup-linux] Checking Rust toolchain availability..."
make -C "${LINUX_DIR}" LLVM=1 rustavailable

echo "[setup-linux] Generating x86_64_defconfig..."
make -C "${LINUX_DIR}" LLVM=1 x86_64_defconfig

CFG="${LINUX_DIR}/scripts/config"
CONFIG_FILE="${LINUX_DIR}/.config"

echo "[setup-linux] Tuning .config for fast build, QEMU 9p VirtFS, and CONFIG_RUST=y..."
"${CFG}" --file "${CONFIG_FILE}" \
    -d WERROR \
    -d DRM \
    -d SOUND \
    -d USB_SUPPORT \
    -d WLAN \
    -d WIRELESS \
    -d CFG80211 \
    -d MAC80211 \
    -d RFKILL \
    -d NETFILTER \
    -d ETHERNET \
    -d ATA \
    -d SCSI \
    -d MD \
    -d HID_SUPPORT \
    -d INPUT_JOYSTICK \
    -d INPUT_TABLET \
    -d INPUT_TOUCHSCREEN \
    -d EXT4_FS \
    -d ISO9660_FS \
    -d VFAT_FS \
    -d NFS_FS \
    -d QUOTA \
    -d SECURITY_SELINUX \
    -d AUDIT \
    -d PCCARD \
    -d AGP \
    -d MACINTOSH_DRIVERS \
    -d EEEPC_LAPTOP \
    -d EFI \
    -d HIBERNATION \
    -d SUSPEND \
    -d CPU_FREQ \
    -d AMD_IOMMU \
    -d INTEL_IOMMU \
    -d KPROBES \
    -d DEBUG_INFO_BTF \
    -d MODVERSIONS

"${CFG}" --file "${CONFIG_FILE}" \
    -e SMP \
    -e MODULES \
    -e MODULE_UNLOAD \
    -e BLK_DEV_INITRD \
    -e RD_GZIP \
    -e DEVTMPFS \
    -e DEVTMPFS_MOUNT \
    -e PROC_FS \
    -e SYSFS \
    -e TMPFS \
    -e DEBUG_FS \
    -e SERIAL_8250 \
    -e SERIAL_8250_CONSOLE \
    -e PCI \
    -e VIRTIO \
    -e VIRTIO_PCI \
    -e VIRTIO_CONSOLE \
    -e NET \
    -e NET_9P \
    -e NET_9P_VIRTIO \
    -e 9P_FS \
    -e ACPI \
    -e FUTEX \
    -e MULTIUSER \
    -e BINFMT_ELF \
    -e BINFMT_SCRIPT \
    -e RUST \
    -e SAMPLES \
    -e SAMPLES_RUST \
    -m SAMPLE_RUST_MINIMAL \
    -m SAMPLE_RUST_MISC_DEVICE

echo "[setup-linux] Resolving Kconfig dependencies..."
make -C "${LINUX_DIR}" LLVM=1 olddefconfig

for sym in CONFIG_RUST=y CONFIG_9P_FS=y CONFIG_NET_9P_VIRTIO=y CONFIG_MODULES=y CONFIG_MODULE_UNLOAD=y CONFIG_SMP=y; do
    if ! grep -q "^${sym}$" "${CONFIG_FILE}"; then
        echo "[setup-linux] ERROR: Expected ${sym} in ${CONFIG_FILE}, but it is missing!" >&2
        grep -E "^(CONFIG_RUST|CONFIG_9P_FS|CONFIG_NET_9P|CONFIG_VIRTIO|CONFIG_SAMPLES_RUST|CONFIG_RUST_IS_AVAILABLE|CONFIG_MODVERSIONS|CONFIG_DEBUG_INFO_BTF|CONFIG_RANDSTRUCT|CONFIG_CFI|CONFIG_KASAN)" "${CONFIG_FILE}" >&2 || true
        exit 1
    fi
done

echo "[setup-linux] Building bzImage and modules with -j$(nproc)..."
make -C "${LINUX_DIR}" LLVM=1 -j"$(nproc)" bzImage modules

ls -lh "${LINUX_DIR}/arch/x86/boot/bzImage" "${LINUX_DIR}/samples/rust/rust_minimal.ko" "${LINUX_DIR}/samples/rust/rust_misc_device.ko"
echo "[setup-linux] Done!"
