#!/usr/bin/env python3
"""A small HTTPS server for test-tls.sh: answers every request with one file.
(openssl s_server -WWW reads files in text mode on Windows.)

It also says whether the session is a resumed one. "liar 1.2" and "liar 1.3" instead: claims to resume a session that the client did not offer.

Usage: tls_server.py PORT CHAIN.pem KEY FILE [[liar] 1.2]
"""
import socket
import ssl
import sys
import threading


def lie(conn, version):
    hello = conn.recv(4096)
    number = hello[44:76]                      # record 5, message 4, version 2, random 32, length 1
    if version == "1.2":
        suite, extensions = b"\xc0\x2f", bytes.fromhex("00170000")
    else:
        suite, extensions = b"\x13\x01", bytes.fromhex("002b00020304" "002900020000" "00330024001d0020") + b"\x09" + bytes(31)
    body = b"\x03\x03" + b"r" * 32 + b"\x20" + number + suite + b"\0" + len(extensions).to_bytes(2, "big") + extensions
    message = b"\x02" + len(body).to_bytes(3, "big") + body
    conn.sendall(b"\x16\x03\x03" + len(message).to_bytes(2, "big") + message)
    conn.recv(100)

def main():
    port, chain, key, path = sys.argv[1:5]
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    version = ssl.TLSVersion.TLSv1_2 if sys.argv[5:] == ["1.2"] else ssl.TLSVersion.TLSv1_3
    context.minimum_version = version
    context.maximum_version = version
    context.load_cert_chain(chain, key)
    with open(path, "rb") as f:
        body = f.read()

    listener = socket.socket()
    listener.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)   # the port may still be in TIME_WAIT from the last test
    listener.bind(("127.0.0.1", int(port)))
    listener.listen()
    print("ACCEPT", file=sys.stderr, flush=True)     # as openssl says it
    def serve(conn):
        try:
            if sys.argv[5:6] == ["liar"]:
                return lie(conn, sys.argv[6])
            with context.wrap_socket(conn, server_side=True) as tls:
                request = b""
                while b"\r\n\r\n" not in request:
                    data = tls.recv(4096)
                    if not data:
                        break
                    request += data
                tls.sendall(b"HTTP/1.0 200 OK\r\nX-Session: %s\r\n\r\n" % (b"resumed" if tls.session_reused else b"new") + body)
                tls.unwrap().close()  # close_notify, then wait for the client's
        except (ssl.SSLError, OSError) as error:
            print(error, file=sys.stderr)

    while True:
        conn, _ = listener.accept()
        threading.Thread(target=serve, args=(conn,), daemon=True).start()

if __name__ == "__main__":
    main()
