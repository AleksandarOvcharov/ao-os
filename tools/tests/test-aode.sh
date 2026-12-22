#!/bin/sh
# Host unit test for AODE's desktop, taskbar and settings file (kernel/aode/).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
if [ -n "${HOST_CC:-}" ]; then CC=$HOST_CC; elif command -v cc >/dev/null 2>&1; then CC=cc; else CC=gcc; fi
mkdir -p "$ROOT/build"
cd "$ROOT"
$CC -std=gnu99 -Wall -Wextra -Werror -Ikernel/aode -Iinclude tools/tests/aode_host_test.c \
    kernel/aode/canvas.c kernel/aode/config.c kernel/aode/desktop.c kernel/aode/icons.c kernel/aode/taskbar.c \
    -o build/aode-host-test
build/aode-host-test
