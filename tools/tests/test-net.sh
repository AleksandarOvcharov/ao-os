#!/bin/sh
# Host-side unit tests for the network stack's parsers (checksums, DNS, HTTP).
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT="$ROOT/build/net-tests"
mkdir -p "$OUT"

if [ -n "${HOST_CC:-}" ]; then CC=$HOST_CC; elif command -v cc >/dev/null 2>&1; then CC=cc; else CC=gcc; fi
CFLAGS="-std=gnu99 -Wall -Wextra -Werror -O1 -I$ROOT/include -I$ROOT/tools/tests"
STR="$ROOT/kernel/lib/string.c"

for t in net_util net_dns net_http net_dhcp net_tcp net_listen net_ip6 net_firewall net_config; do
    # dns.c / http.c / dhcp.c are #included by their test so their static parsers are
    # reachable; net_util.c supplies checksums and formatters.
    $CC $CFLAGS -DNET_HOST_TEST "$ROOT/tools/tests/${t}_test.c" "$ROOT/kernel/net/core/util.c" "$ROOT/kernel/net/core/addr.c" "$STR" -o "$OUT/$t"
    "$OUT/$t"
done
