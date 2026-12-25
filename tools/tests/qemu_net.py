#!/usr/bin/env python3
"""The network under QEMU: IPv6 through a router (QEMU's own), between two computers without one, and many connections at once.

Needs what qemu_files.py needs, and ::1 on this computer. Usage: python tools/tests/qemu_net.py [part ...]
"""
import http.server, os, re, shutil, socket, sys, threading, time
import qemu_files
from qemu_files import ROOT, SYMS, Qemu, program

PORT = 5841                                    # and the next ones, two for each part
qemu_files.KEYS.update({":": "shift-semicolon", "[": "bracket_left", "]": "bracket_right", "&": "shift-7"})
BODY = b"it came over the network\n"
LONG = b"".join(b"%07d\n" % i for i in range(40000))        # more than any window

class Page(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        body = BODY if self.path == "/" else LONG
        self.send_response(200); self.send_header("Content-Length", str(len(body))); self.end_headers()
        self.wfile.write(body)
    def log_message(self, *_): pass

class Server6(http.server.ThreadingHTTPServer): address_family = socket.AF_INET6

def start(name, port, net):
    qemu_files.PORT = port
    disk = shutil.copy(os.path.join(ROOT, "ao-os.iso"), os.path.join(qemu_files.OUT, name + ".iso"))     # QEMU lets nobody else open it
    own = shutil.copy(os.path.join(qemu_files.OUT, "user.img"), os.path.join(qemu_files.OUT, name + ".img"))
    return Qemu(["-drive", "file=%s,format=raw,index=0,media=disk" % disk, "-drive", "file=%s,format=raw,if=ide,index=1" % own] + net)

failed = 0
def check(what, q, command, text, seconds=30):
    """The command, typed on q, shows what the pattern says."""
    global failed
    q.type("clear\n"); q.type(command + "\n")
    end, found = time.time() + seconds, None
    while not found and time.time() < end:
        found = re.search(text, q.screen(), re.M)
        if not found: time.sleep(0.3)
    failed += not found
    print(("ok   " if found else "FAIL ") + what, flush=True)
    if not found: print(q.screen())
    return found

def router():
    global failed
    six, four = Server6(("::1", 0), Page), http.server.ThreadingHTTPServer(("127.0.0.1", 0), Page)
    for s in (six, four): threading.Thread(target=s.serve_forever, daemon=True).start()
    echo = socket.socket(socket.AF_INET6, socket.SOCK_DGRAM)
    echo.bind(("::1", 0))
    def answer():
        while True:
            data, who = echo.recvfrom(2000); echo.sendto(data, who)
    threading.Thread(target=answer, daemon=True).start()
    q = start("router", PORT, ["-netdev", "user,id=n", "-device", "ne2k_pci,netdev=n"])
    try:
        q.wait_boot()
        q.type("cd /\n"); time.sleep(1)
        check("an address from the router", q, "netconf", r"ipv6: +fe80::\S+ +\(this network only\)\s+ipv6: +fec0::\S+ +\(\d+ s left\)\s+router: +fe80::2")
        check("ping the router", q, "ping fec0::2", r"(reply from fec0::2: time=\d+ ms\s+){4}")
        check("ping over IPv4", q, "ping 10.0.2.2", r"(reply from 10\.0\.2\.2: time=\d+ ms\s+){4}")
        check("the neighbours", q, "cat /proc/net/arp", r"^fe(80|c0)::2 52:")
        check("a page over IPv6", q, "wget http://[fec0::2]:%d/" % six.server_port, r"it came over the network\s+HTTP 200, 25 bytes from fec0::2")
        check("a page over IPv4", q, "wget http://10.0.2.2:%d/" % four.server_port, r"it came over the network\s+HTTP 200, 25 bytes from 10\.0\.2\.2")
        check("a long one", q, "wget http://[fec0::2]:%d/long long.txt" % six.server_port, r"Saved %d bytes" % len(LONG), 60)
        check("datagrams", q, "udpping.aob fec0::2 %d" % echo.getsockname()[1], r"failures: 0 of udpping")
        check("nobody listens there", q, "tcp-connect fec0::2 9", r"tcp-connect timed out")
        time.sleep(1)
        same = LONG in open(os.path.join(qemu_files.OUT, "router.img"), "rb").read()
        failed += not same
        print(("ok   " if same else "FAIL ") + "and nothing in it is wrong")
    finally: q.close()

def two():
    link = "127.0.0.1:%d" % (PORT + 100)
    a = start("a", PORT + 2, ["-netdev", "socket,id=n,listen=" + link, "-device", "virtio-net-pci,netdev=n,mac=52:54:00:00:00:0a"])
    try:
        b = start("b", PORT + 3, ["-netdev", "socket,id=n,connect=" + link, "-device", "ne2k_pci,netdev=n,mac=52:54:00:00:00:0b"])
        try:
            for q in (a, b): q.wait_boot(); q.type("cd /\n")
            here, there = [check("%s has an address" % name, q, "netconf", r"ipv6: +(fe80::\S+) +\(this").group(1) for name, q in (("one", a), ("the other", b))]
            check("they differ", a, "ping " + there, r"(reply from %s: time=\d+ ms\s+){4}" % there)
            check("a server", a, "httpd.aob &", r"started pid \d+")
            check("an echo", a, "udpecho.aob &", r"started pid \d+")
            check("ping the other way", b, "ping " + here, r"(reply from %s: time=\d+ ms\s+){4}" % here)
            check("a page from the other computer", b, "fetch.aob " + here, r"HTTP/1\.\d 200")
            check("datagrams", b, "udpping.aob %s 7" % here, r"failures: 0 of udpping")
            check("nobody listens there", b, "tcp-connect %s 9" % here, r"tcp-connect timed out", 5)
        finally: b.close()
    finally: a.close()

def fetch(port, path="/"):
    """What the server inside answers, over a connection of its own."""
    s = socket.create_connection(("127.0.0.1", port), 20)
    s.sendall(("GET %s HTTP/1.0\r\n\r\n" % path).encode())
    got = b""
    while True:
        more = s.recv(65536)
        if not more: return got
        got += more

def sockets():
    global failed
    def good(what, ok):
        global failed
        failed += not ok
        print(("ok   " if ok else "FAIL ") + what, flush=True)
    def serve(handle):
        s = socket.create_server(("127.0.0.1", 0), backlog=32)
        def loop():
            while True: threading.Thread(target=handle, args=(s.accept()[0],), daemon=True).start()
        threading.Thread(target=loop, daemon=True).start()
        return s.getsockname()[1]
    def echo(c):
        time.sleep(0.3)                        # so that all are open before the first is done
        while True:
            data = c.recv(3000)
            if not data: return
            c.sendall(data); time.sleep(0.01)
    kept = []
    with socket.socket() as s: s.bind(("127.0.0.1", 0)); closed = s.getsockname()[1]
    outside = PORT + 200
    q = start("sockets", PORT + 4, ["-netdev", "user,id=n,hostfwd=tcp:127.0.0.1:%d-:80" % outside, "-device", "ne2k_pci,netdev=n"])
    try:
        q.wait_boot(); q.type("cd /\n"); time.sleep(1)
        check("a program with many sockets", q, "sockets.aob 10.0.2.2 %d %d %d" % (serve(echo), serve(kept.append), closed), r"^failures: 0 of sockets", 90)
        check("a server", q, "httpd.aob &", r"listening on port 80")
        slow = [socket.create_connection(("127.0.0.1", outside), 20) for _ in range(3)]
        for s in slow: s.sendall(b"GET /lo")                  # and then nothing for a while
        lazy = socket.socket(); lazy.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4096); lazy.connect(("127.0.0.1", outside))
        lazy.sendall(b"GET /long.txt HTTP/1.0\r\n\r\n"); time.sleep(1)
        began = time.time(); body = fetch(outside); took = time.time() - began
        good("nobody waits for the slow ones (%.1f s)" % took, b"Served by AO OS" in body and took < 5)
        answers = []
        many = [threading.Thread(target=lambda: answers.append(fetch(outside, "/long.txt"))) for _ in range(4)]
        for t in many: t.start()
        for t in many: t.join(60)
        good("four files at once", len(answers) == 4 and all(a.endswith(b"\r\n\r\n" + LONG) for a in answers))
        for s in slow: s.sendall(b"ng.txt HTTP/1.0\r\n\r\n")
        good("the slow ones are served too", all(s.recv(12) == b"HTTP/1.1 200" for s in slow))
        for s in slow + [lazy]: s.close()
        good("and it goes on", all(b"Served by AO OS" in fetch(outside) for _ in range(20)))
        check("the shell answers", q, "echo still-here", r"^still-here")
    finally: q.close()

PARTS = [router, two, sockets]

def main():
    SYMS.update(qemu_files.kernel_symbols())
    qemu_files.OUT = os.path.join(ROOT, "build", "qemu-net" + "-".join([""] + sys.argv[1:]))
    files = {"UDPPING AOB": program("udpping"), "SOCKETS AOB": program("sockets"), "LONG    TXT": LONG}
    files.update({n.upper().ljust(8) + "AOB": program("../../../examples/" + n, called=n) for n in ("fetch", "httpd", "udpecho")})
    wanted = [p for p in PARTS if p.__name__ in sys.argv[1:] or len(sys.argv) == 1]
    qemu_files.make_disk(os.path.join(qemu_files.OUT, "user.img"), files)
    for part in wanted: part()
    return 1 if failed or not wanted else 0

if __name__ == "__main__":
    sys.exit(main())
