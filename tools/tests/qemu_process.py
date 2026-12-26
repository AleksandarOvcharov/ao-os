#!/usr/bin/env python3
"""Threads, pipes, handles of children and the C library under QEMU, with one processor and with four at the same time.

Needs what qemu_files.py needs. Usage: python tools/tests/qemu_process.py [processors]
"""
import os, re, shutil, subprocess, sys, time
import qemu_files
from qemu_files import ROOT, SYMS, Qemu

SERVICES = b"# a comment\r\ngood /process.aob serve\r\nbad /process.aob closed\nonce /process.aob say\nnone /nothing.aob\nbroken\n"

def run(n):
    SYMS.update(qemu_files.kernel_symbols())
    qemu_files.PORT = 5820 + n
    qemu_files.OUT = os.path.join(ROOT, "build", "qemu-process", str(n))
    img = os.path.join(qemu_files.OUT, "user.img")
    qemu_files.make_disk(img, {"PROCESS AOB": qemu_files.program("process"), "FAMILY  AOB": qemu_files.program("family"), "MANY    AOB": qemu_files.program("many"), "SERVICE CFG": SERVICES})
    start = shutil.copy(os.path.join(ROOT, "ao-os.iso"), qemu_files.OUT)       # QEMU lets nobody else open it
    q = Qemu(["-drive", "file=%s,format=raw,index=0,media=disk" % start, "-drive", "file=%s,format=raw,if=ide,index=1" % img, "-smp", str(n), "-m", "64",
              "-cpu", "qemu64" if n == 1 else qemu_files.SMAP])        # and once on a processor without SMAP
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
        text = command("many.aob", "many done")
        check("many.aob: 250 programs at the same time", "failures: 0" in text and "FAIL" not in text)
        check("all of them are gone, and their memory is back (%d pages free, %d before)" % (free_pages(), before), free_pages() == before)
        text = command("family.aob", "family done")      # last: it leaves an orphan asleep
        check("family.aob", "family done" in text and "FAIL" not in text)
        text = command("service", "does not run", 10)
        check("service without its manager", "does not run" in text)
        q.type("cp service.cfg /etc/services.cfg\n"); time.sleep(1); q.type("reboot\n"); time.sleep(4); q.wait_boot()
        q.type("cd /\n"); time.sleep(1)
        def states(): return {l.split()[0]: l.split()[1:4] for l in command("service", "none ", 10).split("\n") if len(l.split()) > 4}
        now, end = states(), time.time() + 20
        while now["bad"][0] != "failed" and time.time() < end: time.sleep(0.5); now = states()
        check("services start with the system", now["good"][0] == "running" and now["good"][2] == "0")
        check("one that fails is tried again, and then no more", now["bad"][0] == "failed" and now["bad"][2] == "4")
        check("one that is done stays so, and one is not there", now["once"][0] == "done" and now["none"][0] == "failed" and "broken" not in now)
        check("what it prints is kept", "serving" in command("cat /tmp/good.log", "serving", 5))
        command("kill " + now["good"][1], "killed", 5); time.sleep(2)
        check("one that was killed comes back", states()["good"] != now["good"] and states()["good"][::2] == ["running", "1"])
        check("it can be stopped", "stopping" in command("service stop good", "good:", 10))
        time.sleep(1); check("and stays off", states()["good"][0] == "off")
        check("and be started", "running" in command("service start good", "good:", 10))
        pid = states()["good"][1]
        command("service restart good", "good:", 10); time.sleep(1); check("and again", states()["good"][0] == "running" and states()["good"][1] != pid)
        check("a wrong name is refused", "no service x" in command("service stop x", "service x", 10))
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
