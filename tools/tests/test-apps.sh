#!/bin/sh
# Host unit tests of what the programs in apps/ work out without the system: each file in tools/tests/apps/ is one.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
if [ -n "${HOST_CC:-}" ]; then CC=$HOST_CC; elif command -v cc >/dev/null 2>&1; then CC=cc; else CC=gcc; fi
mkdir -p "$ROOT/build"
# Sums need numbers of 128 bits; compilers for 32 bits, like the one of MinGW.org, have none
WIDE=yes; printf '__int128 x;\n' | $CC -x c -fsyntax-only - 2>/dev/null || WIDE=
for test in "$ROOT"/tools/tests/apps/*.c; do
    case $WIDE$(basename "$test") in calc.c|sheet.c) echo "SKIP $(basename "$test" .c): $CC makes programs for 32 bits"; continue ;; esac
    out="$ROOT/build/app-$(basename "$test" .c)-test"
    $CC -std=gnu99 -Wall -Wextra -Werror -I"$ROOT/apps" -I"$ROOT/include" "$test" -o "$out"
    "$out"
done
