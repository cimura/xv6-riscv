# SPDX-License-Identifier: GPL-2.0
LAB_ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
REPO_ROOT := $(abspath $(LAB_ROOT)/..)
KDIR ?= $(LAB_ROOT)/linux
LAB ?= all
DOCKER_IMAGE ?= rust-for-linux-lab:v7.4
BINDGEN_VERSION ?= 0.72.1

.PHONY: help install-deps setup-linux check-tools modules userspace initramfs \
        test test-lab qemu lsp diff diff3 docker-build docker-test docker-shell \
        clean clean-all

help:
	@echo "Rust for Linux 横並び学習ラボ (xv6-riscv 内蔵版)"
	@echo ""
	@echo "リポジトリルート (xv6-riscv/) から実行する例:"
	@echo "  make -C rust-for-linux-lab diff LAB=01      Linux C と Rust を 2 カラム横並び表示"
	@echo "  make -C rust-for-linux-lab diff3 LAB=01     xv6-riscv C / Linux C / Rust を 3 カラム比較"
	@echo ""
	@echo "Linux (Ubuntu/Debian) ネイティブ実行:"
	@echo "  make -C rust-for-linux-lab install-deps     LLVM/Clang/QEMU/BusyBox/rust-src/bindgen を導入"
	@echo "  make -C rust-for-linux-lab setup-linux      Linux v7.4 をクローンし CONFIG_RUST=y でビルド"
	@echo "  make -C rust-for-linux-lab check-tools      rustc / bindgen / libclang / rust-src を検証"
	@echo "  make -C rust-for-linux-lab modules          全 4 ラボの C/Rust カーネルモジュール (8個) をビルド"
	@echo "  make -C rust-for-linux-lab userspace        検証用静的バイナリをビルド"
	@echo "  make -C rust-for-linux-lab initramfs        BusyBox initramfs イメージを生成"
	@echo "  make -C rust-for-linux-lab test             QEMU 上で全ラボ (01-04) の比較検証を実行"
	@echo "  make -C rust-for-linux-lab test-lab LAB=03  指定ラボのみ QEMU 上で自動実行 (01|02|03|04|all)"
	@echo "  make -C rust-for-linux-lab qemu             QEMU 対話シェルを起動 (/lab に 9p マウント済み)"
	@echo "  make -C rust-for-linux-lab lsp              rust-project.json と compile_commands.json を生成"
	@echo ""
	@echo "macOS / 非 Ubuntu 環境 (Docker 経由):"
	@echo "  make -C rust-for-linux-lab docker-build     Docker イメージ ($(DOCKER_IMAGE)) をビルド"
	@echo "  make -C rust-for-linux-lab docker-test      コンテナ内で setup-linux + test を実行"
	@echo "  make -C rust-for-linux-lab docker-shell     コンテナ内の対話シェルを開く"
	@echo ""
	@echo "清掃:"
	@echo "  make -C rust-for-linux-lab clean            モジュール・ユーザスペース・initramfs を削除"
	@echo "  make -C rust-for-linux-lab clean-all        LSP 生成ファイルも削除"

install-deps:
	@if [ "$$(uname -s)" != "Linux" ]; then \
		echo "ERROR: install-deps は Ubuntu/Debian Linux 向けです。macOS では 'make -C rust-for-linux-lab docker-test' を使用してください。" >&2; \
		exit 1; \
	fi
	sudo apt-get update && sudo apt-get install -y \
		build-essential git curl ca-certificates python3 jq \
		llvm lld clang libclang-dev \
		bc bison flex libelf-dev libssl-dev cpio \
		qemu-system-x86 busybox-static
	@if ! command -v rustup >/dev/null 2>&1; then \
		echo "ERROR: rustup が見つかりません。https://rustup.rs から Rust (rustc >= 1.85.0) をインストールしてください。" >&2; \
		exit 1; \
	fi
	rustup component add rust-src
	@NEED_BINDGEN=1; \
	if command -v bindgen >/dev/null 2>&1; then \
		VER="$$(bindgen --version | awk '{print $$2}')"; \
		if printf '%s\n%s\n' "0.71.1" "$$VER" | sort -V -C; then \
			echo "[install-deps] bindgen $$VER is already installed (>= 0.71.1)"; \
			NEED_BINDGEN=0; \
		fi; \
	fi; \
	if [ "$$NEED_BINDGEN" -eq 1 ]; then \
		cargo install --locked bindgen-cli@$(BINDGEN_VERSION); \
	fi

setup-linux:
	$(LAB_ROOT)/scripts/setup-linux.sh

check-tools:
	$(MAKE) -C $(KDIR) LLVM=1 rustavailable

modules:
	$(MAKE) -C $(LAB_ROOT)/labs KDIR=$(KDIR) modules

userspace:
	$(MAKE) -C $(LAB_ROOT)/userspace

initramfs: userspace
	$(LAB_ROOT)/scripts/build-initramfs.sh

test: modules initramfs
	$(LAB_ROOT)/scripts/run-qemu.sh --autorun all

test-lab: modules initramfs
	$(LAB_ROOT)/scripts/run-qemu.sh --autorun $(LAB)

qemu: modules initramfs
	$(LAB_ROOT)/scripts/run-qemu.sh

diff:
	@if [ "$(LAB)" = "all" ]; then \
		python3 $(LAB_ROOT)/scripts/side-by-side.py 01; \
	else \
		python3 $(LAB_ROOT)/scripts/side-by-side.py $(LAB); \
	fi

diff3:
	@if [ "$(LAB)" = "all" ]; then \
		python3 $(LAB_ROOT)/scripts/side-by-side.py --three-way 01; \
	else \
		python3 $(LAB_ROOT)/scripts/side-by-side.py --three-way $(LAB); \
	fi

lsp: modules
	$(MAKE) -C $(LAB_ROOT)/labs KDIR=$(KDIR) rust-analyzer
	@if [ -f $(LAB_ROOT)/labs/rust-project.json ]; then \
		cp $(LAB_ROOT)/labs/rust-project.json $(LAB_ROOT)/rust-project.json; \
	elif [ -f $(KDIR)/rust-project.json ]; then \
		cp $(KDIR)/rust-project.json $(LAB_ROOT)/rust-project.json; \
	fi
	python3 $(KDIR)/scripts/clang-tools/gen_compile_commands.py \
		-d $(KDIR) \
		-o $(LAB_ROOT)/compile_commands.json \
		$(KDIR) $(LAB_ROOT)/labs

docker-build:
	docker build --platform linux/amd64 -t $(DOCKER_IMAGE) $(LAB_ROOT)

docker-test: docker-build
	docker run --rm --platform linux/amd64 \
		-v $(REPO_ROOT):/workspace \
		-w /workspace/rust-for-linux-lab \
		$(DOCKER_IMAGE) \
		bash -lc 'if [ ! -f linux/arch/x86/boot/bzImage ]; then ./scripts/setup-linux.sh; fi && make test'

docker-shell: docker-build
	docker run --rm -it --platform linux/amd64 \
		-v $(REPO_ROOT):/workspace \
		-w /workspace/rust-for-linux-lab \
		$(DOCKER_IMAGE) \
		bash

clean:
	$(MAKE) -C $(LAB_ROOT)/labs KDIR=$(KDIR) clean
	$(MAKE) -C $(LAB_ROOT)/userspace clean
	rm -rf $(LAB_ROOT)/build

clean-all: clean
	rm -f $(LAB_ROOT)/rust-project.json $(LAB_ROOT)/compile_commands.json
