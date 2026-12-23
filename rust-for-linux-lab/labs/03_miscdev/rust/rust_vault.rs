// SPDX-License-Identifier: GPL-2.0

//! Lab 03 (Rust): miscdevice `/dev/rust_vault` with `Arc<T>`, `Mutex<T>`,
//! per-fd `VaultSession`, `read_iter`/`write_iter`, and `ioctl` via `UserSlice`.

use kernel::{
    fs::{
        File,
        Kiocb, //
    },
    ioctl::{
        _IO,
        _IOC_SIZE,
        _IOR,
        _IOW, //
    },
    iov::{
        IovIterDest,
        IovIterSource, //
    },
    miscdevice::{
        MiscDevice,
        MiscDeviceOptions,
        MiscDeviceRegistration, //
    },
    new_mutex,
    prelude::*,
    sync::{
        Arc,
        Mutex, //
    },
    uaccess::{
        UserPtr,
        UserSlice, //
    },
};

const MAX_VAULT_LEN: usize = 4096;

const VAULT_IOC_CLEAR: u32 = _IO('V' as u32, 0x01);
const VAULT_IOC_ADD: u32 = _IOW::<i64>('V' as u32, 0x02);
const VAULT_IOC_STATS: u32 = _IOR::<[u64; 4]>('V' as u32, 0x03);

module! {
    type: RustVaultModule,
    name: "rust_vault",
    authors: ["Rust for Linux Lab"],
    description: "Lab 03: Rust miscdevice vault with Arc and MiscDevice",
    license: "GPL",
}

#[pin_data]
struct RustVaultModule {
    #[pin]
    _miscdev: MiscDeviceRegistration<RustVault>,
}

impl kernel::InPlaceModule for RustVaultModule {
    fn init(_module: &'static ThisModule) -> impl PinInit<Self, Error> {
        let options = MiscDeviceOptions {
            name: c"rust_vault",
        };

        try_pin_init!(Self {
            // SAFETY: `_miscdev` is held inside `RustVaultModule` and dropped
            // when the module unloads; `mem::forget` is never called on it.
            _miscdev <- unsafe {
                MiscDeviceRegistration::register(
                    options,
                    try_pin_init!(RustVault {
                        shared: Arc::try_pin_init(
                            try_pin_init!(VaultShared {
                                state <- new_mutex!(VaultState {
                                    buf: KVVec::new(),
                                    total_writes: 0,
                                    total_reads: 0,
                                    accumulator: 0,
                                    next_session_id: 0,
                                }),
                            }),
                            GFP_KERNEL,
                        )?,
                    }),
                )
            },
        })
        .pin_chain(|_| {
            pr_info!("rust_vault: registered /dev/rust_vault\n");
            Ok(())
        })
    }
}

struct VaultState {
    buf: KVVec<u8>,
    total_writes: u64,
    total_reads: u64,
    accumulator: i64,
    next_session_id: u64,
}

#[pin_data]
struct VaultShared {
    #[pin]
    state: Mutex<VaultState>,
}

#[pin_data]
struct RustVault {
    shared: Arc<VaultShared>,
}

/// Per-open-file state (replaces C's untyped `void *file->private_data`).
#[pin_data(PinnedDrop)]
struct VaultSession {
    shared: Arc<VaultShared>,
    session_id: u64,
    #[pin]
    ops_count: Mutex<u64>,
}

#[vtable]
impl MiscDevice for RustVault {
    type File = Pin<KBox<VaultSession>>;

    fn open(_file: &File, misc: &MiscDeviceRegistration<Self>) -> Result<Self::File> {
        let shared = misc.shared.clone();
        let session_id = {
            let mut state = shared.state.lock();
            state.next_session_id += 1;
            state.next_session_id
        };

        pr_info!("rust_vault: open session={}\n", session_id);

        KBox::try_pin_init(
            try_pin_init!(VaultSession {
                shared,
                session_id,
                ops_count <- new_mutex!(0_u64),
            }),
            GFP_KERNEL,
        )
    }

    fn read_iter(mut kiocb: Kiocb<'_, Self::File>, iov: &mut IovIterDest<'_>) -> Result<usize> {
        let me = kiocb.file();
        let mut state = me.shared.state.lock();
        state.total_reads += 1;
        *me.ops_count.lock() += 1;

        let read = iov.simple_read_from_buffer(kiocb.ki_pos_mut(), &state.buf)?;
        Ok(read)
    }

    fn write_iter(mut kiocb: Kiocb<'_, Self::File>, iov: &mut IovIterSource<'_>) -> Result<usize> {
        if iov.len() > MAX_VAULT_LEN {
            return Err(EINVAL);
        }

        let me = kiocb.file();
        let mut state = me.shared.state.lock();
        state.buf.clear();
        let len = iov.copy_from_iter_vec(&mut state.buf, GFP_KERNEL)?;
        state.total_writes += 1;
        *me.ops_count.lock() += 1;
        *kiocb.ki_pos_mut() = 0;

        Ok(len)
    }

    fn ioctl(me: Pin<&VaultSession>, _file: &File, cmd: u32, arg: usize) -> Result<isize> {
        let uptr = UserPtr::from_addr(arg);
        let size = _IOC_SIZE(cmd);

        match cmd {
            VAULT_IOC_CLEAR => {
                let mut state = me.shared.state.lock();
                state.buf.clear();
                state.accumulator = 0;
                *me.ops_count.lock() += 1;
            }
            VAULT_IOC_ADD => {
                let mut reader = UserSlice::new(uptr, size).reader();
                let delta = reader.read::<i64>()?;
                let mut state = me.shared.state.lock();
                state.accumulator += delta;
                *me.ops_count.lock() += 1;
            }
            VAULT_IOC_STATS => {
                let stats: [u64; 4] = {
                    let state = me.shared.state.lock();
                    *me.ops_count.lock() += 1;
                    [
                        state.total_writes,
                        state.total_reads,
                        state.buf.len() as u64,
                        state.accumulator as u64,
                    ]
                };
                // `[u64; 4]` implements `AsBytes` with zero padding, preventing
                // accidental kernel stack leaks.
                let mut writer = UserSlice::new(uptr, size).writer();
                writer.write::<[u64; 4]>(&stats)?;
            }
            _ => return Err(ENOTTY),
        }

        Ok(0)
    }
}

#[pinned_drop]
impl PinnedDrop for VaultSession {
    fn drop(self: Pin<&mut Self>) {
        let ops = *self.ops_count.lock();
        pr_info!(
            "rust_vault: close session={} (ops={})\n",
            self.session_id,
            ops
        );
    }
}
