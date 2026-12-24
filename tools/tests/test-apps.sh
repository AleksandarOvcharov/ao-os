#!/bin/sh
# Host unit tests of what the programs in apps/ work out without the system: each file in tools/tests/apps/ is one.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
if [ -n "${HOST_CC:-}" ]; then CC=$HOST_CC; elif command -v cc >/dev/null 2>&1; then CC=cc; else CC=gcc; fi
mkdir -p "$ROOT/build"
for test in "$ROOT"/tools/tests/apps/*.c; do
    out="$ROOT/build/app-$(basename "$test" .c)-test"
    $CC -std=gnu99 -Wall -Wextra -Werror -I"$ROOT/apps" -I"$ROOT/include" "$test" -o "$out"
    "$out"
done
