FROM --platform=linux/amd64 ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive \
    RUSTUP_HOME=/opt/rustup \
    CARGO_HOME=/opt/cargo \
    PATH=/opt/cargo/bin:${PATH}

RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential \
    git \
    curl \
    ca-certificates \
    python3 \
    jq \
    llvm \
    lld \
    clang \
    libclang-18-dev \
    bc \
    bison \
    flex \
    libelf-dev \
    libssl-dev \
    cpio \
    qemu-system-x86 \
    busybox-static \
    && rm -rf /var/lib/apt/lists/*

RUN curl --proto '=https' --tlsv1.2 -sSf https://sh.rustup.rs \
    | sh -s -- -y --no-modify-path --profile minimal --default-toolchain 1.100.0 --component rust-src \
    && cargo install --locked bindgen-cli@0.72.1 \
    && rm -rf /opt/cargo/registry/cache /opt/cargo/registry/src

WORKDIR /workspace/rust-for-linux-lab
