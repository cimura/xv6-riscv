# Lab 02: 自己参照ロック・`PinInit`・`Mutex<T>` / `SpinLock<T>`

Linux カーネルの `struct mutex` は内部に自己参照リンクリストやアドレス依存の不変条件を持つため、初期化後にメモリ上で移動 (move) させるとポインタが壊れます。`labs/02_pin_sync` ではこの性質を C と Rust で横並び比較します。

## 比較ポイント

| 項目 | C (`c_pin_sync.c`) | Rust (`rust_pin_sync.rs`) |
| --- | --- | --- |
| ロック対象の紐付け | コメントと人間の規律のみ | `Mutex<Ledger>` / `SpinLock<u64>` の型で強制 |
| 移動禁止 | 制約なし（値コピーすれば即バグ） | `#[pin_data]` + `#[pin]` + `InPlaceModule` |
| 初期化手順 | `kzalloc` → `mutex_init()` → 使用 | `try_pin_init! { ledger <- new_mutex!(...) }` |
| 初期化直後の操作 | そのままポインタ渡し | `.pin_chain(\|me\| { ... })` で in-place 完了後に参照 |
| アンロック忘れ防止 | `mutex_unlock` / `spin_unlock` を手動呼び出し | ガード (`MutexGuard` / `SpinLockGuard`) のスコープ終了で自動解放 |
| 後片付け | `mutex_destroy` + `kfree` | `#[pinned_drop] impl PinnedDrop` |

## xv6-riscv との対応（3 者比較: `make -C rust-for-linux-lab diff3 LAB=02`）

- [`../../../kernel/spinlock.c`](../../../kernel/spinlock.c) (`L11-76`): `acquire(&lk)` / `release(&lk)` は `push_off()` と `__atomic_exchange_n` (`amoswap.w.aq`) / `__atomic_store_n` で排他制御しますが、`lk` がどのデータを守るかは型に現れません。
- [`../../../kernel/sleeplock.c`](../../../kernel/sleeplock.c) (`L12-45`): スリープ可能なロックで、`linux` の `struct mutex` に対応します（`release` 忘れは実行時デッドロック）。
- [`../../../kernel/bio.c`](../../../kernel/bio.c) (`L35-52`): `bcache.head.prev = &bcache.head; bcache.head.next = &bcache.head;` という **まさに自己参照ポインタ** を使っています。初期化後に `bcache` を別アドレスへコピーすれば即座にリストが壊れます。
- Rust 版では `#[pin_data]` + `#[pin]` + `InPlaceModule` が「初期化後に移動しない」ことと、`MutexGuard` / `SpinLockGuard` が「必ずロックしてアクセスし、スコープ脱出で必ず解放する」ことを型で強制します。

## 実行して確認

```bash
make -C rust-for-linux-lab diff LAB=02
make -C rust-for-linux-lab diff3 LAB=02
make -C rust-for-linux-lab test-lab LAB=02
```

C 版の `dmesg` では Linux `v7.4` の `struct mutex`（内部実装は従来の `wait_list` から `first_waiter` に刷新されたものの、`mutex_types.h` 上でコピー/移動禁止）のアドレスと、あわせて典型的な自己参照構造 `struct list_head anchor` の `&state->anchor == state->anchor.next` (`self_ref=1`) が出力され、移動禁止不変条件の必要性を確認できます。

## わざと壊してコンパイラに止められる実験

1. `rust_pin_sync.rs` で `#[pin]` を `ledger` フィールドから外してみる
   → `Mutex<Ledger>` は `!Unpin` かつ `pin-init` 必須なのでコンパイルエラーになる。
2. `apply_tx` 内で `self.ledger.lock()` を呼ばずに `self.ledger.balance += delta` と書いてみる
   → `Mutex<T>` の中身にはガード経由でしかアクセスできないため拒否される。
3. `RustPinSync` を `impl kernel::Module`（値で返す初期化）に変更してみる
   → `Mutex<Ledger>` をスタック上に作って返すことができないためコンパイルエラーになる。
