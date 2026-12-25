#!/usr/bin/env python3
"""AO OS on ext4 on each kind of disk under QEMU: large files, how fast they are, and whether others can work while a slow disk does.

Needs what qemu_aode.py needs, and e2fsprogs. Usage: python tools/tests/qemu_disk.py [ata|nvme|emmc|usb]
"""
import os, re, shutil, sys, time
import qemu_aode, qemu_files, qemu_uefi
from aode.screen import Desktop
from qemu_files import ROOT, SYMS

OUT = os.path.join(ROOT, "build", "qemu-disk")
PORT = 5831                                    # and the next ones, one for each part
SIZE = 128 << 20
SLOW = 50                                      # commands a second: 20 ms for each, like a disk that turns
DEVICES = {"ata": ["-device", "ide-hd,drive=m,bus=ide.0,unit=0,bootindex=%d"], "nvme": ["-device", "nvme,serial=1,drive=m,bootindex=%d"],
           "emmc": ["-device", "sdhci-pci,id=h", "-device", "emmc,drive=m"], "usb": ["-device", "usb-storage,bus=x.0,drive=m,bootindex=%d"]}

def disk(here, kind):
    path, stick = os.path.join(here, "disk.img"), os.path.join(here, "stick.img")
    internal = kind in ("nvme", "emmc")        # it is installed there from another disk
    if internal: open(path, "wb").close()
    else: shutil.copy(os.path.join(ROOT, "ao-os.iso"), path)
    os.truncate(path, SIZE)
    qemu_files.make_disk(stick, {"DISK    AOB": qemu_files.program("disk")})
    args = ["-m", "256", "-smp", "1", "-net", "none", "-device", "qemu-xhci,id=x", "-drive", "if=none,id=m,format=raw,file=" + path] + [a.replace("%d", "1") for a in DEVICES[kind]]
    system = ["-device", "ide-hd,drive=o,bus=ide.0,unit=0,bootindex=0", "-drive", "if=none,id=o,format=raw,file=" + shutil.copy(os.path.join(ROOT, "ao-os.iso"), here)] if internal else []
    second = ["-drive", "if=none,id=s,format=raw,file=" + stick]              # with the program; plugged in later, or the BIOS would start from it
    q = Desktop(args + system); q.dir = here
    try:
        q.wait_boot(); q.type("install\n")
        for key in "2y4n" if internal else "y4n": time.sleep(1); q.type(key)
        q.check("it installs", q.wait_for("Installation complete", 100))
    finally: q.close()
    failed = q.failed
    q = Desktop(args + second); q.dir = here
    try:
        q.wait_boot()
        q.say("mounts", "/ ext4")
        q.cmd("device_add usb-storage,bus=x.0,drive=s"); time.sleep(4)
        for kb in (4096, 256) if kind != "emmc" else (4096,):         # QEMU itself stands still while its eMMC waits for the file
            if kb == 256: q.cmd("block_set_io_throttle m 0 0 0 %d 0 0" % SLOW)
            q.type("clear\n"); q.type("/usb/disk.aob %d\n" % kb)
            done = q.wait_for("disk done", 200); text = q.screen()
            print("\n".join("     " + l for l in text.splitlines() if "KB/s" in l), flush=True)
            q.check("what was written is read again", done and "failures: 0" in text)
            parts = [int(n) for n in re.findall(r"had (\d+)%", text)]
            if kb == 256: q.check("others work while a slow disk does", len(parts) == 2 and min(parts) >= 60)
        q.type("clear\n"); q.type("/usb/disk.aob 8192\n"); time.sleep(3); q.key("ctrl-c"); time.sleep(1)
        q.type("clear\n"); q.type("ps\n"); time.sleep(1)
        q.check("one that is stopped in the middle is gone", "PID" in q.screen() and "disk.aob" not in q.screen())
        q.say("write after.txt it-works", ""); q.say("cat after.txt", "it-works")
    finally: q.close()
    start = 2048 if internal else 0
    q.failed += failed
    q.check("both volumes are whole", qemu_uefi.whole(path, start) and qemu_uefi.ext4_sound(path, start, SIZE // 512 - 2 * start))
    return q.failed

def ata(here): return disk(here, "ata")
def nvme(here): return disk(here, "nvme")
def emmc(here): return disk(here, "emmc")
def usb(here): return disk(here, "usb")

PARTS = [ata, nvme, emmc, usb]

def run(part):
    SYMS.update(qemu_files.kernel_symbols())
    here = os.path.join(OUT, part.__name__)
    os.makedirs(here, exist_ok=True)
    qemu_files.OUT, qemu_files.PORT = here, PORT + PARTS.index(part)
    return 1 if part(here) else 0

if __name__ == "__main__": sys.exit(qemu_aode.main(PARTS, run, __file__))
