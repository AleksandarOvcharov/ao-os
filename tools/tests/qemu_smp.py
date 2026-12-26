#!/usr/bin/env python3
"""Several processors under QEMU: all of them start, programs run on them at the same time, and nothing breaks.

Needs what qemu_files.py needs. Usage: python tools/tests/qemu_smp.py [1|2|4|8]
"""
import os, re, shutil, subprocess, sys, time
import qemu_files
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

def main():
    if len(sys.argv) > 1: return run(int(sys.argv[1]))
    # One after the other: they measure, so they must not take each other's processors
    return 1 if sum(subprocess.call([sys.executable, os.path.abspath(__file__), str(n)]) != 0 for n in PARTS) else 0

if __name__ == "__main__":
    sys.exit(main())
