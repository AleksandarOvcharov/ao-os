#!/bin/sh
# Host unit test for paths (kernel/fs/vfs/), page ranges (kernel/memory/pmm.c) scancodes, the editor's text, how to switch off and the headers of programs. Then the sound (kernel/drivers/sound/), UTF-8 (include/utf8.h) and terminals.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
if [ -n "${HOST_CC:-}" ]; then CC=$HOST_CC; elif command -v cc >/dev/null 2>&1; then CC=cc; else CC=gcc; fi
mkdir -p "$ROOT/build"
# -fno-builtin: the kernel's string.c provides memcpy and friends
$CC -std=gnu99 -Wall -Wextra -Werror -fno-builtin -DRAMFS_HOST_TEST -I"$ROOT/include" -I"$ROOT/kernel/drivers/include" \
    "$ROOT/tools/tests/kernel_host_test.c" "$ROOT"/kernel/fs/vfs/[!b]*.c "$ROOT/kernel/fs/ramfs/ramfs.c" \
    "$ROOT/kernel/memory/pmm.c" "$ROOT/kernel/lib/string.c" "$ROOT/kernel/drivers/input/scancode.c" "$ROOT/kernel/editor/text.c" \
    "$ROOT/kernel/drivers/iommu/dmar.c" "$ROOT/kernel/drivers/acpi/power.c" "$ROOT/kernel/aob/format.c" \
    -o "$ROOT/build/kernel-host-test"
"$ROOT/build/kernel-host-test"
$CC -std=gnu99 -Wall -Wextra -Werror -I"$ROOT/include" "$ROOT/tools/tests/sound_host_test.c" "$ROOT/kernel/drivers/sound/codec.c" "$ROOT/kernel/drivers/sound/sound.c" \
    -o "$ROOT/build/sound-host-test"
"$ROOT/build/sound-host-test"
$CC -std=gnu99 -Wall -Wextra -Werror -O2 -I"$ROOT/include" "$ROOT/tools/tests/utf8_host_test.c" -o "$ROOT/build/utf8-host-test"
"$ROOT/build/utf8-host-test"
$CC -std=gnu99 -Wall -Wextra -Werror -I"$ROOT/include" -I"$ROOT/kernel/drivers/include" "$ROOT/tools/tests/terminal_host_test.c" "$ROOT/kernel/drivers/display/terminal.c" \
    "$ROOT/kernel/drivers/display/select.c" "$ROOT/kernel/shell/core/line.c" -o "$ROOT/build/terminal-host-test"
"$ROOT/build/terminal-host-test"
