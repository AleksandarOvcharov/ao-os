#!/usr/bin/env python3
"""The network under QEMU: IPv6 through a router (QEMU's own), and between two computers without one.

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
        check("an address from the router", q, "netconf", r"ipv6: +fe80::\S+ +\(this network only\)\s+ipv6: +fec0::\S+ +\(\d+ s left\)\s+router: +fe80::2\s+dns: +fec0::3")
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

PARTS = [router, two]

def main():
    SYMS.update(qemu_files.kernel_symbols())
    qemu_files.OUT = os.path.join(ROOT, "build", "qemu-net" + "-".join([""] + sys.argv[1:]))
    files = {"UDPPING AOB": program("udpping")}
    files.update({n.upper().ljust(8) + "AOB": program("../../../examples/" + n, called=n) for n in ("fetch", "httpd", "udpecho")})
    wanted = [p for p in PARTS if p.__name__ in sys.argv[1:] or len(sys.argv) == 1]
    qemu_files.make_disk(os.path.join(qemu_files.OUT, "user.img"), files)
    for part in wanted: part()
    return 1 if failed or not wanted else 0

if __name__ == "__main__":
    sys.exit(main())
