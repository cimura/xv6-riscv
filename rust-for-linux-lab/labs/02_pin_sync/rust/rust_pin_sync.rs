// SPDX-License-Identifier: GPL-2.0

//! Lab 02 (Rust): Address-sensitive locks with `#[pin_data]`, `InPlaceModule`,
//! `Mutex<T>`, and `SpinLock<T>`.

use kernel::{
    new_mutex,
    new_spinlock,
    prelude::*,
    sync::{
        Mutex,
        SpinLock, //
    },
};

module! {
    type: RustPinSync,
    name: "rust_pin_sync",
    authors: ["Rust for Linux Lab"],
    description: "Lab 02: Rust pin-init, Mutex<T>, and SpinLock<T>",
    license: "GPL",
}

struct Ledger {
    balance: i64,
    tx_count: u32,
}

/// Because `struct mutex` and `spinlock_t` are initialized in place and
/// `struct mutex` embeds a self-referential `list_head`, Rust models them
/// as pinned data wrapped around the exact data they protect.
#[pin_data(PinnedDrop)]
struct RustPinSync {
    #[pin]
    ledger: Mutex<Ledger>,
    #[pin]
    fast_hits: SpinLock<u64>,
}

impl RustPinSync {
    fn apply_tx(&self, delta: i64) -> Result {
        // Data cannot be touched without acquiring the lock guard!
        {
            let mut guard = self.ledger.lock();
            guard.balance += delta;
            guard.tx_count += 1;
        } // MutexGuard automatically unlocks at scope end.

        {
            let mut hits = self.fast_hits.lock();
            *hits += 1;
        } // SpinLockGuard automatically unlocks at scope end.

        Ok(())
    }
}

impl kernel::InPlaceModule for RustPinSync {
    fn init(_module: &'static ThisModule) -> impl PinInit<Self, Error> {
        pr_info!("rust_pin_sync: initializing pinned module in place\n");

        try_pin_init!(Self {
            ledger <- new_mutex!(Ledger {
                balance: 0,
                tx_count: 0,
            }),
            fast_hits <- new_spinlock!(0_u64),
        })
        .pin_chain(|me| {
            let me = me.into_ref();
            me.apply_tx(100)?;
            me.apply_tx(50)?;
            me.apply_tx(-30)?;

            let guard = me.ledger.lock();
            let hits = *me.fast_hits.lock();
            pr_info!(
                "rust_pin_sync: init complete balance={} tx_count={} hits={}\n",
                guard.balance,
                guard.tx_count,
                hits
            );
            Ok(())
        })
    }
}

#[pinned_drop]
impl PinnedDrop for RustPinSync {
    fn drop(self: Pin<&mut Self>) {
        let guard = self.ledger.lock();
        pr_info!(
            "rust_pin_sync: exit balance={} tx_count={}\n",
            guard.balance,
            guard.tx_count
        );
    }
}
