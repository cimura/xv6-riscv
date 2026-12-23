# SPDX-License-Identifier: GPL-2.0
KDIR ?= $(realpath ../linux)

.PHONY: modules clean rust-analyzer

modules:
	$(MAKE) -C $(KDIR) LLVM=1 M=$$PWD modules

clean:
	$(MAKE) -C $(KDIR) LLVM=1 M=$$PWD clean

rust-analyzer:
	$(MAKE) -C $(KDIR) LLVM=1 M=$$PWD rust-analyzer
