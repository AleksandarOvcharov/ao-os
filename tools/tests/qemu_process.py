#!/usr/bin/env python3
"""Threads, pipes, handles of children and the C library under QEMU, with one processor and with four at the same time.

Needs what qemu_files.py needs. Usage: python tools/tests/qemu_process.py [processors]
"""
import os, re, shutil, subprocess, sys, time
import qemu_files
from qemu_files import ROOT, SYMS, Qemu

def run(n):
    SYMS.update(qemu_files.kernel_symbols())
    qemu_files.PORT = 5820 + n
    qemu_files.OUT = os.path.join(ROOT, "build", "qemu-process", str(n))
    img = os.path.join(qemu_files.OUT, "user.img")
    qemu_files.make_disk(img, {"PROCESS AOB": qemu_files.program("process"), "FAMILY  AOB": qemu_files.program("family")})
    start = shutil.copy(os.path.join(ROOT, "ao-os.iso"), qemu_files.OUT)       # QEMU lets nobody else open it
    q = Qemu(["-drive", "file=%s,format=raw,index=0,media=disk" % start, "-drive", "file=%s,format=raw,if=ide,index=1" % img, "-smp", str(n), "-m", "64"])
    failed = 0
    def check(what, ok):
        nonlocal failed
        failed += not ok
        print(("ok   " if ok else "FAIL ") + "%d processors: %s" % (n, what), flush=True)
        if not ok: print(q.screen(), flush=True)
    def free_pages(): return int(re.search(r":\s+(\d+)", q.cmd("xp /1dg 0x%x" % SYMS["free_pages"])).group(1))
    def command(text, done, seconds=120):
        q.type("clear\n"); q.type(text + "\n")
        for _ in range(seconds):
            if q.wait_for(done, 1) or "EXCEPTION" in q.screen() or "PANIC" in q.screen(): break
        time.sleep(1)
        return q.screen()
    try:
        q.wait_boot()
        q.type("cd /\n"); time.sleep(1)
        before = free_pages()
        text = command("process.aob", "process done")
        check("process.aob", "failures: 0" in text and "FAIL" not in text)
        q.type("clear\n"); q.type("ps\n"); time.sleep(1)
        check("no thread is left", "thread" not in q.screen())
        check("all memory came back (%d pages free, %d before)" % (free_pages(), before), free_pages() == before)
        text = command("family.aob", "family done")      # last: it leaves an orphan asleep
        check("family.aob", "family done" in text and "FAIL" not in text)
        q.type("clear\n"); q.type("echo still-here\n")
        check("the shell answers", q.wait_for("\nstill-here", 5))
    finally: q.close()
    return 1 if failed else 0

def main():
    if len(sys.argv) > 1: return run(int(sys.argv[1]))
    parts = [subprocess.Popen([sys.executable, os.path.abspath(__file__), str(n)]) for n in (1, 4)]
    return 1 if sum(p.wait() != 0 for p in parts) else 0

if __name__ == "__main__":
    sys.exit(main())
