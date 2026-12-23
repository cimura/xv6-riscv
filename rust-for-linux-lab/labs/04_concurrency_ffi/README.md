# Lab 04: 3 層 FFI 解剖・`AsBytes` パディング安全性・SMP 競合検証

最後のラボでは、Rust for Linux が C カーネルと接続される **3 層構造** と、ユーザ空間 ABI 構造体の **パディング情報漏洩防止**、そして QEMU `-smp 2` 下での **4 スレッド × 1,000 回同時更新** を体験します。

## 3 層 FFI パターン (`raw_jiffies`)

```text
Layer 1 (C / bindgen):  kernel::bindings::jiffies
Layer 2 (safe wrapper): fn raw_jiffies() -> u64 { unsafe { core::ptr::read_volatile(&raw const bindings::jiffies) as u64 } }
Layer 3 (driver):       jiffies_now: raw_jiffies()  // unsafe ゼロ！
```

ドライバ本体に `unsafe` を散らばらせず、Layer 2 に `// SAFETY:` コメント付きの不変条件を閉じ込めるのが Rust for Linux の基本設計です。

## パディング漏洩と `AsBytes`

C で例えば次のような構造体を定義して `copy_to_user` に渡すと、`pid` の後ろの **4 バイトの未初期化スタックパディング** がユーザ空間へ漏洩するリスクがあります（`= {0}` 初期化忘れや `memcpy` 由来）。

```c
struct leaky {
    int pid;   // 4 bytes
               // 4 bytes padding! (カーネルスタックの残骸が漏れる恐れ)
    u64 hits;  // 8 bytes
};
```

本ラボでは `s32 pid; s32 tgid; u64 hits; u64 uptime_ns; u64 jiffies_now;` の計 32 バイトでパディングゼロを `static_assert` (C) / `const _: () = assert!(...)` (Rust) でコンパイル時証明し、Rust 側では `unsafe impl AsBytes for InspectorSnapshot {}` を付与しています。

## xv6-riscv との対応（3 者比較: `make -C rust-for-linux-lab diff3 LAB=04`）

- [`../../../kernel/stat.h`](../../../kernel/stat.h) (`L1-11`): `struct stat` は `int dev` (4B) + `uint ino` (4B) + `short type` (2B) + `short nlink` (2B) = 12B の直後に `uint64 size` (8B align) があるため、**4 バイトの暗黙パディング** を持っています！
- [`../../../kernel/file.c`](../../../kernel/file.c) (`L88-103`): そのため `filestat()` は `copyout` 前に `memset(&st, 0, sizeof(st));` を**人間が忘れずに呼ぶ**ことでカーネルスタック漏洩を防いでいます。Rust の `AsBytes` トレイトは、この種の注意義務をコンパイル時契約に引き上げます。
- [`../../../kernel/trap.c`](../../../kernel/trap.c) (`L167-180`): `clockintr()` が `acquire(&tickslock); ticks++; release(&tickslock);` でグローバルカウンタを更新します。本ラボの `jiffies` と `SpinLock<u64>` に直接対応します。

## 実行して確認

```bash
make -C rust-for-linux-lab diff LAB=04
make -C rust-for-linux-lab diff3 LAB=04
make -C rust-for-linux-lab test-lab LAB=04
```

QEMU (`-smp 2`) 内で 4 本の POSIX スレッドが各 1,000 回 `INSPECT_IOC_BUMP` を同時に叩き、最終 `hits == 4000` および `tgid == getpid()` であることを `/dev/c_inspector` と `/dev/rust_inspector` の両方で検証します。

## わざと壊してコンパイラに止められる実験

1. `InspectorSnapshot` から `tgid: i32` を消して `pid: i32` + `hits: u64` に変えてみる
   → `assert!(size_of::<InspectorSnapshot>() == 32)` でパディング存在に即座に気付ける（または 28 に変えると 32 との不一致で停止）。
2. `unsafe impl AsBytes for InspectorSnapshot {}` をコメントアウトしてみる
   → `writer.write::<InspectorSnapshot>(&snap)?` がトレイト境界 `AsBytes` 不足でコンパイルエラーになり、「安全確認なしで生バイト列をユーザ空間へコピーできない」ことを体感できる。
3. `raw_jiffies()` 内の `unsafe` ブロックから `// SAFETY:` コメントを消し、`bindings::jiffies` を直接ドライバ各所で読む設計と比較してみる。
