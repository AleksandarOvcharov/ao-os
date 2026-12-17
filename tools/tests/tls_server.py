#!/usr/bin/env python3
"""A small HTTPS server for test-tls.sh: answers every request with one file.
(openssl s_server -WWW reads files in text mode on Windows.)

Usage: tls_server.py PORT CHAIN.pem KEY FILE [1.2]
"""
import socket
import ssl
import sys
import threading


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
    def serve(conn):
        try:
            with context.wrap_socket(conn, server_side=True) as tls:
                request = b""
                while b"\r\n\r\n" not in request:
                    data = tls.recv(4096)
                    if not data:
                        break
                    request += data
                tls.sendall(b"HTTP/1.0 200 OK\r\n\r\n" + body)
                tls.unwrap().close()  # close_notify, then wait for the client's
        except (ssl.SSLError, OSError) as error:
            print(error, file=sys.stderr)

    while True:
        conn, _ = listener.accept()
        threading.Thread(target=serve, args=(conn,), daemon=True).start()

if __name__ == "__main__":
    main()
