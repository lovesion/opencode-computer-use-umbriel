#!/bin/sh
# 重新编译 cu-vp（虚拟指针注入）。协议 XML 已放在同目录，不需要 wlr-protocols 包。
set -eu
cd "$(dirname "$0")"
wayland-scanner client-header wlr-virtual-pointer-unstable-v1.xml \
    wlr-virtual-pointer-unstable-v1-client-protocol.h
wayland-scanner private-code wlr-virtual-pointer-unstable-v1.xml \
    wlr-virtual-pointer-unstable-v1-protocol.c
gcc -O2 -Wall -o ../cu-vp cu-vp.c wlr-virtual-pointer-unstable-v1-protocol.c \
    $(pkg-config --cflags --libs wayland-client)
echo "built $(cd .. && pwd)/cu-vp"
