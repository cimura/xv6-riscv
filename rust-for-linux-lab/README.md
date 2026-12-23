# Rust for Linux 横並び学習ラボ（xv6-riscv 3 者比較対応）

`xv6-riscv` リポジトリに内蔵された、**`xv6-riscv (C)` ⇔ `Linux v7.4 (C)` ⇔ `Rust for Linux v7.4`** の 3 者比較学習環境です。

- **コード比較（`diff` / `diff3`）**: macOS / Linux どちらでも `python3` だけで今すぐ動きます（カーネルビルド不要）。
- **実機ビルド＆QEMU 検証**: Ubuntu/Debian Linux ネイティブ、または同梱の `Dockerfile`（`docker-test` / `docker-shell`）を使って macOS 上でも実行できます。

## アーキテクチャ全体像

```text
+-----------------------------------------------------------------------+
|  User space (/lab/userspace/bin/*)                                    |
|    open / read / write / ioctl  (/dev/c_*, /dev/rust_*)               |
+-----------------------------------+-----------------------------------+
                                    | syscall
+-----------------------------------v-----------------------------------+
|  Linux Kernel (v7.4, LLVM=1, CONFIG_RUST=y)                           |
|                                                                       |
|   [C モジュール]                      [Rust モジュール]                 |
|   c_*.c                              rust_*.rs                        |
|     |                                  |  (unsafe を最小化)            |
|     |                                  v                              |
|     |                         Layer 2: `kernel` クレート               |
|     |                         (KBox, KVec, Mutex, SpinLock, Arc,      |
|     |                          MiscDevice, UserSlice, AsBytes, ...)   |
|     |                                  |  (安全性の不変条件を封印)       |
|     |                                  v                              |
|     |                         Layer 1: `bindings` クレート + helpers.c |
|     |                         (bindgen が C ヘッダから自動生成)         |
|     +----------------------------------+                              |
|                                        v                              |
|                         Linux C コアサブシステム                        |
|                         (slab, mutex, spinlock, miscdevice, VFS, ...) |
+-----------------------------------------------------------------------+
```

## 3 者比較マトリクス（`xv6-riscv` ⇔ `Linux C` ⇔ `Rust for Linux`）

| ラボ | テーマ | xv6-riscv (C) | Linux v7.4 (C) | Rust for Linux v7.4 |
| --- | --- | --- | --- | --- |
| **Lab 01** | 確保・解放・エラー巻き戻し | [`../kernel/kalloc.c`](../kernel/kalloc.c) (`kalloc`/`kfree`), [`../kernel/exec.c`](../kernel/exec.c) (`goto bad;`) | `kzalloc`/`kcalloc`, `goto err_unwind;` | `KBox<T>`, `KVec<T>`, `?` + `Drop` |
| **Lab 02** | ロック・自己参照・移動禁止 | [`../kernel/spinlock.c`](../kernel/spinlock.c), [`../kernel/sleeplock.c`](../kernel/sleeplock.c), [`../kernel/bio.c`](../kernel/bio.c) (`bcache.head`) | `struct mutex` / `spinlock_t` / `struct list_head` | `#[pin_data]`, `#[pin] Mutex<T>`, `SpinLock<T>`, `InPlaceModule` |
| **Lab 03** | 参照カウント・デバイス登録・FD 状態・ユーザコピー | [`../kernel/file.h`](../kernel/file.h), [`../kernel/file.c`](../kernel/file.c) (`filedup`/`fileclose`/`devsw`), [`../kernel/console.c`](../kernel/console.c) (`either_copyout`) | `struct kref`, `misc_register`, `file_operations`, `void *private_data`, `copy_{from,to}_user` | `Arc<T>`, `MiscDeviceRegistration`, `#[vtable] impl MiscDevice`, `type File = Pin<KBox<T>>`, `UserSlice` |
| **Lab 04** | パディング安全性・タスク/時刻・FFI・SMP 競合 | [`../kernel/stat.h`](../kernel/stat.h) (`struct stat` の 4B パディング), [`../kernel/file.c`](../kernel/file.c) (`memset(&st, 0, sizeof(st))`), [`../kernel/trap.c`](../kernel/trap.c) (`tickslock`/`ticks`) | `static_assert`, `current`, `ktime_get_ns()`, `READ_ONCE(jiffies)`, `spin_lock` | `const _: () = assert!(...)`, `AsBytes`, `kernel::current!()`, `Instant<Monotonic>`, `raw_jiffies()` (3 層 FFI), `SpinLock<u64>` |

## C ⇔ Rust 対訳チートシート

