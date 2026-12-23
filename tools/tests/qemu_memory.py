#!/usr/bin/env python3
"""The memory of programs and of the kernel under QEMU: given at the first touch, taken back, and closed to everyone else.

Needs what qemu_files.py needs. Usage: python tools/tests/qemu_memory.py
"""
import os, re, shutil, sys, time
import qemu_files
from qemu_files import ROOT, SYMS, Qemu

def main():
    SYMS.update(qemu_files.kernel_symbols())
    qemu_files.PORT = 5801
    qemu_files.OUT = os.path.join(ROOT, "build", "qemu-memory")
    img = os.path.join(qemu_files.OUT, "user.img")
    names = ("memory", "crash", "badptr")
    qemu_files.make_disk(img, {n.upper().ljust(8) + "AOB": qemu_files.program(n) for n in names})
    start = shutil.copy(os.path.join(ROOT, "ao-os.iso"), qemu_files.OUT)       # QEMU lets nobody else open it
    q = Qemu(["-drive", "file=%s,format=raw,index=0,media=disk" % start, "-drive", "file=%s,format=raw,if=ide,index=1" % img,
              "-m", "96", "-cpu", "max", "-netdev", "user,id=n0", "-device", "ne2k_pci,netdev=n0"])
    failed = 0
    def check(what, ok):
        nonlocal failed
        failed += not ok
        print(("ok   " if ok else "FAIL ") + what, flush=True)
    def free_pages(): return int(re.search(r":\s+(\d+)", q.cmd("xp /1dg 0x%x" % SYMS["free_pages"])).group(1))
    try:
        q.wait_boot()
        q.type("cd /\n"); time.sleep(1)
        before = free_pages()
        for command, done in (("memory.aob 40", "memory done"), ("badptr.aob", "badptr done")):
            q.type("clear\n"); q.type(command + "\n")
            for _ in range(60):                    # the system may stop before the end
                if q.wait_for(done, 1) or "EXCEPTION" in q.screen(): break
            text = q.screen()
            check(command, done in text and "FAIL" not in text and ("failures: 0" in text or command == "badptr.aob"))
            if failed: print(text)
        time.sleep(1)
        after = free_pages()
        check("all memory came back (%d pages free, %d before)" % (after, before), after == before)

        # What the processor sees, from the page tables: address, X = does not run, W = can be written
        pages = [(int(a, 16), "X" in f, "W" in f) for a, f in re.findall(r"^([0-9a-f]{16}): [0-9a-f]{16} (\S{9})", q.cmd("info tlb"), re.M)]
        check("nothing can be both written and run (%d pages)" % len(pages), len(pages) > 1000 and all(nx or not w for _, nx, w in pages))
        runs = [a for a, nx, _ in pages if not nx]
        check("only the kernel's code runs", all(SYMS["_kernel_start"] <= a < SYMS["_text_end"] or a == 0x8000 for a in runs))
        there = {a for a, _, _ in pages}
        below = [SYMS["stack_bottom"] - 4096] + [SYMS["kernel_stacks"] + i * 20480 for i in range(16)]
        check("a page is missing below each kernel stack", not there & set(below) and {a + 4096 for a in below} <= there)
        registers = q.cmd("info registers")
        cr0, cr4 = (int(re.search(r + r"=([0-9a-f]+)", registers).group(1), 16) for r in ("CR0", "CR4"))
        check("read-only holds for the kernel, and it cannot run a program's pages", cr0 >> 16 & 1 and cr4 >> 20 & 1)
        q.type("clear\n"); q.type("echo still-here\n")
        check("the shell answers", q.wait_for("\nstill-here", 5))
    finally: q.close()
    return 1 if failed else 0

if __name__ == "__main__":
    sys.exit(main())
