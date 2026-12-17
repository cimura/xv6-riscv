#include "kernel/types.h"
#include "user/my_malloc/includes/malloc.h"

extern int write(int, const void *, int);
extern int exit(int) __attribute__((noreturn));
extern void printf(const char *, ...);
extern void *memset(void *, int, uint);
extern int strcmp(const char *, const char *);
extern char *strcpy(char *, const char *);

static void
fail(const char *msg)
{
  printf("MALLOCTEST FAIL: %s\n", msg);
  exit(1);
}

int
main(void)
{
  // 1. TINY allocation
  char *a = (char *)malloc(32);
  if (a == 0)
    fail("tiny malloc returned NULL");
  strcpy(a, "hello-xv6-malloc");
  if (strcmp(a, "hello-xv6-malloc") != 0)
    fail("tiny data mismatch");

  // 2. SMALL allocation
  char *b = (char *)malloc(512);
  if (b == 0)
    fail("small malloc returned NULL");
  memset(b, 0x42, 512);
  if (b[0] != 0x42 || b[511] != 0x42)
    fail("small data mismatch");

  // 3. LARGE allocation
  char *c = (char *)malloc(4096);
  if (c == 0)
    fail("large malloc returned NULL");
  memset(c, 0x7a, 4096);
  if (c[0] != 0x7a || c[4095] != 0x7a)
    fail("large data mismatch");

  // 4. calloc zero-initialization
  int *z = (int *)calloc(16, sizeof(int));
  if (z == 0)
    fail("calloc returned NULL");
  for (int i = 0; i < 16; i++) {
    if (z[i] != 0)
      fail("calloc not zeroed");
  }

  // 5. realloc growth
  char *r = (char *)realloc(a, 256);
  if (r == 0)
    fail("realloc returned NULL");
  if (strcmp(r, "hello-xv6-malloc") != 0)
    fail("realloc lost data");

  show_alloc_mem();

  free(r);
  free(b);
  free(c);
  free(z);

  printf("MALLOCTEST PASS\n");
  exit(0);
}
