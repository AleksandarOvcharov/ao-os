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

WRITE="$ROOT/build/ext4-write-test"
build() { ${HOST_CC:-cc} -std=gnu99 -Wall -Wextra -Werror -O2 -g -fsanitize=address,undefined -fno-sanitize-recover=all -I"$ROOT/include" \
    "$ROOT/tools/tests/$1" "$ROOT"/kernel/fs/ext4/*.c -o "$2"; }
build ext4_host_test.c "$BIN"
build ext4_write_test.c "$WRITE"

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
refused unknown "feature inline_data"
cp "$OUT/ext4.img" "$OUT/no-magic.img"
printf '\0' | dd of="$OUT/no-magic.img" bs=1 seek=1080 conv=notrunc 2>/dev/null
"$BIN" "$OUT/no-magic.img" refused
truncate -s 1M "$OUT/nothing.img"; "$BIN" "$OUT/nothing.img" refused

for i in ext2 ext4 ext4-small; do timeout 100 "$BIN" "$OUT/$i.img" damage 1500 & pids="$pids $!"; done
wait_all "a damaged volume: crashed or did not end"

# ── Writing ──
# Volumes that AO OS makes, with one group and with many, and with a last group that is too small to be one
for size in 16M 48M 129M 300M 40G; do
    truncate -s "$size" "$OUT/made.img"
    "$ROOT/build/ext4-write-test" "$OUT/made.img" format
    : > "$OUT/made.img"
done
new() {             # name, size, mke2fs options
    image="$OUT/$1.img"; size=$2; shift 2
    truncate -s "$size" "$image"
    mke2fs -q -F -t ext4 "$@" "$image" 2>/dev/null
}
OLD="-I 128 -O ^64bit,^metadata_csum,uninit_bg"
new empty 16M; new empty-old 16M -b 4096 $OLD; new full 16M; new full-4k 24M -b 4096
cp "$OUT/ext4.img" "$OUT/linux.img"; cp "$OUT/ext4-small.img" "$OUT/linux-small.img"; cp "$OUT/ext4-old.img" "$OUT/linux-old.img"
for i in empty empty-old linux linux-small linux-old; do "$WRITE" "$OUT/$i.img" all & pids="$pids $!"; done
wait_all "writing"
new made 48M; "$WRITE" "$OUT/made.img" format; "$WRITE" "$OUT/made.img" all
new made 48M; "$WRITE" "$OUT/made.img" format; "$WRITE" "$OUT/made.img" users
for i in full full-4k; do "$WRITE" "$OUT/$i.img" full & pids="$pids $!"; done
for i in ext4 ext4-small; do timeout 100 "$WRITE" "$OUT/$i.img" damage 1000 & pids="$pids $!"; done
wait_all "a full or a damaged volume"

# ext2 and ext3 are for reading only
for i in ext2 ext3; do "$WRITE" "$OUT/$i.img" show hello.txt | tr '\n' ' ' | grep -q "read only.*hello from Linux" || { echo "FAIL $i" >&2; exit 1; }; done

# What Linux left in the journal: block 9000 is written twice, and 9001 once and then not to be written any more
head -c 3072 /dev/zero | tr '\0' 'a' > "$OUT/a"; head -c 1024 /dev/zero | tr '\0' 'b' > "$OUT/b"
printf '\300\073\071\230' > "$OUT/escaped"; head -c 1020 /dev/zero | tr '\0' 'c' >> "$OUT/escaped"     # begins like one of the journal's own
for sums in "" "-c -v 2" "-c -v 3"; do
    new journal 16M -b 1024
    cat > "$OUT/commands" <<D
jo $sums
jw -b 9000,9001,9002 $OUT/a
jw -b 9000 $OUT/b
jw -r 9001
jw -b 9003 $OUT/escaped
jc
D
    debugfs -w -f "$OUT/commands" "$OUT/journal.img" >/dev/null 2>&1
    dumpe2fs -h "$OUT/journal.img" 2>/dev/null | grep -q needs_recovery || { echo "FAIL debugfs wrote no journal" >&2; exit 1; }
    "$WRITE" "$OUT/journal.img" show | grep -qx ext4 || { echo "FAIL a journal ($sums)" >&2; exit 1; }
    seen=$(for b in 9000 9001 9002 9003; do dd if="$OUT/journal.img" bs=1024 skip=$b count=1 2>/dev/null | tr '\0' '.' | cut -c 5; done | tr -d '\n')
    [ "$seen" = "b.ac" ] || { echo "FAIL the journal ($sums) left '$seen'" >&2; exit 1; }
    e2fsck -fn "$OUT/journal.img" >/dev/null 2>&1 || { echo "FAIL not sound after the journal ($sums)" >&2; exit 1; }
    echo "PASS the journal of Linux ($sums)"
done

# Power cuts. In memory, because e2fsck waits for the disk each time
CUTS="$OUT"; [ -w /dev/shm ] && CUTS=$(mktemp -d /dev/shm/ao-ext4.XXXXXX) && trap 'rm -rf "${CUTS:?}"' EXIT
OUT=$CUTS
for i in 0 1 2 3; do
    new "small$i" 8M -b 1024; new "large$i" 16M -b 4096
    { "$WRITE" "$OUT/small$i.img" power $i 4 && "$WRITE" "$OUT/large$i.img" power $i 4; } & pids="$pids $!"
done
wait_all "a power cut"
echo "All ext4 tests passed."