| 概念 | C での書き方 | Rust for Linux (`v7.4`) | ポイント |
| --- | --- | --- | --- |
| モジュール定義 | `module_init` / `module_exit` / `MODULE_*` | `module! { ... }` + `impl Module` / `InPlaceModule` | メタデータ・パラメータも型付き宣言 |
| ヒープ確保 | `kzalloc` / `kcalloc` / `kfree` | `KBox<T>` / `KVec<T>` / `KVVec<T>` (`GFP_KERNEL`) | 所有権と `Drop` で解放漏れを防止 |
| 失敗時巻き戻し | `goto err_unwind;` | `?` 演算子 + `Drop` | 部分的に確保した資源を自動逆順解放 |
| 自己参照ロック | `struct mutex` + `mutex_init()` | `#[pin] Mutex<T>` + `new_mutex!()` | `Pin` でメモリ移動禁止、データとロックを結合 |
| スピンロック | `spinlock_t` + `spin_lock_init()` | `#[pin] SpinLock<T>` + `new_spinlock!()` | ガード生存中しか中身に触れない |
| 共有参照カウント | `struct kref` (`kref_get`/`kref_put`) | `Arc<T>` / `ARef<T>` | 参照数 0 で自動解放・`Send`/`Sync` 検証 |
| misc キャラクタデバイス | `misc_register` + `struct file_operations` | `MiscDeviceRegistration` + `#[vtable] impl MiscDevice` | コールバック表とライフタイムを型で保証 |
| FD ごとの状態 | `void *file->private_data` | `type File = Pin<KBox<Session>>` | `void*` キャスト不要、close 時に `Drop` |
| ユーザ空間コピー | `copy_from_user` / `copy_to_user` | `UserSliceReader::read::<T>()` / `UserSliceWriter::write::<T>()` | `FromBytes`/`AsBytes` でパディング漏洩防止 |
| I/O バッファ | `simple_read_from_buffer` | `IovIterDest::simple_read_from_buffer` / `IovIterSource::copy_from_iter_vec` | スライス境界チェックを内包 |
| 生 C FFI | 直接マクロ/グローバル変数参照 | `kernel::bindings::*` を安全な関数でラップ | `unsafe` を 1 箇所に閉じ込める |

## ディレクトリ構成

```text
rust-for-linux-lab/
├── Dockerfile                # macOS / 非 Ubuntu 向けビルド＆QEMU 実行コンテナ
├── Makefile                  # diff / diff3 / install-deps / test / qemu / docker-* / lsp
├── linux/                    # Linux v7.4 ソース＆ビルドツリー (.gitignore 対象)
├── build/                    # initramfs イメージ生成先 (.gitignore 対象)
├── scripts/
│   ├── setup-linux.sh        # v7.4 クローン・config 最適化・bzImage/modules ビルド
│   ├── build-initramfs.sh    # BusyBox 最小 initramfs 生成 (9p /lab マウント対応)
│   ├── run-qemu.sh           # QEMU TCG (-smp 2) 起動＆自動テスト判定
│   ├── guest-runner.sh       # ゲスト内での C/Rust 横並び検証スクリプト
│   └── side-by-side.py       # 2 カラム (diff) / 3 カラム (diff3) 比較ビューア
├── userspace/                # 静的リンクの検証用バイナリ (vault_ctl, concurrency_stress)
└── labs/
    ├── 01_lifecycle/         # メタデータ・ヒープ確保・goto vs ?/Drop
    ├── 02_pin_sync/          # 自己参照ロック・#[pin_data]・InPlaceModule
    ├── 03_miscdev/           # /dev/{c,rust}_vault・kref vs Arc・UserSlice
    └── 04_concurrency_ffi/   # 3層 FFI・AsBytes パディング安全性・SMP 競合検証
```

## 基本ワークフロー（`xv6-riscv/` ルートから実行）

### 1. まずはそのままコード比較（Linux / macOS 共通、`python3` のみ）

```bash
# Linux C vs Rust の 2 カラム表示
make -C rust-for-linux-lab diff LAB=01

# xv6-riscv C vs Linux C vs Rust の 3 カラム表示
make -C rust-for-linux-lab diff3 LAB=01
make -C rust-for-linux-lab diff3 LAB=02
make -C rust-for-linux-lab diff3 LAB=03
make -C rust-for-linux-lab diff3 LAB=04
```

### 2. 実機ビルド＆QEMU 実行 — Ubuntu/Debian Linux の場合

```bash
make -C rust-for-linux-lab install-deps   # 初回のみ
make -C rust-for-linux-lab setup-linux    # 初回のみ (Linux v7.4 クローン & ビルド)
make -C rust-for-linux-lab test           # 全 4 ラボを QEMU (-smp 2) で自動比較検証
make -C rust-for-linux-lab test-lab LAB=03
make -C rust-for-linux-lab qemu           # 対話シェル (/lab に 9p マウント済み)
make -C rust-for-linux-lab modules        # .ko のみ高速リビルド
make -C rust-for-linux-lab lsp            # rust-project.json / compile_commands.json 生成
```

### 3. 実機ビルド＆QEMU 実行 — macOS / Docker の場合

```bash
make -C rust-for-linux-lab docker-test    # コンテナ内で setup-linux + 全ラボ QEMU テスト
make -C rust-for-linux-lab docker-shell   # コンテナ内の対話シェルを開く
```

## `linux/rust/kernel/` の読み方ガイド

各ラボで気になった型・マクロの実装は、`setup-linux` 後に `rust-for-linux-lab/linux/rust/kernel/` を直接読むと理解が一気に深まります。

- Lab 01: `linux/rust/kernel/alloc/kbox.rs`, `linux/rust/kernel/alloc/kvec.rs`, `linux/rust/kernel/module_param.rs`, `linux/rust/macros/module.rs`
- Lab 02: `linux/rust/pin-init/src/lib.rs`, `linux/rust/kernel/sync/lock/mutex.rs`, `linux/rust/kernel/sync/lock/spinlock.rs`
- Lab 03: `linux/rust/kernel/miscdevice.rs`, `linux/rust/kernel/sync/arc.rs`, `linux/rust/kernel/uaccess.rs`, `linux/rust/kernel/iov.rs`
- Lab 04: `linux/rust/kernel/transmute.rs`, `linux/rust/kernel/task.rs`, `linux/rust/kernel/time.rs`, `linux/rust/bindings/lib.rs`
