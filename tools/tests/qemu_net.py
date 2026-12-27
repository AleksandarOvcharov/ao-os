#!/usr/bin/env python3
"""The network under QEMU: IPv6 through a router (QEMU's own), between two computers without one, many connections at once, TLS and its sessions, the firewall, and the settings.

Needs what qemu_files.py needs, ::1 on this computer, and openssl for the part tls. Usage: python tools/tests/qemu_net.py [router|two|sockets|tls|firewall|config]
"""
import http.server, os, re, shutil, socket, ssl, subprocess, sys, threading, time
import qemu_aode, qemu_files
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

def start(name, port, net, patch=()):
    """patch: [(symbol, bytes)] to write over in the kernel of this computer."""
    qemu_files.PORT = port
    disk = shutil.copy(os.path.join(ROOT, "ao-os.iso"), os.path.join(qemu_files.OUT, name + ".iso"))     # QEMU lets nobody else open it
    with open(disk, "r+b") as f:
        for symbol, data in patch: f.seek(7 * 512 + SYMS[symbol] - 0x100000); f.write(data)      # BOOT_KERNEL_LBA, linker.ld
    own = shutil.copy(os.path.join(qemu_files.OUT, "user.img"), os.path.join(qemu_files.OUT, name + ".img"))
    return Qemu(["-drive", "file=%s,format=raw,index=0,media=disk" % disk, "-drive", "file=%s,format=raw,if=ide,index=1" % own] + net)

failed = 0
def check(what, q, command, text, seconds=30, every=None):
    """The command, typed on q, shows what the pattern says; typed again every so many seconds, if it may be too early."""
    global failed
    end, found, typed = time.time() + seconds, None, 0
    while not found and time.time() < end:
        if not typed or every and time.time() - typed > every:
            q.type("clear\n"); q.type(command + "\n"); typed = time.time()
        found = re.search(text, q.screen(), re.M)
        if not found: time.sleep(0.3)
    failed += not found
    print(("ok   " if found else "FAIL ") + what, flush=True)
    if not found: print(q.screen())
    return found

def good(what, ok):
    global failed
    failed += not ok
    print(("ok   " if ok else "FAIL ") + what, flush=True)

def background(q, command):
    """Starts a server. What it does afterwards says whether it runs: its first words and the prompt can be mixed."""
    q.type("clear\n"); q.type(command + "\n"); time.sleep(2)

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
        check("an address from the router", q, "netconf", r"ipv6: +fe80::\S+ +\(this network only\)\s+ipv6: +fec0::\S+ +\(\d+ s left\)\s+router: +fe80::2", every=3)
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
            here, there = [check("%s has an address" % name, q, "netconf", r"ipv6: +(fe80::\S+) +\(this", every=3).group(1) for name, q in (("one", a), ("the other", b))]
            check("they differ", a, "ping " + there, r"(reply from %s: time=\d+ ms\s+){4}" % there)
            background(a, "httpd.aob &")
            background(a, "udpecho.aob &")
            check("ping the other way", b, "ping " + here, r"(reply from %s: time=\d+ ms\s+){4}" % here)
            check("a page from the other computer", b, "fetch.aob " + here, r"HTTP/1\.\d 200")
            check("datagrams", b, "udpping.aob %s 7" % here, r"failures: 0 of udpping")
            check("nobody listens there", b, "tcp-connect %s 9" % here, r"tcp-connect timed out", 5)
            check("an address by hand", a, "netconf ip 192.168.7.1/24", r"ip: +192\.168\.7\.1 +\(fixed\)\s+netmask: 255\.255\.255\.0\s+gateway: none")
            check("and on the other", b, "netconf ip 192.168.7.2/24", r"ip: +192\.168\.7\.2 +\(fixed\)")
            check("ping over IPv4", b, "ping 192.168.7.1", r"(reply from 192\.168\.7\.1: time=\d+ ms\s+){4}")
            check("nobody gives addresses here", b, "netconf ip dhcp", r"no DHCP server answered")
            check("so the old one stays", b, "netconf", r"ip: +192\.168\.7\.2 ")
            check("one lets nothing in", a, "firewall add deny in", r"^ 1 +deny in +used 0")
            check("no ping", b, "ping " + here, r"(request timed out.*\s+){4}")
            check("no page", b, "fetch.aob " + here, r"cannot connect|failed", 40)
            check("but one still gets answers", a, "ping " + there, r"(reply from %s: time=\d+ ms\s+){4}" % there)
            check("a rule for this neighbour", a, "firewall add 1 allow in from " + there, r"^ 1 +allow in from %s +used 0" % there)
            check("a page again", b, "fetch.aob " + here, r"HTTP/1\.\d 200")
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

