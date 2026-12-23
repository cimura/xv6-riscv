#!/bin/sh
set -eu

TARGET="${1:-all}"
FAILURES=0

fail() {
    echo "[FAIL] $1"
    FAILURES=$((FAILURES + 1))
}

pass() {
    echo "[PASS] $1"
}

show_recent_dmesg() {
    pattern="$1"
    dmesg | grep -E "$pattern" | tail -n 20 || true
}

run_lab01() {
    echo ""
    echo ">>> LAB 01: Lifecycle, Allocation & Error Unwinding (C goto vs Rust ?/Drop)"

    echo "--- [01/C] normal load (slots=4) & unload ---"
    if insmod /lab/labs/01_lifecycle/c/c_lifecycle.ko slots=4; then
        rmmod c_lifecycle || fail "01/C rmmod failed"
        pass "01/C normal load/unload"
    else
        fail "01/C normal load failed"
    fi

    echo "--- [01/C] simulated error unwinding (slots=4 fail_at=3) ---"
    if insmod /lab/labs/01_lifecycle/c/c_lifecycle.ko slots=4 fail_at=3; then
        fail "01/C fail_at=3 unexpectedly succeeded"
        rmmod c_lifecycle || true
    else
        pass "01/C fail_at=3 returned error and unwound"
    fi
    show_recent_dmesg "c_lifecycle:"

    echo "--- [01/Rust] normal load (slots=4) & unload ---"
    if insmod /lab/labs/01_lifecycle/rust/rust_lifecycle.ko slots=4; then
        rmmod rust_lifecycle || fail "01/Rust rmmod failed"
        pass "01/Rust normal load/unload"
    else
        fail "01/Rust normal load failed"
    fi

    echo "--- [01/Rust] simulated error unwinding (slots=4 fail_at=3) ---"
    if insmod /lab/labs/01_lifecycle/rust/rust_lifecycle.ko slots=4 fail_at=3; then
        fail "01/Rust fail_at=3 unexpectedly succeeded"
        rmmod rust_lifecycle || true
    else
        pass "01/Rust fail_at=3 returned error and ran Drop automatically"
    fi
    show_recent_dmesg "rust_lifecycle:"
}

run_lab02() {
    echo ""
    echo ">>> LAB 02: Pin-Init & Synchronisation (struct mutex/spinlock_t vs #[pin] Mutex/SpinLock)"

    echo "--- [02/C] load & unload ---"
    if insmod /lab/labs/02_pin_sync/c/c_pin_sync.ko; then
        rmmod c_pin_sync || fail "02/C rmmod failed"
        pass "02/C pin/sync load/unload"
    else
        fail "02/C load failed"
    fi
    show_recent_dmesg "c_pin_sync:"

    echo "--- [02/Rust] load & unload ---"
    if insmod /lab/labs/02_pin_sync/rust/rust_pin_sync.ko; then
        rmmod rust_pin_sync || fail "02/Rust rmmod failed"
        pass "02/Rust pin/sync load/unload"
    else
        fail "02/Rust load failed"
    fi
    show_recent_dmesg "rust_pin_sync:"
}

run_lab03() {
    echo ""
    echo ">>> LAB 03: MiscDevice (/dev/c_vault vs /dev/rust_vault)"

    echo "--- [03/C] load, run vault_ctl, unload ---"
    if insmod /lab/labs/03_miscdev/c/c_vault.ko; then
        sleep 0.2
        if /lab/userspace/bin/vault_ctl /dev/c_vault; then
            pass "03/C vault_ctl"
        else
            fail "03/C vault_ctl"
        fi
        rmmod c_vault || fail "03/C rmmod failed"
    else
        fail "03/C load failed"
    fi
    show_recent_dmesg "c_vault:"

    echo "--- [03/Rust] load, run vault_ctl, unload ---"
    if insmod /lab/labs/03_miscdev/rust/rust_vault.ko; then
        sleep 0.2
        if /lab/userspace/bin/vault_ctl /dev/rust_vault; then
            pass "03/Rust vault_ctl"
        else
            fail "03/Rust vault_ctl"
        fi
        rmmod rust_vault || fail "03/Rust rmmod failed"
    else
        fail "03/Rust load failed"
    fi
    show_recent_dmesg "rust_vault:"
}

run_lab04() {
    echo ""
    echo ">>> LAB 04: 3-Layer FFI, AsBytes Padding Safety & SMP Contention"

    echo "--- [04/C] load, run concurrency_stress, unload ---"
    if insmod /lab/labs/04_concurrency_ffi/c/c_inspector.ko; then
        sleep 0.2
        if /lab/userspace/bin/concurrency_stress /dev/c_inspector; then
            pass "04/C concurrency_stress"
        else
            fail "04/C concurrency_stress"
        fi
        rmmod c_inspector || fail "04/C rmmod failed"
    else
        fail "04/C load failed"
    fi
    show_recent_dmesg "c_inspector:"

    echo "--- [04/Rust] load, run concurrency_stress, unload ---"
    if insmod /lab/labs/04_concurrency_ffi/rust/rust_inspector.ko; then
        sleep 0.2
        if /lab/userspace/bin/concurrency_stress /dev/rust_inspector; then
            pass "04/Rust concurrency_stress"
        else
            fail "04/Rust concurrency_stress"
        fi
        rmmod rust_inspector || fail "04/Rust rmmod failed"
    else
        fail "04/Rust load failed"
    fi
    show_recent_dmesg "rust_inspector:"
}

case "$TARGET" in
    01) run_lab01 ;;
    02) run_lab02 ;;
    03) run_lab03 ;;
    04) run_lab04 ;;
    all)
        run_lab01
        run_lab02
        run_lab03
        run_lab04
        ;;
    *)
        echo "Unknown lab target: $TARGET (expected 01|02|03|04|all)" >&2
        exit 1
        ;;
esac

echo ""
if [ "$FAILURES" -ne 0 ]; then
    echo "Summary: ${FAILURES} failure(s)"
    exit 1
fi
echo "Summary: all requested checks passed!"
exit 0
