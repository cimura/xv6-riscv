# Lab 01: モジュールライフサイクル・ヒープ確保・エラー巻き戻し

`labs/01_lifecycle/c/c_lifecycle.c` と `labs/01_lifecycle/rust/rust_lifecycle.rs` を比較し、カーネルモジュールの初期化・パラメータ・ヒープ確保・異常終了時の巻き戻しの違いを学びます。

## 比較ポイント

| 項目 | C (`c_lifecycle.c`) | Rust (`rust_lifecycle.rs`) |
| --- | --- | --- |
| メタデータ & エントリ | `module_init`, `module_exit`, `MODULE_LICENSE` | `module! { ... }` + `impl kernel::Module` + `impl Drop` |
| モジュール引数 | `module_param(slots, int, 0444)` | `params: { slots: i32 { default: 3, ... } }` |
| 引数の読み取り | グローバル `slots` を直接参照 | `module_parameters::slots.value()` |
| ヒープ確保 | `kcalloc` / `kzalloc` (失敗時 `NULL` チェック) | `KVec::with_capacity` / `KBox::new` (`?` で伝播) |
| 失敗時の巻き戻し | `goto err_unwind;` + `free_slots_reverse(i)` | `return Err(EINVAL);` だけで `items` が自動 `Drop` |
| 終了時の解放 | `c_lifecycle_exit` で逆順 `kfree` | `RustLifecycle::drop` 後に `_items` が自動 `Drop` |

## xv6-riscv との対応（3 者比較: `make -C rust-for-linux-lab diff3 LAB=01`）

- [`../../../kernel/kalloc.c`](../../../kernel/kalloc.c) (`L47-82`): 物理 4KB ページを `kalloc()` / `kfree()` で手動管理し、失敗時は `0` (`NULL`) を返します。解放忘れも二重解放も型では防げません。
- [`../../../kernel/exec.c`](../../../kernel/exec.c) (`L115-150`): `pagetable` や `ip` の途中失敗を `goto bad;` に集約し、手作業で `proc_freepagetable` / `iunlockput` / `end_op` を巻き戻します。これは `c_lifecycle.c` の `goto err_unwind;` とまったく同じ設計です。
- Rust 版 `rust_lifecycle.rs` では `KBox<SlotItem>` と `KVec` の所有権＋`Drop` がこの巻き戻しをコンパイル時に合成するため、`goto` ラベルそのものが不要になります。

## 実行して確認

```bash
make -C rust-for-linux-lab diff LAB=01
make -C rust-for-linux-lab diff3 LAB=01
make -C rust-for-linux-lab test-lab LAB=01
```

`fail_at=3` でロードすると、C は手動の `free_slots_reverse(i)` を通り、Rust は一切の `goto` なしで既に `items` へ `push` された `slot 0` と `slot 1` の `SlotItem::drop` が自動的に呼ばれることを `dmesg` で確認できます。

## わざと壊してコンパイラに止められる実験

1. `rust_lifecycle.rs` の `KBox::new(..., GFP_KERNEL)?` から `?` を外してみる
   → `Result` を無視できないため、`items.push` の型不一致でコンパイルエラーになる。
2. `init` 内で `items` を `Self { _items: items }` へ渡した後に `items.len()` へアクセスしてみる
   → 所有権移動 (`use of moved value`) としてコンパイル時に拒否される。
3. `KVec::push` の第 2 引数 `GFP_KERNEL` を確認し、標準 Rust の `Vec::push` と違い「カーネルでは割り当て失敗も実行コンテキスト指定も必須」であることを意識してみる。