def listen(handle):
    s = socket.create_server(("127.0.0.1", 0), backlog=64)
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

def sockets():
    kept = []
    with socket.socket() as s: s.bind(("127.0.0.1", 0)); closed = s.getsockname()[1]
    outside = PORT + 200
    q = start("sockets", PORT + 4, ["-netdev", "user,id=n,hostfwd=tcp:127.0.0.1:%d-:80" % outside, "-device", "ne2k_pci,netdev=n"])
    try:
        q.wait_boot(); q.type("cd /\n"); time.sleep(1)
        check("a program with many sockets", q, "sockets.aob 10.0.2.2 %d %d %d" % (listen(echo), listen(kept.append), closed), r"^failures: 0 of sockets", 90)
        background(q, "httpd.aob &")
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

def firewall():
    global failed
    def good(what, ok):
        global failed
        failed += not ok
        print(("ok   " if ok else "FAIL ") + what, flush=True)
    def shut(port):
        s = socket.create_connection(("127.0.0.1", port), 20)      # to QEMU, which then tries inside
        s.settimeout(4)
        try: s.sendall(b"GET / HTTP/1.0\r\n\r\n"); return not s.recv(100)
        except OSError: return True
        finally: s.close()
    web, echo = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Page), socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    threading.Thread(target=web.serve_forever, daemon=True).start()
    echo.bind(("127.0.0.1", 0))
    def answer():
        while True:
            data, who = echo.recvfrom(2000); echo.sendto(data, who)
    threading.Thread(target=answer, daemon=True).start()
    one, other = PORT + 300, PORT + 301
    page = "wget http://10.0.2.2:%d/" % web.server_port
    q = start("firewall", PORT + 6, ["-netdev", "user,id=n,hostfwd=tcp:127.0.0.1:%d-:80,hostfwd=tcp:127.0.0.1:%d-:81" % (one, other), "-device", "ne2k_pci,netdev=n"])
    try:
        q.wait_boot(); q.type("cd /\n"); time.sleep(1)
        check("no rules at first", q, "firewall", r"^ +everything else is allowed +used \d+")
        background(q, "httpd.aob &")
        good("everyone may come in", b"Served by AO OS" in fetch(one))
        check("a rule that makes no sense", q, "firewall add deny in port 0", r"^firewall: a port is a number")
        check("nothing may come in", q, "firewall add deny in", r"^ 1 +deny in +used 0")
        good("the server cannot be reached", shut(one))
        check("a page from outside", q, page, r"it came over the network\s+HTTP 200")
        check("datagrams get their answers", q, "udpping.aob 10.0.2.2 %d" % echo.getsockname()[1], r"failures: 0 of udpping")
        check("a new address", q, "dhcp", r"10\.0\.2\.15")
        q.type("clear\n"); q.type("firewall add 1 allow in tcp port 80 from 10.0.2.0/24\n"); time.sleep(1)
        # The rules again and again, here and below: who was refused above may try once more now, and the server writes that between them
        check("a server for this network", q, "firewall", r"^ 1 +allow in tcp port 80 from 10\.0\.2\.0/24 +used \d+\s+2 +deny in +used [1-9]", every=3)
        good("it is reached again", b"Served by AO OS" in fetch(one))
        q.type("clear\n"); q.type("firewall add deny out tcp port %d\n" % web.server_port); time.sleep(1)
        check("a place that is forbidden", q, "firewall", r"^ 3 +deny out tcp port", every=3)
        check("is not reached", q, page, r"^wget failed: could not connect", 10)
        q.type("clear\n"); q.type("firewall del 3\n"); time.sleep(1)
        check("and then is", q, "firewall", r"2 +deny in +used \d+\s+everything else", every=3)
        check("a page again", q, page, r"it came over the network\s+HTTP 200")
        q.type("reboot\n"); time.sleep(4); q.wait_boot(); q.type("cd /\n"); time.sleep(1)
        check("the rules are there after a restart", q, "firewall", r"^ 1 +allow in tcp port 80 from 10\.0\.2\.0/24 +used \d+\s+2 +deny in")
        background(q, "httpd.aob &")
        background(q, "httpd.aob 81 &")
        good("one is open, the other is not", b"Served by AO OS" in fetch(one) and shut(other))
        q.type("write /etc/firewall.cfg alow in\n"); time.sleep(1)
        check("a file that is wrong", q, "firewall reload", r"firewall\.cfg is wrong in line 1: nothing comes in")
        good("lets nothing in", shut(one))
        check("and is not written over", q, "firewall add allow in", r"put it right first")
        check("the shell answers", q, "echo still-here", r"^still-here")
    finally: q.close()

