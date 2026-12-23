# SPDX-License-Identifier: GPL-2.0
CC ?= clang
CFLAGS ?= -O2 -Wall -Wextra -Werror -static -pthread

BIN_DIR := bin
TARGETS := $(BIN_DIR)/vault_ctl $(BIN_DIR)/concurrency_stress

.PHONY: all clean

all: $(TARGETS)

$(BIN_DIR):
	mkdir -p $(BIN_DIR)

$(BIN_DIR)/vault_ctl: vault_ctl.c | $(BIN_DIR)
	$(CC) $(CFLAGS) -o $@ $<

$(BIN_DIR)/concurrency_stress: concurrency_stress.c | $(BIN_DIR)
	$(CC) $(CFLAGS) -o $@ $<

clean:
	rm -rf $(BIN_DIR)
