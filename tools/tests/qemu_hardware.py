#!/usr/bin/env python3
"""What belongs to the computer itself, under QEMU: switching off and restarting, and what lspci says.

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

def devices(here):
    """Each driver gets its device; one that is broken goes to nobody."""
    q = start(here, ["-machine", "q35", "-nic", "none", "-device", "qemu-xhci", "-device", "sdhci-pci", "-device", "virtio-net-pci,addr=9", "-device", "ne2k_pci,addr=a", "-device", "virtio-rng-pci",
                     "-drive", "if=none,id=n,format=raw,file=" + os.path.join(here, "nvme.img"), "-device", "nvme,serial=1,drive=n"])
    try:
        q.wait_boot(); q.type("clear\n"); q.type("lspci\n")
        q.check("lspci", q.wait_for("USB", 5)); time.sleep(0.5)
        have = {l[18:38].strip(): l[38:] for l in q.screen().splitlines() if l[2:3] == ":"}
        nets = sorted(l[38:] for l in q.screen().splitlines() if l[18:26] == "Ethernet")
        for kind, driver in (("USB", "xhci"), ("NVMe drive", "nvme"), ("SD or eMMC", "-"), ("Graphics", "-"), ("SATA disks", "-")): q.check("%s: %s" % (kind, driver), have.get(kind) == driver)
        q.check("one of two network cards is used", nets == ["-", "virtio-net"])
    finally: q.close()
    return q.failed

PARTS = [power, devices]

def run(part):
    here = os.path.join(OUT, part.__name__)
    os.makedirs(here, exist_ok=True)
    open(os.path.join(here, "nvme.img"), "wb").write(bytes(4 << 20))
    qemu_files.SYMS.update(qemu_files.kernel_symbols())
    shutil.copy(os.path.join(ROOT, "ao-os.iso"), here)
    qemu_files.PORT = PORT + PARTS.index(part)
    return 1 if part(here) else 0

if __name__ == "__main__":
    sys.exit(qemu_aode.main(PARTS, run, __file__))
