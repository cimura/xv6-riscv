// SPDX-License-Identifier: GPL-2.0

//! Lab 04 (Rust): 3-layer FFI anatomy (`bindings::jiffies`), padding-safe
//! `AsBytes` ABI struct, `current!`, `Instant<Monotonic>`, and SMP `SpinLock`.

use kernel::{
    bindings,
    fs::File,
    ioctl::{
        _IOC_SIZE,
        _IOR,
        _IOW, //
    },
    miscdevice::{
        MiscDevice,
        MiscDeviceOptions,
        MiscDeviceRegistration, //
    },
    new_spinlock,
    prelude::*,
    sync::{
        Arc,
        ArcBorrow,
        SpinLock, //
    },
    time::{
        Instant,
        Monotonic, //
    },
    transmute::AsBytes,
    uaccess::{
        UserPtr,
        UserSlice, //
    },
};

/// Example of the 3-layer Rust for Linux abstraction pattern:
///   Layer 1 (C / bindgen): `kernel::bindings::jiffies`
///   Layer 2 (safe wrapper): `raw_jiffies() -> u64` encapsulating the `unsafe` block
///   Layer 3 (driver code): calls `raw_jiffies()` with zero `unsafe`.
#[inline]
fn raw_jiffies() -> u64 {
    // SAFETY: Reading the kernel's volatile `jiffies` tick counter with a
    // volatile read mirrors C's `READ_ONCE(jiffies)` and has no aliasing UB.
    unsafe { core::ptr::read_volatile(&raw const bindings::jiffies) as u64 }
}

/// Userspace/kernel ABI snapshot struct with zero implicit padding.
#[repr(C)]
struct InspectorSnapshot {
    pid: i32,
    tgid: i32,
    hits: u64,
    uptime_ns: u64,
    jiffies_now: u64,
}

// Compile-time layout proof: 4 + 4 + 8 + 8 + 8 == 32 bytes (no padding holes).
const _: () = assert!(core::mem::size_of::<InspectorSnapshot>() == 32);

// SAFETY: `InspectorSnapshot` is `#[repr(C)]`, contains only scalar integer
// fields, has no padding bytes (verified above), and no interior mutability.
unsafe impl AsBytes for InspectorSnapshot {}

const INSPECT_IOC_BUMP: u32 = _IOW::<u64>('I' as u32, 0x01);
const INSPECT_IOC_SNAPSHOT: u32 = _IOR::<InspectorSnapshot>('I' as u32, 0x02);

module! {
    type: RustInspectorModule,
    name: "rust_inspector",
    authors: ["Rust for Linux Lab"],
    description: "Lab 04: Rust FFI wrapper, AsBytes ABI struct, and SMP SpinLock",
    license: "GPL",
}

#[pin_data]
struct RustInspectorModule {
    #[pin]
    _miscdev: MiscDeviceRegistration<RustInspector>,
}

impl kernel::InPlaceModule for RustInspectorModule {
    fn init(_module: &'static ThisModule) -> impl PinInit<Self, Error> {
        let options = MiscDeviceOptions {
            name: c"rust_inspector",
        };

        try_pin_init!(Self {
            // SAFETY: `_miscdev` is stored inside `RustInspectorModule` and
            // dropped on module unload; `mem::forget` is never called on it.
            _miscdev <- unsafe {
                MiscDeviceRegistration::register(
                    options,
                    try_pin_init!(RustInspector {
                        shared: Arc::try_pin_init(
                            try_pin_init!(InspectorShared {
                                hits <- new_spinlock!(0_u64),
                                boot_ref: Instant::now(),
                            }),
                            GFP_KERNEL,
                        )?,
                    }),
                )
            },
        })
        .pin_chain(|_| {
            pr_info!("rust_inspector: registered /dev/rust_inspector\n");
            Ok(())
        })
    }
}

#[pin_data(PinnedDrop)]
struct InspectorShared {
    #[pin]
    hits: SpinLock<u64>,
    boot_ref: Instant<Monotonic>,
}

#[pin_data]
struct RustInspector {
    shared: Arc<InspectorShared>,
}

#[vtable]
impl MiscDevice for RustInspector {
    type File = Arc<InspectorShared>;

    fn open(_file: &File, misc: &MiscDeviceRegistration<Self>) -> Result<Self::File> {
        Ok(misc.shared.clone())
    }

    fn ioctl(me: ArcBorrow<'_, InspectorShared>, _file: &File, cmd: u32, arg: usize) -> Result<isize> {
        let uptr = UserPtr::from_addr(arg);
        let size = _IOC_SIZE(cmd);

        match cmd {
            INSPECT_IOC_BUMP => {
                let mut reader = UserSlice::new(uptr, size).reader();
                let delta = reader.read::<u64>()?;

                let mut hits = me.hits.lock();
                *hits += delta;
            }
            INSPECT_IOC_SNAPSHOT => {
                let hits = *me.hits.lock();
                let task = kernel::current!();
                let snap = InspectorSnapshot {
                    pid: task.pid(),
                    tgid: task.tgid(),
                    hits,
                    uptime_ns: me.boot_ref.elapsed().as_nanos() as u64,
                    jiffies_now: raw_jiffies(),
                };

                let mut writer = UserSlice::new(uptr, size).writer();
                writer.write::<InspectorSnapshot>(&snap)?;
            }
            _ => return Err(ENOTTY),
        }

        Ok(0)
    }
}

#[pinned_drop]
impl PinnedDrop for InspectorShared {
    fn drop(self: Pin<&mut Self>) {
        let final_hits = *self.hits.lock();
        pr_info!("rust_inspector: exit final hits={}\n", final_hits);
    }
}
