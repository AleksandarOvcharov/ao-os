#!/bin/sh
# Host tests for kernel/crypto and kernel/net/tls: published vectors, signatures
# made by openssl, and real handshakes against "openssl s_server" with a
# throw-away certificate authority. Needs openssl, python and a host compiler.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT="$ROOT/build/tls-tests"
rm -rf "$OUT"
mkdir -p "$OUT/www"
cd "$OUT"

if [ -n "${HOST_CC:-}" ]; then CC=$HOST_CC; elif command -v cc >/dev/null 2>&1; then CC=cc; else CC=gcc; fi
PY=$(command -v python3 || command -v python)
export MSYS2_ARG_CONV_EXCL='/CN='      # Git Bash: -subj is not a path
PORT=${TLS_TEST_PORT:-44330}
SERVER=
stop() { [ -z "$SERVER" ] || { kill "$SERVER" 2>/dev/null || true; wait "$SERVER" 2>/dev/null || true; SERVER=; }; : > server.log; }
trap stop EXIT
fail() { echo "FAIL: $1"; exit 1; }
quiet() { "$@" >openssl.log 2>&1 || { cat openssl.log; exit 1; }; }

# ── A certificate authority, an intermediate and server certificates ─────
rsa() { quiet openssl genpkey -algorithm RSA -pkeyopt "rsa_keygen_bits:$2" -out "$1.key"; }
ec()  { quiet openssl genpkey -algorithm EC -pkeyopt "ec_paramgen_curve:$2" -out "$1.key"; }

cat > ext.cnf <<'EOF'
[ca]
basicConstraints=critical,CA:TRUE
keyUsage=critical,keyCertSign,cRLSign
[encipher]
basicConstraints=CA:FALSE
keyUsage=critical,keyEncipherment
extendedKeyUsage=serverAuth
subjectAltName=DNS:ao.test
[leaf]
basicConstraints=CA:FALSE
extendedKeyUsage=serverAuth
subjectAltName=DNS:ao.test,DNS:*.wild.ao.test,IP:127.0.0.1,IP:::1
EOF

selfsigned() { # name
    quiet openssl req -new -key "$1.key" -subj "/CN=$1" -out "$1.csr"
    quiet openssl x509 -req -in "$1.csr" -signkey "$1.key" -sha384 -days 30 \
        -extfile ext.cnf -extensions ca -out "$1.pem"
}
issue() { # name issuer section digest [x509 date options...]
    name=$1; issuer=$2; section=$3; digest=$4; shift 4
    quiet openssl req -new -key "$name.key" -subj "/CN=$name" -out "$name.csr"
    quiet openssl x509 -req -in "$name.csr" -CA "$issuer.pem" -CAkey "$issuer.key" -CAcreateserial \
        "-$digest" -extfile ext.cnf -extensions "$section" -out "$name.pem" "$@"
}

rsa root 4096;      selfsigned root
rsa other 2048;     selfsigned other
ec inter secp384r1; issue inter root ca sha256 -days 20
rsa leafrsa 2048;   issue leafrsa inter leaf sha384 -days 10
ec leafp256 prime256v1; issue leafp256 inter leaf sha256 -days 10
ec leafp384 secp384r1;  issue leafp384 root leaf sha512 -days 10
ec old prime256v1;  issue old root leaf sha256 -not_before 20200101000000Z -not_after 20200201000000Z
ec stray prime256v1; issue stray other leaf sha256 -days 10
ec nosign prime256v1; issue nosign root encipher sha256 -days 10

"$PY" "$ROOT/tools/gen-roots.py" root.pem --all -o roots.c >/dev/null

# ── Build ────────────────────────────────────────────────────────────────
SOCKETS=
case "$(uname -s)" in MINGW*|MSYS*) SOCKETS=-lws2_32 ;; esac
SOURCES="$ROOT/tools/tests/tls_test.c roots.c $ROOT/kernel/net/core/util.c $ROOT/kernel/net/core/addr.c"
for f in "$ROOT"/kernel/crypto/*.c "$ROOT"/kernel/crypto/*/*.c "$ROOT"/kernel/net/tls/*.c; do
    case "$f" in */net/tls/roots.c) ;; *) SOURCES="$SOURCES $f" ;; esac
done
# -iquote: "string.h" is the kernel's, <string.h> stays the system's.
$CC -std=gnu99 -Wall -Wextra -Werror -O2 -iquote "$ROOT/include" -iquote "$ROOT/kernel/net/tls" \
    -iquote "$ROOT/kernel/crypto" $SOURCES $SOCKETS -o tls_test

# ── Known answers ────────────────────────────────────────────────────────
./tls_test vectors
echo "vectors: ok"
./tls_test random
echo "random generator: ok"

