// Intel e1000 NIC driver for xv6-riscv.

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "riscv.h"
#include "spinlock.h"
#include "proc.h"
#include "defs.h"
#include "e1000_dev.h"

#define TX_RING_SIZE 16
#define RX_RING_SIZE 16

static struct tx_desc tx_ring[TX_RING_SIZE] __attribute__((aligned(16)));
static char *tx_bufs[TX_RING_SIZE];

static struct rx_desc rx_ring[RX_RING_SIZE] __attribute__((aligned(16)));
static char *rx_bufs[RX_RING_SIZE];

static volatile uint32 *regs;
static struct spinlock e1000_lock;

void
e1000_init(uint32 *xregs)
{
  int i;

  initlock(&e1000_lock, "e1000");
  regs = xregs;

  // NICをリセットして初期化状態にする
  regs[E1000_IMS] = 0;
  regs[E1000_CTL] |= E1000_CTL_RST;
  regs[E1000_IMS] = 0;
  __sync_synchronize();

  // 送信リングバッファ (TX Ring) の初期化
  memset(tx_ring, 0, sizeof(tx_ring));
  for (i = 0; i < TX_RING_SIZE; i++) {
    tx_ring[i].status = E1000_TXD_STAT_DD;
    tx_bufs[i] = 0;
  }
  regs[E1000_TDBAL] = (uint64)tx_ring;
  regs[E1000_TDLEN] = sizeof(tx_ring);
  regs[E1000_TDH] = regs[E1000_TDT] = 0;

  // 受信リングバッファ (RX Ring) の初期化（各スロットに4KBページを割り当て）
  memset(rx_ring, 0, sizeof(rx_ring));
  for (i = 0; i < RX_RING_SIZE; i++) {
    rx_bufs[i] = kalloc();
    if (!rx_bufs[i])
      panic("e1000_init: kalloc");
    rx_ring[i].addr = (uint64)rx_bufs[i];
  }
  regs[E1000_RDBAL] = (uint64)rx_ring;
  regs[E1000_RDLEN] = sizeof(rx_ring);
  regs[E1000_RDH] = 0;
  regs[E1000_RDT] = RX_RING_SIZE - 1;

  // MACアドレスを 52:54:00:12:34:56 に設定
  regs[E1000_RA] = 0x12005452;
  regs[E1000_RA + 1] = 0x5634 | (1 << 31);
  for (i = 0; i < 4096 / 32; i++)
    regs[E1000_MTA + i] = 0;

  // 送信を有効化
  regs[E1000_TCTL] = E1000_TCTL_EN | E1000_TCTL_PSP |
                     (0x10 << E1000_TCTL_CT_SHIFT) |
                     (0x40 << E1000_TCTL_COLD_SHIFT);
  regs[E1000_TIPG] = 10 | (8 << 10) | (6 << 20);

  // 受信を有効化（ブロードキャスト受信許可・CRC除去）
  regs[E1000_RCTL] = E1000_RCTL_EN | E1000_RCTL_BAM |
                     E1000_RCTL_SZ_2048 | E1000_RCTL_SECRC;

  // 受信割り込みを有効化
  regs[E1000_RDTR] = 0;
  regs[E1000_RADV] = 0;
  regs[E1000_IMS] = (1 << 7); // RXDW: Receiver Descriptor Write Back
}

// Transmit an Ethernet frame. buf must be a kalloc()'d page (ownership transfers to driver).
int
e1000_transmit(char *buf, int len)
{
  acquire(&e1000_lock);

  uint32 idx = regs[E1000_TDT];
  if ((tx_ring[idx].status & E1000_TXD_STAT_DD) == 0) {
    // 送信リングが満杯
    release(&e1000_lock);
    return -1;
  }

  // 以前このスロットで使っていた送信済みバッファがあれば解放する
  if (tx_bufs[idx])
    kfree(tx_bufs[idx]);

  tx_bufs[idx] = buf;
  tx_ring[idx].addr = (uint64)buf;
  tx_ring[idx].length = len;
  tx_ring[idx].cmd = E1000_TXD_CMD_EOP | E1000_TXD_CMD_RS;
  tx_ring[idx].status = 0;

  __sync_synchronize();
  regs[E1000_TDT] = (idx + 1) % TX_RING_SIZE;

  release(&e1000_lock);
  return 0;
}

static void
e1000_recv(void)
{
  while (1) {
    uint32 idx = (regs[E1000_RDT] + 1) % RX_RING_SIZE;
    if ((rx_ring[idx].status & E1000_RXD_STAT_DD) == 0)
      break;

    char *buf = rx_bufs[idx];
    int len = rx_ring[idx].length;

    // 次の受信用の新しいページを用意してリングへ補充する
    char *newbuf = kalloc();
    if (newbuf == 0)
      panic("e1000_recv: kalloc");
    rx_bufs[idx] = newbuf;
    rx_ring[idx].addr = (uint64)newbuf;
    rx_ring[idx].status = 0;

    __sync_synchronize();
    regs[E1000_RDT] = idx;

    // 上位のネットワーク層(net.c)へ渡す（bufの解放はnet_rx側で行う）
    net_rx(buf, len);
  }
}

void
e1000_intr(void)
{
  // 割り込み原因レジスタを読んで割り込みをクリアする
  regs[E1000_ICR] = 0xffffffff;
  e1000_recv();
}
