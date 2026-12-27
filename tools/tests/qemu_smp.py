#!/usr/bin/env python3
"""Several processors under QEMU: all of them start, programs run on them at the same time, and nothing breaks.

Needs what qemu_files.py needs. Usage: python tools/tests/qemu_smp.py [1|2|4|8 | stress [processors [seconds]] | speed]
"""
import os, re, shutil, ssl, subprocess, sys, threading, time
import qemu_files, qemu_net
from qemu_files import ROOT, SYMS, Qemu

PORT = 5791                                    # and the next ones, one for each part
PARTS = [1, 2, 4, 8]

def run(n):
    SYMS.update(qemu_files.kernel_symbols())
    qemu_files.PORT = PORT + PARTS.index(n)
    qemu_files.OUT = os.path.join(ROOT, "build", "qemu-smp", str(n))
    img = os.path.join(qemu_files.OUT, "user.img")
    smp = qemu_files.program("smp")
    qemu_files.make_disk(img, {"SMP     AOB": smp})
    start = shutil.copy(os.path.join(ROOT, "ao-os.iso"), qemu_files.OUT)       # QEMU lets nobody else open it
    q = Qemu(["-drive", "file=%s,format=raw,index=0,media=disk" % start,
              "-drive", "file=%s,format=raw,if=ide,index=1" % img, "-smp", str(n), "-m", "64"])
    failed = 0
    def check(what, ok):
        nonlocal failed
        failed += not ok
        print(("ok   " if ok else "FAIL ") + "%d processors: %s" % (n, what), flush=True)
    try:
        q.wait_boot()
        q.type("cd /\n"); q.type("cat /proc/cpus\n"); time.sleep(1)
        check("all have started", len(re.findall(r"^\d+ \d+ \S+$", q.screen(), re.M)) == n)
        controls = [int(c, 16) for c in re.findall(r"CR4=([0-9a-f]+)", q.cmd("info registers -a"))]
        check("each keeps the kernel from a program's memory (SMEP, SMAP)", len(controls) == n and all(c >> 20 & 3 == 3 for c in controls))
        # As many as there are processors, or as this computer can really run at once
        children = min(n, max(2, (os.cpu_count() or 2) // 2), 4)
        q.type("clear\n"); q.type("smp.aob %d\n" % children)
        for _ in range(75):                    # a crash or an error ends it early
            done = q.wait_for("smp done", 2)
            if done or re.search("Error:|killed:|EXCEPTION|PANIC", q.screen()): break
        text = q.screen()
        for what in ("computing", "everything at once", "kill"): check(what, what + " ok" in text)
        m = re.search(r"1 child (\d+), all (\d+)", text)
        if m:
            one, all_ = int(m.group(1)), int(m.group(2))
            print("     %d at once: %.2f times as fast as one after the other, if this computer is not busy" % (children, one * children / all_))
        if n > 1: check("programs run at the same time", "same time ok" in text)
        if not (done and "failures: 0" in text): print(text)
        def ticks(): return int(re.search(r":\s+(\d+)", q.cmd("xp /1dw 0x%x" % SYMS["system_ticks"])).group(1))
        since, before = time.time(), ticks(); time.sleep(3)
        rate = (ticks() - before) / (time.time() - since)
        check("the clock is right afterwards (%.1f ticks a second)" % rate, (60 if os.name == "nt" else 97) < rate < 103)     # Windows may wake QEMU only 64 times a second
        q.type("clear\n"); q.type("echo still-here\n")
        check("the shell answers", q.wait_for("\nstill-here", 5))
    finally: q.close()
    return 1 if failed else 0

def echo(wrap=lambda c: c):
    """A server that sends back what it gets."""
    def one(c):
        try:
            c = wrap(c)
            while data := c.recv(65536): c.sendall(data)
            c.close()
        except OSError: pass                   # programs are killed in the middle of it
    return qemu_net.listen(one)

def stress(n, seconds):
    """Files, pipes, mapped memory, programs that end and are killed, signals, TCP and TLS: all at once, and every byte is looked at."""
    qemu_files.OUT = qemu_net.qemu_files.OUT = os.path.join(ROOT, "build", "qemu-smp", "stress%d" % n)
    SYMS.update(qemu_files.kernel_symbols())
    qemu_files.make_disk(os.path.join(qemu_files.OUT, "user.img"), {"STRESS  AOB": qemu_files.program("stress")})
    pem, key, root = qemu_net.authority()
    server = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); server.load_cert_chain(pem, key)
    q = qemu_net.start("stress", PORT + 10 + n, ["-netdev", "user,id=n", "-device", "virtio-net-pci,netdev=n", "-smp", str(n), "-m", "256"], root)
    failed = 0
    def check(what, ok):
        nonlocal failed
        failed += not ok
        print(("ok   " if ok else "FAIL ") + "%d processors, stress: %s" % (n, what), flush=True)
    def kept(name, places, pages):             # the kernel keeps the buffers of the most connections that were ever open at once
        table = q.cmd("xp /%dxg 0x%x" % (places, SYMS[name]))
        rows = re.findall(r"^[0-9a-f]+: (.*)", table, re.M)
        found = [int(x, 16) for row in rows for x in row.split()]
        assert len(found) == places, table
        return pages * sum(x != 0 for x in found)
    def free():
        pages = int(re.search(r":\s+(\d+)", q.cmd("xp /1dg 0x%x" % SYMS["free_pages"])).group(1))
        return pages + kept("tcp_buffers", 64, 4) + kept("tls_buffers", 16, 9)
    ports = (echo(), echo(lambda c: server.wrap_socket(c, server_side=True)))
    def go(how_long):
        q.type("clear\n"); q.type("stress.aob %d %d 10.0.2.2 %d %d\n" % ((how_long, 2 * n + 4) + ports))
        end = time.time() + how_long * 2 + 120
        while time.time() < end:
            m = re.search(r"stress done, turns: (\d+), failures: (\d+)", q.screen())
            if m or re.search("EXCEPTION|PANIC", q.screen()): return m
            time.sleep(1)
    try:
        q.wait_boot(); q.type("cd /\n"); time.sleep(1)
        go(10); time.sleep(5)                  # what is kept for the next time is there now: the heap's
        before = free()
        m = go(seconds)
        check("%d s, %s turns, nothing went wrong" % (seconds, m.group(1) if m else "?"), m and m.group(2) == "0")
        if not m or m.group(2) != "0": print(q.screen())
        time.sleep(5)
        after = free()
        check("all memory came back (%d pages free or in buffers, %d before)" % (after, before), before - after < 16)     # the heap may have grown
        q.type("clear\n"); q.type("echo still-here\n")
        check("the shell answers", q.wait_for("\nstill-here", 10))
    finally: q.close()
    return 1 if failed else 0

def speed():
    """What scale.aob gets done with as many programs as processors. No check: it depends on this computer."""
    qemu_files.OUT = os.path.join(ROOT, "build", "qemu-smp", "speed")
    SYMS.update(qemu_files.kernel_symbols())
    qemu_files.make_disk(os.path.join(qemu_files.OUT, "user.img"), {"SCALE   AOB": qemu_files.program("scale")})
    for n in PARTS:
        q = qemu_net.start("speed", PORT + 20 + n, ["-smp", str(n), "-m", "256"])
        try:
            q.wait_boot(); q.type("cd /\n"); time.sleep(1); q.type("clear\n"); q.type("scale.aob %d\n" % n)
            if not q.wait_for("scale done", 180): print(q.screen()); return 1
            print(n, "processors:", ", ".join("%s %s" % found for found in re.findall(r"^(\w+) (\d+)$", q.screen(), re.M)), flush=True)
        finally: q.close()
    return 0

def main():
    if sys.argv[1:] == ["speed"]: return speed()
    if sys.argv[1:2] == ["stress"]:
        seconds = int(sys.argv[3]) if len(sys.argv) > 3 else 20
        return max(stress(n, seconds) for n in ([int(sys.argv[2])] if len(sys.argv) > 2 else [2, 4, 8]))
    if len(sys.argv) > 1: return run(int(sys.argv[1]))
    # One after the other: they measure, so they must not take each other's processors
    return 1 if sum(subprocess.call([sys.executable, os.path.abspath(__file__), str(n)]) != 0 for n in PARTS + ["stress"]) else 0

if __name__ == "__main__":
    sys.exit(main())