# ── Signatures from openssl ──────────────────────────────────────────────
printf 'AO OS signature test message\n' > msg
check() { # alg key digest [openssl sigopts...]
    alg=$1; key=$2; digest=$3; shift 3
    quiet openssl dgst "-$digest" -sign "$key.key" "$@" -out sig msg
    quiet openssl pkey -in "$key.key" -pubout -outform DER -out pub.der
    ./tls_test verify "$alg" pub.der msg sig || fail "signature $alg with $key (code $?)"
}
PSS="-sigopt rsa_padding_mode:pss -sigopt rsa_pss_saltlen:digest"
check 401 leafrsa sha256
check 501 root sha384
check 601 root sha512
check 804 leafrsa sha256 $PSS
check 805 root sha384 $PSS
check 806 leafrsa sha512 $PSS
for i in 1 2 3 4 5 6 7 8; do       # several: r and s vary in length
    check 403 leafp256 sha256
    check 503 inter sha384
    check 603 leafp256 sha512
done
echo "signatures: ok"

# ── What a server sends, damaged ─────────────────────────────────────────
check 401 leafrsa sha256
for c in leafrsa inter; do quiet openssl x509 -in $c.pem -outform DER -out $c.der; done
./tls_test damage leafrsa.der inter.der pub.der msg sig

# ── Handshakes ───────────────────────────────────────────────────────────
"$PY" - <<'EOF'
import random
random.seed(1)
open('www/big.bin', 'wb').write(bytes(random.getrandbits(8) for _ in range(200000)))
EOF

ready() { # until the server says that it listens
    for i in $(seq 200); do if grep -q ACCEPT server.log; then return 0; fi; sleep 0.05; done
    cat server.log; fail "no server"
}
serve() { # certificate [s_server options...]
    stop
    cert=$1; shift
    chain=
    case "$cert" in leafrsa|leafp256) chain="-cert_chain inter.pem" ;; esac
    openssl s_server -accept "$PORT" -cert "$cert.pem" -key "$cert.key" $chain \
        "${VERSION:--tls1_3}" -www "$@" >server.log 2>&1 &
    SERVER=$!
    ready
}
page() { # host label [text the status page must contain]
    ./tls_test get "$1" "$PORT" / reply > client.log || { cat client.log server.log; fail "$2"; }
    grep -q "${3:-200 ok}" reply || fail "$2: unexpected answer"
    echo "$2: ok"
}
again() { # host label text the status page must contain at the second visit
    ./tls_test twice "$1" "$PORT" / reply > client.log || { cat client.log server.log; fail "$2"; }
    grep -q "$3" reply || { grep "New\|Reused" reply; fail "$2"; }
    echo "$2: ok"
}
pyserve() { # arguments after the port, certificate and key
    stop
    "$PY" "$ROOT/tools/tests/tls_server.py" "$PORT" fullchain.pem leafrsa.key "$@" 2>server.log &
    SERVER=$!
    ready
}
sessions() { # label
    ./tls_test resume ao.test a.wild.ao.test "$PORT" > client.log || { cat client.log server.log; fail "$1"; }
    echo "$1: ok"
}
refused() { # host expected-message label
    if ./tls_test get "$1" "$PORT" / reply > client.log; then fail "$3 was accepted"; fi
    grep -q "$2" client.log || { cat client.log; fail "$3: unexpected message"; }
    echo "$3 refused: ok"
}

serve leafrsa -ciphersuites TLS_CHACHA20_POLY1305_SHA256
page ao.test "RSA chain, ChaCha20" TLS_CHACHA20_POLY1305_SHA256
page a.wild.ao.test "wildcard name"
page 127.0.0.1 "IP address name"
page "[::1]" "IPv6 address name"
refused "[::2]" "different host" "wrong IPv6 address"
refused other.test "different host" "wrong host name"
refused a.b.wild.ao.test "different host" "wildcard over two labels"

serve leafrsa -ciphersuites TLS_AES_128_GCM_SHA256
page ao.test "RSA chain, AES-128-GCM" TLS_AES_128_GCM_SHA256
serve leafp256
page ao.test "ECDSA P-256 chain"
serve leafp384
page ao.test "ECDSA P-384, issued by the root"
serve leafp256 -verify 1
page ao.test "server asking for a client certificate"

# A download of many records, byte for byte.
cat leafrsa.pem inter.pem > fullchain.pem
pyserve www/big.bin
./tls_test get ao.test "$PORT" /big.bin reply > client.log || { cat client.log server.log; fail "download"; }
"$PY" -c "
import sys
data = open('reply', 'rb').read().split(b'\r\n\r\n', 1)[1]
sys.exit(data != open('www/big.bin', 'rb').read())" || fail "download: wrong data"
echo "200000 byte download: ok"
./tls_test many ao.test "$PORT" /big.bin > client.log || { cat client.log server.log; fail "several connections"; }
echo "many connections at once, and one too many refused: ok"

