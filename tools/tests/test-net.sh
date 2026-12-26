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

# The whole stack, with damaged input. The kernel reads numbers at odd addresses, as x86 allows.
N="$ROOT/kernel/net"
$CC $CFLAGS -fno-sanitize=alignment -DNET_HOST_TEST "$ROOT/tools/tests/net_damage_test.c" "$N/core/util.c" "$N/core/addr.c" "$N/core/lines.c" "$N"/ip/*.c "$N"/ip6/*.c "$N"/link/*.c \
    "$N/transport/udp.c" "$N"/transport/tcp/*.c "$N"/firewall/*.c "$N/config/settings.c" "$N/dhcp/message.c" "$N/dns/message.c" \
    "$N/http/url.c" "$N/http/headers.c" "$N/http/body.c" "$STR" -o "$OUT/net_damage"
"$OUT/net_damage"