def config():
    web = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Page)
    threading.Thread(target=web.serve_forever, daemon=True).start()
    page = "wget http://10.0.2.2:%d/" % web.server_port
    fixed = r"ip: +10\.0\.2\.50 +\(fixed\)\s+netmask: 255\.255\.255\.0\s+gateway: 10\.0\.2\.2\s+dns: +"
    q = start("config", PORT + 8, ["-netdev", "user,id=n", "-device", "virtio-net-pci,netdev=n"])
    try:
        q.wait_boot(); q.type("cd /\n"); time.sleep(1)
        check("by itself at first", q, "netconf", r"ip: +10\.0\.2\.15 +\(DHCP\)")
        check("a gateway elsewhere", q, "netconf ip 10.0.2.50/24 10.0.3.2", r"^netconf: the gateway must be")
        check("an address by hand", q, "netconf ip 10.0.2.50/24 10.0.2.2", fixed + "none")
        check("a page", q, page, r"it came over the network\s+HTTP 200")
        check("dhcp does not take it away", q, "dhcp", r"^The address is fixed")
        check("a DNS server", q, "netconf dns 10.0.2.3", fixed + r"10\.0\.2\.3 +\(fixed\)")
        check("no IPv6", q, "netconf ip6 off", r"ipv6: +off")
        check("none at all", q, "ping fec0::2", r"(request timed out.*\s+){4}")
        q.type("reboot\n"); time.sleep(4); q.wait_boot(); q.type("cd /\n"); time.sleep(1)
        check("the same after a restart", q, "netconf", fixed + r"10\.0\.2\.3 +\(fixed\)\s+ipv6: +off")
        check("a page again", q, page, r"it came over the network\s+HTTP 200")
        check("IPv6 again", q, "netconf ip6 auto", r"ipv6: +fe80::")
        check("with a router", q, "netconf", r"ipv6: +fec0::\S+ +\(\d+ s left\)\s+router: +fe80::2", every=3)
        check("DHCP again", q, "netconf ip dhcp", r"ip: +10\.0\.2\.15 +\(DHCP\)")
        q.type("write /etc/network.cfg ip dhpc\n"); time.sleep(1)
        check("a file that is wrong", q, "netconf reload", r"network\.cfg is wrong in line 1, and not used\s+eth0")
        check("is not written over", q, "netconf ip6 off", r"put it right first")
        q.type("reboot\n"); time.sleep(4); q.wait_boot()
        good("it is said at the start too", "network.cfg is wrong in line 1" in q.screen())
        check("and DHCP is used", q, "netconf", r"ip: +10\.0\.2\.15 +\(DHCP\)")
    finally: q.close()

