#!/bin/sh
# Host unit test for the RAM filesystem (kernel/fs/ramfs/).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
if [ -n "${HOST_CC:-}" ]; then CC=$HOST_CC; elif command -v cc >/dev/null 2>&1; then CC=cc; else CC=gcc; fi
mkdir -p "$ROOT/build"
# -fno-builtin: the kernel's string.c provides memcpy and friends
$CC -std=gnu99 -Wall -Wextra -Werror -fno-builtin -DRAMFS_HOST_TEST -I"$ROOT/include" \
    "$ROOT/tools/tests/ramfs_host_test.c" "$ROOT/kernel/fs/ramfs/ramfs.c" "$ROOT/kernel/lib/string.c" \
    -o "$ROOT/build/ramfs-host-test"
"$ROOT/build/ramfs-host-test"
