FROM debian:bookworm
RUN dpkg --add-architecture amd64 && apt-get update && apt-get install -y --no-install-recommends \
    tzdata \
    gcc-x86-64-linux-gnu libc6-dev-amd64-cross xorriso dosfstools mtools \
    kmod squashfs-tools cpio gzip xz-utils zstd ca-certificates
WORKDIR /work
RUN apt-get download libcrypt-dev:amd64 && dpkg-deb -x libcrypt-dev*.deb /opt/crypt
