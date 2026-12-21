// Swap management: evict user pages to disk (fs.img) and restore on page fault.

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "riscv.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "fs.h"
#include "buf.h"
#include "defs.h"

#define SWAP_START_BLK FSSIZE
#define SWAP_BLOCKS    1024
#define BLOCKS_PER_PG  (PGSIZE / BSIZE)
#define NSWAPSLOTS     (SWAP_BLOCKS / BLOCKS_PER_PG)

struct {
  struct spinlock lock;
  uchar used[NSWAPSLOTS];
} swaptable;

void
swapinit(void)
{
  initlock(&swaptable.lock, "swap");
  for (int i = 0; i < NSWAPSLOTS; i++)
    swaptable.used[i] = 0;
}

static int
swapalloc(void)
{
  acquire(&swaptable.lock);
  for (int i = 0; i < NSWAPSLOTS; i++) {
    if (swaptable.used[i] == 0) {
      swaptable.used[i] = 1;
      release(&swaptable.lock);
      return i;
    }
  }
  release(&swaptable.lock);
  return -1;
}

void
swapfree(int slot)
{
  if (slot < 0 || slot >= NSWAPSLOTS)
    panic("swapfree");
  acquire(&swaptable.lock);
  swaptable.used[slot] = 0;
  release(&swaptable.lock);
}

// Evict the user page at virtual address va to disk.
// Returns 0 on success, -1 on failure.
int
swapout(pagetable_t pagetable, uint64 va)
{
  pte_t *pte;
  uint64 pa;
  uint flags;
  int slot;
  uint blk;

  if (va >= MAXVA)
    return -1;

  va = PGROUNDDOWN(va);
  pte = walk(pagetable, va, 0);
  if (pte == 0 || (*pte & PTE_V) == 0 || (*pte & PTE_U) == 0)
    return -1;
  // CoW共有中のページは簡潔さのため対象外とする
  if (*pte & PTE_COW)
    return -1;

  slot = swapalloc();
  if (slot < 0)
    return -1;

  pa = PTE2PA(*pte);
  flags = PTE_FLAGS(*pte);

  // 1ページ(4KB)を4ブロック(各1KB)に分けてディスクへ書き出す
  blk = SWAP_START_BLK + slot * BLOCKS_PER_PG;
  for (int i = 0; i < BLOCKS_PER_PG; i++) {
    struct buf *b = bread(ROOTDEV, blk + i);
    memmove(b->data, (char *)pa + i * BSIZE, BSIZE);
    bwrite(b);
    brelse(b);
  }

  // PTEを無効化(PTE_V=0)し、PTE_SWAPPEDとスロット番号を記録する
  *pte = ((uint64)slot << 10) | (flags & ~PTE_V) | PTE_SWAPPED;
  kfree((void *)pa);
  sfence_vma();

  return 0;
}

// Restore a swapped-out user page at virtual address va from disk.
// Returns the new physical address on success, 0 if not swapped or on failure.
uint64
swapin(pagetable_t pagetable, uint64 va)
{
  pte_t *pte;
  uint flags;
  int slot;
  uint blk;
  char *mem;

  if (va >= MAXVA)
    return 0;

  va = PGROUNDDOWN(va);
  pte = walk(pagetable, va, 0);
  if (pte == 0 || (*pte & PTE_V) != 0 || (*pte & PTE_SWAPPED) == 0)
    return 0;

  if ((mem = kalloc()) == 0)
    return 0;

  slot = (int)(*pte >> 10);
  flags = PTE_FLAGS(*pte);

  // ディスクの4ブロックから新しい物理ページへ読み戻す
  blk = SWAP_START_BLK + slot * BLOCKS_PER_PG;
  for (int i = 0; i < BLOCKS_PER_PG; i++) {
    struct buf *b = bread(ROOTDEV, blk + i);
    memmove(mem + i * BSIZE, b->data, BSIZE);
    brelse(b);
  }

  *pte = PA2PTE(mem) | (flags & ~PTE_SWAPPED) | PTE_V;
  swapfree(slot);
  sfence_vma();

  return (uint64)mem;
}
