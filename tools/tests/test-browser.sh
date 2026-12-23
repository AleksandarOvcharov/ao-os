#!/bin/sh
# Host unit test for the browser's pages and addresses (apps/html.h).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
if [ -n "${HOST_CC:-}" ]; then CC=$HOST_CC; elif command -v cc >/dev/null 2>&1; then CC=cc; else CC=gcc; fi
mkdir -p "$ROOT/build"
$CC -std=gnu99 -Wall -Wextra -Werror -I"$ROOT/apps" -I"$ROOT/include" "$ROOT/tools/tests/browser_test.c" -o "$ROOT/build/browser-test"
"$ROOT/build/browser-test"
