#!/bin/sh
# Host unit tests for AODE (kernel/aode/): desktop, taskbar and settings file; the window list.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
if [ -n "${HOST_CC:-}" ]; then CC=$HOST_CC; elif command -v cc >/dev/null 2>&1; then CC=cc; else CC=gcc; fi
mkdir -p "$ROOT/build"
cd "$ROOT"
$CC -std=gnu99 -Wall -Wextra -Werror -Ikernel/aode -Iinclude tools/tests/aode_host_test.c \
    kernel/aode/draw/canvas.c kernel/aode/draw/*font.c kernel/aode/core/config.c kernel/aode/desktop/[!pr]*.c -o build/aode-host-test
build/aode-host-test
$CC -std=gnu99 -Wall -Wextra -Werror -Ikernel/aode -Iinclude tools/tests/aode_window_test.c \
    kernel/aode/wm/window.c kernel/aode/wm/stack.c kernel/aode/wm/queue.c kernel/aode/wm/frame.c kernel/aode/draw/canvas.c kernel/aode/draw/*font.c -o build/aode-window-test
build/aode-window-test
