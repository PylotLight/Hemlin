FROM --platform=linux/amd64 alpine:3.22 AS keys
FROM alpine:3.22
COPY --from=keys /etc/apk/keys /etc/apk/keys
RUN apk --arch x86_64 --root /payload --initdb --no-cache \
    --keys-dir /etc/apk/keys --repositories-file /etc/apk/repositories \
    --no-scripts add alpine-baselayout busybox linux-lts zfs-lts zfs \
    util-linux e2fsprogs dosfstools kmod dropbear dropbear-dbclient musl-utils
