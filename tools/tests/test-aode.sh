#!/bin/sh
# Host unit tests for AODE (kernel/aode/): desktop, taskbar and settings file; the window list.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
if [ -n "${HOST_CC:-}" ]; then CC=$HOST_CC; elif command -v cc >/dev/null 2>&1; then CC=cc; else CC=gcc; fi
mkdir -p "$ROOT/build"
cd "$ROOT"
$CC -std=gnu99 -Wall -Wextra -Werror -Ikernel/aode -Iinclude tools/tests/aode_host_test.c \
    kernel/aode/canvas.c kernel/aode/config.c kernel/aode/desktop.c kernel/aode/icons.c kernel/aode/icons_data.c kernel/aode/wallpaper.c kernel/aode/taskbar.c \
    kernel/aode/startmenu.c kernel/aode/tray.c kernel/aode/layout.c kernel/aode/termfont.c kernel/aode/bigfont.c \
    -o build/aode-host-test
build/aode-host-test
$CC -std=gnu99 -Wall -Wextra -Werror -Ikernel/aode -Iinclude tools/tests/aode_window_test.c \
    kernel/aode/window.c kernel/aode/frame.c kernel/aode/canvas.c kernel/aode/termfont.c kernel/aode/bigfont.c -o build/aode-window-test
build/aode-window-test
