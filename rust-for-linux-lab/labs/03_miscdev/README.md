# Lab 03: キャラクタデバイス (`MiscDevice`)・`kref` vs `Arc`・`UserSlice`

`/dev/c_vault` と `/dev/rust_vault` は、まったく同じ `ioctl` ABI と振る舞いを持つキャラクタデバイスです。同じテストバイナリ `vault_ctl` で両方を検証します。

## 共通 ABI

| コマンド | マクロ定義 | 説明 |
| --- | --- | --- |
| `VAULT_IOC_CLEAR` | `_IO('V', 0x01)` | 共有バッファと加算器をクリア |
| `VAULT_IOC_ADD` | `_IOW('V', 0x02, int64_t)` | 共有加算器に符号付き 64bit 値を加算 |
| `VAULT_IOC_STATS` | `_IOR('V', 0x03, uint64_t[4])` | `[writes, reads, len, accumulator]` を返す |

## 比較ポイント

| 項目 | C (`c_vault.c`) | Rust (`rust_vault.rs`) |
| --- | --- | --- |
| 共有状態の参照カウント | `struct kref` (`kref_get` / `kref_put` / `container_of`) | `Arc<VaultShared>` (`clone()` / 自動 `Drop`) |
| デバイス登録 | `misc_register` + `misc_deregister` | `MiscDeviceRegistration::register` (Drop で自動解除) |
| 仮想関数テーブル | `static const struct file_operations` | `#[vtable] impl MiscDevice for RustVault` |
| FD ごとの状態 | `void *file->private_data` + 手動 `kfree` | `type File = Pin<KBox<VaultSession>>` |
| `read` / `write` | `simple_read_from_buffer` / `copy_from_user` | `iov.simple_read_from_buffer` / `iov.copy_from_iter_vec` |
| `ioctl` コピー | 生 `void __user *` + `copy_{from,to}_user` | `UserSlice::new(UserPtr::from_addr(arg), _IOC_SIZE(cmd))` |

## xv6-riscv との対応（3 者比較: `make -C rust-for-linux-lab diff3 LAB=03`）

- [`../../../kernel/file.h`](../../../kernel/file.h) (`L1-40`): `struct file` が `int ref;` と `short major;` を持ち、`struct devsw { int (*read)(...); int (*write)(...); };` が関数ポインタテーブル（Linux の `struct file_operations` / Rust の `#[vtable] impl MiscDevice` の最小原型）です。
- [`../../../kernel/file.c`](../../../kernel/file.c) (`L47-83`, `L108-149`): `filedup` / `fileclose` で `ftable.lock` 下に `f->ref` を手動増減し、0 になったら後始末します。`c_vault.c` の `kref` を経由して、Rust の `Arc<VaultShared>` がこれを自動かつ `Send`/`Sync` 安全に一般化しています。
- [`../../../kernel/console.c`](../../../kernel/console.c) (`L121-138`): `either_copyout` による生ポインタ境界越えコピーが、Rust では `IovIterDest` / `UserSlice` 型として抽象化されています。

## 実行して確認

```bash
make -C rust-for-linux-lab diff LAB=03
make -C rust-for-linux-lab diff3 LAB=03
make -C rust-for-linux-lab test-lab LAB=03
```

`vault_ctl` は `fd1` で書き込み、`fd2` で読み出して共有状態 (`kref` / `Arc`) が正しく維持されること、2 つの FD から `+42` と `-12` を加算して `acc=30` になること、不正な `ioctl` が `ENOTTY` を返すことを確認します。

## わざと壊してコンパイラに止められる実験

1. `VaultShared` の `state` から `Mutex` を外し、直接 `VaultState` を `Arc` に入れて `open`/`write_iter` から変更してみる
   → `Arc` は共有参照 (`&T`) しか渡さないため、可変アクセスが拒否される。
2. `#[vtable]` を `impl MiscDevice for RustVault` から外してみる
   → Rust の trait 実装と C の `file_operations` テーブル（未実装コールバックの `NULL` 化）が対応付けられずエラーになる。
3. `writer.write::<[u64; 4]>(&stats)` の代わりに、`AsBytes` 未実装の独自 struct を渡してみる
   → 未初期化パディング bytes をユーザ空間へ漏洩させないためコンパイルエラーになる（詳細は Lab 04）。
