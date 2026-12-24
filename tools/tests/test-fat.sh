#!/bin/sh
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT="$ROOT/build/fat-tests"
BIN="$ROOT/build/fat-host-test"
mkdir -p "$OUT"
rm -f "$OUT"/*.img "$BIN"

if [ -n "${HOST_CC:-}" ]; then CC=$HOST_CC; elif command -v cc >/dev/null 2>&1; then CC=cc; else CC=gcc; fi

# MinGW's default MS struct layout silently ignores __attribute__((packed)),
# which shifts every BPB field - use the GCC layout there.
case "$($CC -dumpmachine 2>/dev/null)" in *mingw*) CC="$CC -mno-ms-bitfields";; esac

# AO OS ships its own formatter and checker (tools/mkfs/, tools/fsck-ao.c),
# so this test needs no dosfstools. Set MKFS_FAT / FSCK_FAT (e.g. to mkfs.fat /
# fsck.fat) to cross-check against the real tools instead.
MKFS=${MKFS_FAT:-"$ROOT/build/mkfs-ao"}
FSCK=${FSCK_FAT:-"$ROOT/build/fsck-ao"}
if [ -z "${MKFS_FAT:-}" ]; then $CC -std=gnu99 -Wall -Wextra -Werror -O2 "$ROOT"/tools/mkfs/*.c -o "$ROOT/build/mkfs-ao"; fi
if [ -z "${FSCK_FAT:-}" ]; then $CC -std=gnu99 -Wall -Wextra -Werror -O2 "$ROOT/tools/fsck-ao.c" -o "$ROOT/build/fsck-ao"; fi

$CC -std=gnu99 -Wall -Wextra -Werror -I"$ROOT/include" -I"$ROOT/tools" \
    "$ROOT/tools/tests/fat_host_test.c" "$ROOT"/kernel/fs/fat/*.c \
    "$ROOT/kernel/drivers/storage/block_cache.c" "$ROOT/kernel/drivers/storage/gpt.c" "$ROOT/kernel/lib/string.c" -o "$BIN"

$CC -std=gnu99 -Wall -Wextra -Werror -O2 -I"$ROOT/include" "$ROOT/tools/tests/gpt_host_test.c" "$ROOT/kernel/drivers/storage/gpt.c" -o "$ROOT/build/gpt-host-test"
"$ROOT/build/gpt-host-test" "$OUT/gpt.img"
if command -v sgdisk >/dev/null 2>&1; then
    sgdisk -v "$OUT/gpt.img" | grep -q "No problems found" || { echo "FAIL sgdisk finds problems in the GPT" >&2; exit 1; }
    echo "PASS sgdisk accepts the GPT"
fi

make_image() {
    type=$1
    size=$2
    image="$OUT/fat$type-clean.img"
    truncate -s "$size" "$image"
    "$MKFS" -F "$type" "$image" >/dev/null
    "$FSCK" -n "$image" >/dev/null   # a freshly formatted volume must already be clean
    "$BIN" "$image" "$type" slave      # FAT disk as second drive behind a non-FAT boot disk
    "$BIN" "$image" "$type" exercise
    "$FSCK" -vn "$image" >/dev/null

    corrupt_image="$OUT/fat$type-corrupt.img"
    cp "$image" "$corrupt_image"
    "$BIN" "$corrupt_image" "$type" corrupt
    if "$FSCK" -vn "$corrupt_image" >/dev/null 2>&1; then
        echo "FAIL FAT$type corruption was not detected by fsck" >&2
        exit 1
    fi
    echo "PASS FAT$type corruption detection by fsck"
}

# fsck itself must catch basic damage to a clean volume.
fsck_selftest() {
    base="$OUT/selftest-clean.img"
    truncate -s 32M "$base"
    "$MKFS" -F 16 -s 1 "$base" >/dev/null   # -s 1: the offsets below assume it
    "$FSCK" -n "$base" >/dev/null || { echo "FAIL fsck rejects a clean mkfs image" >&2; exit 1; }

    bad="$OUT/selftest-fatdiff.img"          # second FAT copy differs from the first
    cp "$base" "$bad"
    off=$(( (1 + 256) * 512 + 8 ))           # reserved=1, fat_sectors=256 for this size
    printf '\377' | dd of="$bad" bs=1 seek=$off conv=notrunc 2>/dev/null
    if "$FSCK" -n "$bad" >/dev/null 2>&1; then echo "FAIL fsck missed differing FAT copies" >&2; exit 1; fi

    ok="$OUT/selftest-dirty.img"             # "dirty" volume flag in FAT[1] is not corruption
    cp "$base" "$ok"
    printf '\177' | dd of="$ok" bs=1 seek=$(( 1 * 512 + 3 )) conv=notrunc 2>/dev/null
    printf '\177' | dd of="$ok" bs=1 seek=$(( (1 + 256) * 512 + 3 )) conv=notrunc 2>/dev/null
    "$FSCK" -n "$ok" >/dev/null || { echo "FAIL fsck rejects a volume with only the dirty flag set" >&2; exit 1; }

    bad="$OUT/selftest-sig.img"              # boot signature wiped
    cp "$base" "$bad"
    printf '\000\000' | dd of="$bad" bs=1 seek=510 conv=notrunc 2>/dev/null
    if "$FSCK" -n "$bad" >/dev/null 2>&1; then echo "FAIL fsck missed missing boot signature" >&2; exit 1; fi

    bad="$OUT/selftest-lost.img"             # allocated cluster nobody owns
    cp "$base" "$bad"
    printf '\377\377' | dd of="$bad" bs=1 seek=$(( 1 * 512 + 20 )) conv=notrunc 2>/dev/null
    printf '\377\377' | dd of="$bad" bs=1 seek=$(( (1 + 256) * 512 + 20 )) conv=notrunc 2>/dev/null
    if "$FSCK" -n "$bad" >/dev/null 2>&1; then echo "FAIL fsck missed a lost cluster" >&2; exit 1; fi
    echo "PASS fsck self-test (clean and dirty-flag images accepted; FAT mismatch, bad signature, lost cluster rejected)"
}
fsck_selftest

make_image 12 2M
make_image 16 32M
make_image 32 128M

echo "All FAT boundary, multi-cluster, reuse, corruption, and directory tests passed."
