#!/bin/sh
# Host unit test of what the browser (apps/window/browser/) makes of addresses and pages.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
if [ -n "${HOST_CC:-}" ]; then CC=$HOST_CC; elif command -v cc >/dev/null 2>&1; then CC=cc; else CC=gcc; fi
mkdir -p "$ROOT/build"
$CC -std=gnu99 -Wall -Wextra -Werror -O1 -I"$ROOT/include" -I"$ROOT/kernel/net/http" -include "$ROOT/tools/tests/browser_host.h" "$ROOT/tools/tests/browser_host_test.c" \
    "$ROOT/apps/window/browser/net/url.c" "$ROOT/apps/window/browser/net/cookies.c" "$ROOT/kernel/net/http/url.c" "$ROOT/kernel/net/http/headers.c" "$ROOT"/apps/window/browser/page/*.c -o "$ROOT/build/browser-host-test"
"$ROOT/build/browser-host-test"
