#!/bin/sh
# The ext4 driver with images made by Linux's own tools (e2fsprogs), intact and damaged.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT="$ROOT/build/ext4-tests"
BIN="$ROOT/build/ext4-host-test"
PATH="$PATH:/usr/sbin:/sbin"
command -v mke2fs >/dev/null || { echo "test-ext4 needs mke2fs, debugfs and e2fsck (package e2fsprogs)" >&2; exit 1; }
rm -rf "$OUT"
mkdir -p "$OUT/files"

${HOST_CC:-cc} -std=gnu99 -Wall -Wextra -Werror -O2 -g -fsanitize=address,undefined -fno-sanitize-recover=all -I"$ROOT/include" \
    "$ROOT/tools/tests/ext4_host_test.c" "$ROOT"/kernel/fs/ext4/*.c -o "$BIN"

python3 - "$OUT/files" <<'P'
import os, random, sys
os.chdir(sys.argv[1]); random.seed(5)
def put(name, data): open(name, "wb").write(data)
put("empty", b""); put("hello.txt", b"hello from Linux\n"); put("block", random.randbytes(4096)); put("large.bin", random.randbytes(3000001))
os.makedirs("one/two/three"); put("one/two/three/deep.txt", b"deep")
put("Здравей, свят.txt", "текст".encode()); put("日本.txt", b"two letters that the code page lacks"); put("n" * 255, b"longest name")
os.mkdir("many")
for i in range(700): put("many/file number %d with quite a long name" % i, b"%d" % i)
with open("holes", "wb") as f:                      # more pieces than fit in an inode, or in one block of the tree
    for i in range(900): f.seek(i * 24576); f.write(b"piece %d" % i)
with open("far", "wb") as f:                        # the third level of ext2's lists
    f.write(b"start"); f.seek(70 << 20); f.write(b"end"); f.truncate(75 << 20)
os.symlink("hello.txt", "short link"); os.symlink("one/two/" + "./" * 60 + "three/deep.txt", "long link")
os.symlink("/one/two", "folder link"); os.symlink("../../hello.txt", "one/two/up"); os.symlink("short link", "link to a link")
os.symlink("circle", "circle"); os.symlink("nowhere", "broken")
P

pids=
wait_all() { for p in $pids; do wait "$p" || { echo "FAIL $1" >&2; exit 1; }; done; pids=; }

make_image() {      # name, type, mke2fs options
    image="$OUT/$1.img"; type=$2; shift 2
    truncate -s 64M "$image"
    mke2fs -q -F -t "$type" -d "$OUT/files" "$@" "$image"
    e2fsck -fyD "$image" >/dev/null 2>&1 || [ $? -le 1 ]          # -D: large folders get an index
    "$BIN" "$image" same "$OUT/files"
}
make_image ext2 ext2 -b 1024 & pids="$pids $!"
make_image ext3 ext3 -b 2048 & pids="$pids $!"
make_image ext4 ext4 -b 4096 & pids="$pids $!"
make_image ext4-small ext4 -b 1024 -g 1024 & pids="$pids $!"
make_image ext4-old ext4 -b 4096 -I 128 -O ^64bit,^metadata_csum,^flex_bg & pids="$pids $!"
wait_all "an image is not read right"

# Space that is reserved but was never written reads as zeros, not as what was there before
printf 'secret%0.s' $(seq 3000) > "$OUT/secret"
truncate -s 18000 "$OUT/zeros"
mkdir "$OUT/reserved"; cp "$OUT/zeros" "$OUT/reserved/file"
truncate -s 8M "$OUT/reserved.img"
mke2fs -q -F -t ext4 -b 1024 "$OUT/reserved.img"
debugfs -w "$OUT/reserved.img" >/dev/null 2>&1 <<D
write $OUT/secret old
rm old
write $OUT/zeros file
fallocate file 0 17
D
debugfs -R "ex file" "$OUT/reserved.img" 2>/dev/null | grep -q Uninit || { echo "FAIL the image has no reserved space" >&2; exit 1; }
"$BIN" "$OUT/reserved.img" same "$OUT/reserved"

refused() {         # name, what debugfs does to a good image
    cp "$OUT/ext4.img" "$OUT/$1.img"
    debugfs -w -R "$2" "$OUT/$1.img" >/dev/null 2>&1
    "$BIN" "$OUT/$1.img" refused
}
refused unclean "feature needs_recovery"
refused unknown "feature inline_data"
cp "$OUT/ext4.img" "$OUT/no-magic.img"
printf '\0' | dd of="$OUT/no-magic.img" bs=1 seek=1080 conv=notrunc 2>/dev/null
"$BIN" "$OUT/no-magic.img" refused
truncate -s 1M "$OUT/nothing.img"; "$BIN" "$OUT/nothing.img" refused

for i in ext2 ext4 ext4-small; do timeout 100 "$BIN" "$OUT/$i.img" damage 1500 & pids="$pids $!"; done
wait_all "a damaged volume: crashed or did not end"
echo "All ext4 tests passed."
