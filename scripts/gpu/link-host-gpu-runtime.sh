#!/bin/sh
# macOS test runtime with the virtio-gpu node: link-host-gpu-runtime.sh <virglrenderer prefix> <output>
# BUILD=<meson build dir> (libish.a…), ANGLE=<angle checkout with out/mac-metal>; EXTRA_CFLAGS for virgl_host.c.
set -e
S=${SOURCE:-$(cd "$(dirname "$0")/../.." && pwd)}; B=${BUILD:?meson build dir of this source}
A=${ANGLE:-$S/../gpu-deps/angle}; V=$1; O=$2; T=$(mktemp -d)
F="-I$S -I$B -I$S/vdso/arm64 -std=gnu11 -O2 -g -D_XOPEN_SOURCE=700 -D_DARWIN_C_SOURCE -DLOG_HANDLER_DPRINTF=1 -DENGINE_ASBESTOS=1 -DGUEST_ARM64=1 -Wno-switch"
cc $F -Dmain=lr_cli_main -c $S/main.c -o $T/main.o
cc $F -I$A/include -I$V/include $EXTRA_CFLAGS -c $S/graphics/virgl_host.c -o $T/host.o
cc $F -c $S/tests/linuxrunner/gpu/host_driver_venus.c -o $T/driver.o
cc -o $O $T/driver.o $T/main.o $T/host.o $B/libish.a $B/libish_emu.a $B/libfakefs.a -lm -ldl -lsqlite3 -L$V/lib -lvirglrenderer -L$A/out/mac-metal -lEGL -lGLESv2 -Wl,-rpath,$V/lib -Wl,-rpath,/opt/homebrew/lib -Wl,-rpath,@executable_path
rm -rf $T; echo LINKED $O
