#!/bin/sh
# Host unit tests for AODE (apps/desktop/aode/) and the kernel's part of it (kernel/window/).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
if [ -n "${HOST_CC:-}" ]; then CC=$HOST_CC; elif command -v cc >/dev/null 2>&1; then CC=cc; else CC=gcc; fi
mkdir -p "$ROOT/build"
cd "$ROOT"
AODE=apps/desktop/aode
FLAGS="-std=gnu99 -Wall -Wextra -Werror -I$AODE -Ikernel/window -Iinclude"
$CC $FLAGS tools/tests/aode_host_test.c kernel/window/canvas.c kernel/window/textfont.c \
    $AODE/draw/letters.c $AODE/draw/*font.c $AODE/desktop/[!pr]*.c -o build/aode-host-test
build/aode-host-test
$CC $FLAGS tools/tests/aode_window_test.c $AODE/wm/window.c $AODE/wm/stack.c $AODE/wm/frame.c \
    kernel/window/canvas.c kernel/window/textfont.c -o build/aode-window-test
build/aode-window-test
$CC $FLAGS tools/tests/window_test.c kernel/window/window.c kernel/window/queue.c kernel/window/config.c -o build/window-test
build/window-test