def authority():
    """A certificate for 10.0.2.2 from an authority of our own, and what makes it the first root in the kernel."""
    at = lambda name: os.path.join(qemu_files.OUT, name)
    def openssl(*args): return subprocess.run(("openssl",) + args, check=True, capture_output=True, cwd=qemu_files.OUT).stdout
    open(at("tls.cnf"), "w").write("[req]\ndistinguished_name=dn\n[dn]\n[ca]\nbasicConstraints=critical,CA:TRUE\n[leaf]\nsubjectAltName=IP:10.0.2.2\n")
    name = "/C=AO/O=AO OS/CN=Throw-away test 1"               # as long as the one it replaces
    openssl("req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout", "ca.key", "-out", "ca.pem", "-days", "30", "-subj", name, "-config", "tls.cnf", "-extensions", "ca")
    openssl("req", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:prime256v1", "-nodes", "-keyout", "leaf.key", "-out", "leaf.csr", "-subj", "/CN=leaf", "-config", "tls.cnf")
    openssl("x509", "-req", "-in", "leaf.csr", "-CA", "ca.pem", "-CAkey", "ca.key", "-CAcreateserial", "-days", "10", "-extfile", "tls.cnf", "-extensions", "leaf", "-out", "leaf.pem")
    openssl("x509", "-in", "ca.pem", "-pubkey", "-noout", "-out", "ca.pub")
    cert, key = openssl("x509", "-in", "ca.pem", "-outform", "DER"), openssl("pkey", "-pubin", "-in", "ca.pub", "-outform", "DER")[4:]
    subject = cert[cert.index(bytes.fromhex("3039310b3009060355040613")):][:59]
    assert len(key) == 290 and subject.endswith(b"Throw-away test 1")
    return at("leaf.pem"), at("leaf.key"), [("subject0", subject), ("spki0", key)]

def tls():
    pem, key, root = authority()
    def serve(version, tickets):
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.load_cert_chain(pem, key)
        context.minimum_version = context.maximum_version = version
        if not tickets: context.options |= ssl.OP_NO_TICKET; context.num_tickets = 0
        s, seen = socket.create_server(("127.0.0.1", 0), backlog=64), []
        def one(raw):
            try:
                with context.wrap_socket(raw, server_side=True) as c:
                    seen.append(c.session_reused)
                    word = c.recv(1000)
                    how = b"R" if c.session_reused else b"N"
                    c.sendall(b"HTTP/1.0 200 OK\r\n\r\nsession " + how if word.startswith(b"GET") else how + word * 4000)
                    c.unwrap().close()
            except OSError as e: print("  server:", e, flush=True)
        def loop():
            while True: threading.Thread(target=one, args=(s.accept()[0],), daemon=True).start()
        threading.Thread(target=loop, daemon=True).start()
        return s.getsockname()[1], seen
    q = start("tls", PORT + 10, ["-netdev", "user,id=n", "-device", "virtio-net-pci,netdev=n"], root)
    try:
        q.wait_boot(); q.type("cd /\n"); time.sleep(1)
        for name, version in (("1.3", ssl.TLSVersion.TLSv1_3), ("1.2", ssl.TLSVersion.TLSv1_2)):
            (often, seen), (never, fresh) = serve(version, True), serve(version, False)
            check("TLS %s, one after another and at once" % name, q, "tls.aob 10.0.2.2 %d %d" % (often, never), r"^failures: 0 of tls", 180)
            print("\n".join("     " + l for l in q.screen().splitlines() if " ok" in l or "ms" in l))
            good("the server resumed %d of %d" % (sum(seen), len(seen)), sum(seen) >= 6 and not seen[0] and not any(fresh))
            check("wget has none of the program's sessions", q, "wget https://10.0.2.2:%d/" % often, r"session N\s+HTTP 200", 40)
            check("but its own", q, "wget https://10.0.2.2:%d/" % often, r"session R\s+HTTP 200", 40)
        # Not with the NE2000: what forty send at once is more than its memory holds
        kept = []
        with socket.socket() as s: s.bind(("127.0.0.1", 0)); closed = s.getsockname()[1]
        check("forty sockets", q, "sockets.aob 10.0.2.2 %d %d %d 40" % (listen(echo), listen(kept.append), closed), r"^failures: 0 of sockets", 90)
        check("the shell answers", q, "echo still-here", r"^still-here")
    finally: q.close()

PARTS = [router, two, sockets, tls, firewall, config]

def run(part):
    SYMS.update(qemu_files.kernel_symbols())
    qemu_files.OUT = os.path.join(ROOT, "build", "qemu-net-" + part.__name__)
    files = {"UDPPING AOB": program("udpping"), "SOCKETS AOB": program("sockets"), "TLS     AOB": program("tls"), "LONG    TXT": LONG}
    files.update({n.upper().ljust(8) + "AOB": program("../../../examples/" + n, called=n) for n in ("fetch", "httpd", "udpecho")})
    qemu_files.make_disk(os.path.join(qemu_files.OUT, "user.img"), files)
    part()
    return 1 if failed else 0

if __name__ == "__main__":
    sys.exit(qemu_aode.main(PARTS, run, __file__))
