#include "kernel/types.h"
#include "user/user.h"

#define NPAGES 64
#define PGSIZE 4096

// QEMU virt の time CSR は 10MHz (1 tick = 0.1 us = 100 ns)
int
main(void)
{
  char *buf = sbrk(NPAGES * PGSIZE);
  if (buf == SBRK_ERROR) {
    printf("sbrk failed\n");
    exit(1);
  }

  // 全ページにテストデータを書き込む
  for (int i = 0; i < NPAGES; i++) {
    buf[i * PGSIZE] = (char)('A' + (i % 26));
    buf[i * PGSIZE + 100] = (char)(i & 0xff);
  }

  // 1. RAM上にある状態でのアクセス時間を計測
  uint64 t0 = rdtime();
  volatile int sum1 = 0;
  for (int i = 0; i < NPAGES; i++) {
    sum1 += buf[i * PGSIZE];
  }
  uint64 t1 = rdtime();
  uint64 ram_ticks = t1 - t0;

  // 2. 全64ページをディスク(fs.img)へスワップアウト
  printf("Swapping out %d pages (%d KB) to disk...\n", NPAGES,
         (NPAGES * PGSIZE) / 1024);
  uint64 s0 = rdtime();
  for (int i = 0; i < NPAGES; i++) {
    if (swapout(buf + i * PGSIZE) != 0) {
      printf("swapout failed at page %d\n", i);
      exit(1);
    }
  }
  uint64 s1 = rdtime();
  uint64 swapout_ticks = s1 - s0;

  // 3. スワップアウトされたページへアクセス（ページフォールト -> スワップイン）
  uint64 t2 = rdtime();
  volatile int sum2 = 0;
  for (int i = 0; i < NPAGES; i++) {
    char c = buf[i * PGSIZE];
    if (c != (char)('A' + (i % 26)) ||
        buf[i * PGSIZE + 100] != (char)(i & 0xff)) {
      printf("data corrupted at page %d!\n", i);
      exit(1);
    }
    sum2 += c;
  }
  uint64 t3 = rdtime();
  uint64 swapin_ticks = t3 - t2;

  if (sum1 != sum2) {
    printf("checksum mismatch!\n");
    exit(1);
  }

  printf("\n=== Access Time Comparison (%d pages = %d KB) ===\n", NPAGES,
         (NPAGES * PGSIZE) / 1024);
  printf("RAM access (in memory):       %lu ticks (%lu us)\n", ram_ticks,
         ram_ticks / 10);
  printf("Swap-out (RAM -> disk):       %lu ticks (%lu us)\n", swapout_ticks,
         swapout_ticks / 10);
  printf("Swap-in  (page fault -> RAM): %lu ticks (%lu us)\n", swapin_ticks,
         swapin_ticks / 10);
  if (ram_ticks > 0) {
    printf("Slowdown (Swap-in / RAM):     ~%lu x slower!\n",
           swapin_ticks / ram_ticks);
  }
  printf("SWAP TEST PASSED\n");
  exit(0);
}
