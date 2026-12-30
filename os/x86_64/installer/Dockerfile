FROM debian:bookworm
RUN apt-get update && apt-get install -y --no-install-recommends \
    gcc-x86-64-linux-gnu libc6-dev-amd64-cross xorriso dosfstools mtools \
    kmod squashfs-tools cpio gzip xz-utils zstd ca-certificates
WORKDIR /work
