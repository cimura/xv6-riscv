// SPDX-License-Identifier: GPL-2.0

//! Lab 01 (Rust): Module metadata, parameters, heap allocation, and RAII unwinding.

use kernel::prelude::*;

module! {
    type: RustLifecycle,
    name: "rust_lifecycle",
    authors: ["Rust for Linux Lab"],
    description: "Lab 01: Rust lifecycle, heap allocation, and RAII unwinding",
    license: "GPL",
    params: {
        slots: i32 {
            default: 3,
            description: "Number of heap slots to allocate (1..16)",
        },
        fail_at: i32 {
            default: 0,
            description: "1-based step index to simulate failure (0 = succeed)",
        },
    },
}

struct SlotItem {
    id: i32,
    magic: u64,
}

impl Drop for SlotItem {
    fn drop(&mut self) {
        pr_info!(
            "rust_lifecycle: drop freeing slot {} (magic={:#x})\n",
            self.id,
            self.magic
        );
    }
}

struct RustLifecycle {
    _items: KVec<KBox<SlotItem>>,
}

impl kernel::Module for RustLifecycle {
    fn init(_module: &'static ThisModule) -> Result<Self> {
        let slots = module_parameters::slots.value();
        let fail_at = module_parameters::fail_at.value();

        pr_info!("rust_lifecycle: init (slots={}, fail_at={})\n", slots, fail_at);

        if !(1..=16).contains(&slots) {
            pr_err!("rust_lifecycle: slots must be in 1..16\n");
            return Err(EINVAL);
        }

        let mut items = KVec::with_capacity(slots as usize, GFP_KERNEL)?;

        for i in 0..slots {
            if fail_at > 0 && (i + 1) == fail_at {
                pr_warn!("rust_lifecycle: simulated failure at step {}\n", i + 1);
                // No `goto err_unwind`: returning Err automatically drops `items`,
                // which drops every `KBox<SlotItem>` pushed so far.
                return Err(EINVAL);
            }

            let magic = 0x5255_5354_0000_u64 + i as u64;
            let item = KBox::new(SlotItem { id: i, magic }, GFP_KERNEL)?;
            pr_info!(
                "rust_lifecycle: allocated slot {} (magic={:#x})\n",
                item.id,
                item.magic
            );
            items.push(item, GFP_KERNEL)?;
        }

        pr_info!("rust_lifecycle: ready with {} slot(s)\n", items.len());
        Ok(Self { _items: items })
    }
}

impl Drop for RustLifecycle {
    fn drop(&mut self) {
        // Note: `_items` is dropped right after `RustLifecycle::drop` returns.
        pr_info!(
            "rust_lifecycle: exit complete (releasing {} slot(s))\n",
            self._items.len()
        );
    }
}
