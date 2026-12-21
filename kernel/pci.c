// Simple PCI-Express bus scanner for QEMU virt machine.
// Finds the Intel e1000 network card and configures its BAR0 MMIO address.

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "riscv.h"
#include "spinlock.h"
#include "proc.h"
#include "defs.h"

void
pci_init(void)
{
  // QEMU virt マシンの PCIe ECAM (コンフィギュレーション空間) は 0x30000000 から始まる
  uint64 ecam = 0x30000000L;

  // バス0上のスロット 0〜31 をスキャンする
  for (int dev = 0; dev < 32; dev++) {
    int bus = 0;
    int func = 0;
    uint64 off = (bus << 16) | (dev << 11) | (func << 8);
    volatile uint32 *base = (volatile uint32 *)(ecam + off);
    uint32 id = base[0];

    // 0xffffffff はそのスロットにデバイスが刺さっていないことを示す
    if (id == 0xffffffff)
      continue;

    uint16 vendor = id & 0xffff;
    uint16 device = (id >> 16) & 0xffff;
    printk("pci: dev=%d vendor=0x%x device=0x%x\n", dev, vendor, device);

    // Intel e1000 (vendor=0x8086, device=0x100e)
    if (id == 0x100e8086) {
      // コマンドレジスタで I/O, Memory, Bus Master (DMA) を有効化
      base[1] = 7;
      __sync_synchronize();

      // BAR0 に MMIO ベースアドレス 0x40000000 を割り当てる
      uint64 e1000_regs = 0x40000000L;
      base[4] = (uint32)e1000_regs;
      __sync_synchronize();

      printk("pci: Intel e1000 NIC initialized at MMIO 0x%lx\n", e1000_regs);
      e1000_init((uint32 *)e1000_regs);
    }
  }
}