# Sessions: which are taken up again, and which must not be.
pyserve msg
sessions "resumed sessions"
pyserve msg liar 1.3
refused ao.test "never existed" "resuming what was not offered"
for suite in TLS_AES_128_GCM_SHA256 TLS_CHACHA20_POLY1305_SHA256; do
    serve leafp256 -ciphersuites "$suite"
    again ao.test "resumed with $suite" "Reused, TLSv1.3, Cipher is $suite"
done
serve leafp256 -no_ticket
again ao.test "tickets that are only numbers" "Reused, TLSv1.3"
serve leafp256 -num_tickets 0
again ao.test "a server without tickets" "New, TLSv1.3"

serve old
refused ao.test "expired" "expired certificate"
serve nosign
refused ao.test "may not be used for signing" "certificate that may not sign"
serve stray
refused ao.test "not signed by a trusted" "unknown authority"
serve leafp256 -groups P-256
page ao.test "TLS 1.3 with P-256 key exchange"
serve leafp256 -groups P-384
refused ao.test "unsupported key exchange" "1.3 server with P-384 key exchange only"

# ── TLS 1.2 ──────────────────────────────────────────────────────────────
VERSION=-tls1_2
for suite in ECDHE-RSA-AES128-GCM-SHA256 ECDHE-RSA-CHACHA20-POLY1305; do
    serve leafrsa -cipher "$suite"
    page ao.test "1.2 $suite" "$suite"
done
for suite in ECDHE-ECDSA-AES128-GCM-SHA256 ECDHE-ECDSA-CHACHA20-POLY1305; do
    serve leafp256 -cipher "$suite"
    page ao.test "1.2 $suite" "$suite"
done
serve leafrsa -cipher ECDHE-RSA-AES256-GCM-SHA384
page ao.test "1.2 ECDHE-RSA-AES256-GCM-SHA384" ECDHE-RSA-AES256-GCM-SHA384
serve leafp256 -cipher ECDHE-ECDSA-AES256-GCM-SHA384
page ao.test "1.2 ECDHE-ECDSA-AES256-GCM-SHA384" ECDHE-ECDSA-AES256-GCM-SHA384
serve leafrsa -cipher ECDHE-RSA-AES256-GCM-SHA384 -no_ems
page ao.test "1.2 AES-256 without extended master secret"
serve leafrsa -groups P-256
page ao.test "1.2 with P-256 key exchange"
serve leafp384 -groups X25519:P-384
page ao.test "1.2 P-384 certificate"
serve leafrsa -groups P-384
page ao.test "1.2 with P-384 key exchange"
serve leafrsa -sigalgs rsa_pkcs1_sha256
page ao.test "1.2 signed with PKCS#1"
serve leafrsa -verify 1
page ao.test "1.2 server asking for a client certificate"
serve leafrsa -no_ems
page ao.test "1.2 without extended master secret"

pyserve www/big.bin 1.2
./tls_test get ao.test "$PORT" /big.bin reply > client.log || { cat client.log server.log; fail "1.2 download"; }
"$PY" -c "
import sys
data = open('reply', 'rb').read().split(b'\r\n\r\n', 1)[1]
sys.exit(data != open('www/big.bin', 'rb').read())" || fail "1.2 download: wrong data"
echo "1.2 200000 byte download: ok"
./tls_test many ao.test "$PORT" /big.bin > client.log || { cat client.log server.log; fail "1.2 several connections"; }
echo "1.2 many connections at once: ok"

pyserve msg 1.2
sessions "1.2 resumed sessions"
pyserve msg liar 1.2
refused ao.test "never existed" "1.2 resuming what was not offered"
for suite in ECDHE-ECDSA-AES128-GCM-SHA256 ECDHE-ECDSA-AES256-GCM-SHA384 ECDHE-ECDSA-CHACHA20-POLY1305; do
    serve leafp256 -cipher "$suite"
    again ao.test "1.2 resumed with $suite" "Reused, TLSv1.2, Cipher is $suite"
done
serve leafp256 -no_ems
again ao.test "1.2 not resumed without extended master secret" "New, TLSv1.2"
serve leafp256 -no_ticket
again ao.test "1.2 a server without tickets" "New, TLSv1.2"

serve old
refused ao.test "expired" "1.2 expired certificate"
serve leafrsa -cipher ECDHE-RSA-AES128-SHA256
refused ao.test "refused the handshake" "1.2 server with CBC only"
serve leafrsa -cipher AES128-GCM-SHA256
refused ao.test "refused the handshake" "1.2 server without forward secrecy"
VERSION=-tls1_1
serve leafrsa -cipher "DEFAULT:@SECLEVEL=0"
refused ao.test "refused the handshake\|older than TLS 1.2" "TLS 1.1 server"

stop
echo "TLS tests passed."
