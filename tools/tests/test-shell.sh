#!/bin/sh
# Host test for the shell's file commands (mv, tree) on a FAT16 image.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT="$ROOT/build/shell-tests"
BIN="$ROOT/build/shell-host-test"
mkdir -p "$OUT"
rm -f "$OUT"/*.img "$BIN"

if [ -n "${HOST_CC:-}" ]; then CC=$HOST_CC; elif command -v cc >/dev/null 2>&1; then CC=cc; else CC=gcc; fi
case "$($CC -dumpmachine 2>/dev/null)" in *mingw*) CC="$CC -mno-ms-bitfields";; esac

$CC -std=gnu99 -Wall -Wextra -Werror -O2 "$ROOT"/tools/mkfs/*.c -o "$ROOT/build/mkfs-ao"
$CC -std=gnu99 -I"$ROOT/include" -I"$ROOT/kernel/drivers/include" -I"$ROOT/tools" -I"$ROOT/tools/tests" \
    "$ROOT/tools/tests/shell_host_test.c" "$ROOT"/kernel/fs/fat/*.c \
    "$ROOT/kernel/drivers/storage/block_cache.c" "$ROOT/kernel/drivers/storage/gpt.c" "$ROOT/kernel/lib/string.c" -o "$BIN"

truncate -s 32M "$OUT/fat16.img"
"$ROOT/build/mkfs-ao" -F 16 "$OUT/fat16.img" >/dev/null
"$BIN" "$OUT/fat16.img"
