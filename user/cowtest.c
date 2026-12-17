#include "kernel/types.h"
#include "kernel/memlayout.h"
#include "user/user.h"

// Test 1: Basic memory isolation after CoW fork.
void
simple_test(void)
{
  printf("simple_test: ");
  uint64 size = 4096 * 4;
  char *p = sbrk(size);
  if (p == (char *)-1) {
    printf("sbrk failed\n");
    exit(1);
  }

  for (uint64 i = 0; i < size; i += 4096) {
    p[i] = 'A';
  }

  int pid = fork();
  if (pid < 0) {
    printf("fork failed\n");
    exit(1);
  }

  if (pid == 0) {
    // 子プロセス側で書き換える（ここでCoWフォールトが起きる）
    for (uint64 i = 0; i < size; i += 4096) {
      p[i] = 'B';
    }
    for (uint64 i = 0; i < size; i += 4096) {
      if (p[i] != 'B') {
        printf("child read wrong value\n");
        exit(1);
      }
    }
    exit(0);
  }

  int status;
  wait(&status);
  if (status != 0) {
    printf("child failed\n");
    exit(1);
  }

  // 親プロセス側のメモリが壊れていないことを確認
  for (uint64 i = 0; i < size; i += 4096) {
    if (p[i] != 'A') {
      printf("parent memory corrupted!\n");
      exit(1);
    }
  }

  sbrk(-size);
  printf("OK\n");
}

// Test 2: Allocate more than half of physical memory and fork.
// Succeeds only when physical pages are shared via CoW.
void
large_fork_test(void)
{
  printf("large_fork_test: ");
  uint64 phys_size = PHYSTOP - KERNBASE;
  uint64 sz = (phys_size / 3) * 2; // 約85MB（2倍すると128MBを超える）

  char *p = sbrk(sz);
  if (p == (char *)-1) {
    printf("sbrk failed\n");
    exit(1);
  }

  // 各ページに書き込んで物理ページを割り当てる
  for (char *q = p; q < p + sz; q += 4096) {
    *(int *)q = getpid();
  }

  int pid = fork();
  if (pid < 0) {
    printf("fork failed (CoW not working?)\n");
    exit(1);
  }

  if (pid == 0) {
    exit(0);
  }

  int status;
  wait(&status);
  if (status != 0) {
    printf("child failed\n");
    exit(1);
  }

  sbrk(-sz);
  printf("OK\n");
}

// Test 3: Verify copyout() handles CoW pages via pipe read().
void
copyout_test(void)
{
  printf("copyout_test: ");
  int fds[2];
  if (pipe(fds) != 0) {
    printf("pipe failed\n");
    exit(1);
  }

  char *buf = sbrk(4096);
  if (buf == (char *)-1) {
    printf("sbrk failed\n");
    exit(1);
  }
  buf[0] = 'P';

  int pid = fork();
  if (pid < 0) {
    printf("fork failed\n");
    exit(1);
  }

  if (pid == 0) {
    close(fds[1]);
    // read() -> copyout() がCoWページへ書き込む
    if (read(fds[0], buf, 1) != 1) {
      printf("read failed\n");
      exit(1);
    }
    if (buf[0] != 'C') {
      printf("child got wrong byte\n");
      exit(1);
    }
    close(fds[0]);
    exit(0);
  }

  close(fds[0]);
  char c = 'C';
  if (write(fds[1], &c, 1) != 1) {
    printf("write failed\n");
    exit(1);
  }
  close(fds[1]);

  int status;
  wait(&status);
  if (status != 0) {
    printf("child failed\n");
    exit(1);
  }

  if (buf[0] != 'P') {
    printf("parent buffer corrupted by copyout!\n");
    exit(1);
  }

  sbrk(-4096);
  printf("OK\n");
}

int
main(void)
{
  simple_test();
  large_fork_test();
  copyout_test();
  printf("ALL COW TESTS PASSED\n");
  exit(0);
}
