#!/usr/bin/env bash
set -euo pipefail

LAB_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BZIMAGE="${LAB_ROOT}/linux/arch/x86/boot/bzImage"
INITRD="${LAB_ROOT}/build/initramfs.cpio.gz"

AUTORUN=""
TIMEOUT_SEC="${QEMU_TIMEOUT:-120}"

while [[ $# -gt 0 ]]; do
    case "$1" in
        --autorun)
            AUTORUN="${2:-all}"
            shift 2
            ;;
        --timeout)
            TIMEOUT_SEC="$2"
            shift 2
            ;;
        *)
            echo "Usage: $0 [--autorun 01|02|03|04|all] [--timeout seconds]" >&2
            exit 1
            ;;
    esac
done

if [[ ! -f "${BZIMAGE}" ]]; then
    echo "[run-qemu] ERROR: Missing ${BZIMAGE}. Run 'make setup-linux' first." >&2
    exit 1
fi
if [[ ! -f "${INITRD}" ]]; then
    echo "[run-qemu] ERROR: Missing ${INITRD}. Run 'make initramfs' first." >&2
    exit 1
fi

APPEND="console=ttyS0 panic=-1 quiet"
if [[ -n "${AUTORUN}" ]]; then
    APPEND="${APPEND} lab_autorun=${AUTORUN}"
fi

QEMU_CMD=(
    qemu-system-x86_64
    -accel tcg,thread=multi
    -cpu max
    -smp 2
    -m 512M
    -nographic
    -no-reboot
    -kernel "${BZIMAGE}"
    -initrd "${INITRD}"
    -virtfs "local,path=${LAB_ROOT},mount_tag=labshare,security_model=none,multidevs=remap,id=labshare"
    -append "${APPEND}"
)

if [[ -n "${AUTORUN}" ]]; then
    LOG_FILE="$(mktemp)"
    trap 'rm -f "${LOG_FILE}"' EXIT

    set +e
    timeout "${TIMEOUT_SEC}" "${QEMU_CMD[@]}" 2>&1 | tee "${LOG_FILE}"
    QEMU_RC="${PIPESTATUS[0]}"
    set -e

    if [[ "${QEMU_RC}" -ne 0 ]]; then
        echo "[run-qemu] ERROR: QEMU exited with status ${QEMU_RC}" >&2
        exit "${QEMU_RC}"
    fi
    if ! tr -d '\r' < "${LOG_FILE}" | grep -q '^\[LAB-RESULT\] PASS$'; then
        echo "[run-qemu] ERROR: Guest did not report [LAB-RESULT] PASS" >&2
        exit 1
    fi
    exit 0
else
    exec "${QEMU_CMD[@]}"
fi
