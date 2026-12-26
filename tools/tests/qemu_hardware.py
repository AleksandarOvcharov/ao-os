#!/usr/bin/env python3
"""What belongs to the computer itself, under QEMU: switching off and restarting.

Needs what qemu_files.py needs.
Usage: python tools/tests/qemu_hardware.py [part]        all parts at once without one
"""
import os, shutil, subprocess, sys, time

import qemu_aode, qemu_files
from aode.screen import Desktop

ROOT = qemu_files.ROOT
OUT = os.path.join(ROOT, "build", "qemu-hardware")
PORT = 5861                                    # and the next ones, one for each part

def start(here, args):
    q = Desktop(["-drive", "file=%s,format=raw,index=0,media=disk" % os.path.join(here, "ao-os.iso")] + args)
    q.dir = here
    return q

def off(q, seconds=15):
    try: return q.p.wait(seconds) == 0
    except subprocess.TimeoutExpired: return False

def power(here):
    """Two chipsets, whose registers for it are at different places."""
    failed = 0
    for machine in ("pc", "q35"):
        q = start(here, ["-machine", machine])
        try:
            q.wait_boot()
            q.type("reboot\n"); time.sleep(4); q.wait_boot()
            q.say("echo back", "\nback")
            q.type("shutdown\n")
            q.check("%s: it switches off" % machine, off(q))
            failed += q.failed
        finally: q.close()
    return failed

PARTS = [power]

def run(part):
    here = os.path.join(OUT, part.__name__)
    os.makedirs(here, exist_ok=True)
    qemu_files.SYMS.update(qemu_files.kernel_symbols())
    shutil.copy(os.path.join(ROOT, "ao-os.iso"), here)
    qemu_files.PORT = PORT + PARTS.index(part)
    return 1 if part(here) else 0

if __name__ == "__main__":
    sys.exit(qemu_aode.main(PARTS, run, __file__))
