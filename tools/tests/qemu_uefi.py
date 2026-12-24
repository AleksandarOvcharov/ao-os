#!/usr/bin/env python3
"""Starts AO OS from ao-os-usb.img with UEFI firmware under QEMU, on computers like the laptops of 2016 and later.

Needs what qemu_aode.py needs, ao-os-usb.img (make usb), and edk2 for x86-64: it comes with QEMU, or as OVMF.
The eMMC of the last part is a file of 4 GB in build/qemu-uefi/emmc, which the next run uses again.
Usage: python tools/tests/qemu_uefi.py [stick|no_pit|emmc]
"""
import os, shutil, subprocess, sys, time
import qemu_aode, qemu_files
from aode.screen import Desktop, TEAL
from qemu_files import EXE, ROOT, SYMS

OUT = os.path.join(ROOT, "build", "qemu-uefi")
FSCK = os.path.join(ROOT, "build", "fsck-ao" + EXE)
PORT = 5771                                    # and the next ones, one for each part

def firmware():
    """The code, and the empty variables that go with it."""
    share = os.path.join(os.path.dirname(os.path.realpath(shutil.which("qemu-system-x86_64"))), "share")
    for code, variables in ((share + "/edk2-x86_64-code.fd", share + "/edk2-i386-vars.fd"),
                            ("/usr/share/OVMF/OVMF_CODE_4M.fd", "/usr/share/OVMF/OVMF_VARS_4M.fd"),
                            ("/usr/share/OVMF/OVMF_CODE.fd", "/usr/share/OVMF/OVMF_VARS.fd")):
        if os.path.exists(code) and os.path.exists(variables): return code, variables
    sys.exit("no UEFI firmware for QEMU found (Debian and Ubuntu: install ovmf)")

class Laptop(Desktop):
    def __init__(self, here, disks, machine="q35"):
        code, variables = firmware()
        shutil.copy(variables, os.path.join(here, "vars.fd"))
        self.log = os.path.join(here, "serial.log")
        open(self.log, "w").close()
        super().__init__(["-machine", machine, "-m", "4096", "-net", "none", "-drive", "if=pflash,format=raw,readonly=on,file=" + code,
                          "-drive", "if=pflash,format=raw,file=" + os.path.join(here, "vars.fd"), "-serial", "file:" + self.log] + disks)
        self.dir = here
    def said(self, text):
        return text in open(self.log, errors="ignore").read()
    def wait_shell(self, seconds=60):
        """There is no boot menu, so no key is pressed on the way."""
        end = time.time() + seconds
        while time.time() < end:
            time.sleep(1)
            if self.said("Process created"):
                time.sleep(1); self.type("echo warmup\n"); time.sleep(1)
                return True
        return False

def usb_stick(here):
    image = os.path.join(here, "stick.img")
    shutil.copy(os.path.join(ROOT, "ao-os-usb.img"), image)
    return ["-device", "qemu-xhci", "-drive", "if=none,id=s,format=raw,file=" + image, "-device", "usb-storage,drive=s,bootindex=0"]

def use(q):
    q.check("UEFI starts AO OS", q.wait_shell())
    q.say("ls /bin", "wc.aob"); q.say("cat welcome.txt", "This folder is yours"); q.say("mounts", "/ FAT16")
    n = os.environ.get("AO_SMP", "2")
    q.say("sysinfo", " x " + n if n != "1" else "Arch:")                  # the other processors have started
    t, n = time.time(), q.word("system_ticks"); time.sleep(5)
    rate = (q.word("system_ticks") - n) / (time.time() - t)
    q.check("the clock is right (%.1f ticks a second)" % rate, (60 if os.name == "nt" else 97) < rate < 103)     # Windows may wake QEMU only 64 times a second

def stick(here):
    q = Laptop(here, usb_stick(here))
    try:
        use(q)
        q.type("aode\n"); time.sleep(3); q.shot("desktop")
        q.check("the desktop fills the firmware's screen", q.w == 1280 and q.at(900, 500) == TEAL)
    finally: q.close()
    return q.failed

def no_pit(here):
    q = Laptop(here, usb_stick(here), "q35,pit=off,hpet=off")
    try:
        use(q)
        q.check("with the processor's own timer", q.said("own timer is the clock"))
    finally: q.close()
    return q.failed

def emmc(here):
    """The chip holds somebody's data: it is left alone until the installer is told to use it."""
    chip, size, theirs = os.path.join(here, "emmc.img"), 4 << 30, b"their data " * 6000
    with open(chip, "wb") as f:
        f.truncate(size); f.seek(0); f.write(theirs); f.seek(size - len(theirs)); f.write(theirs)
    device = ["-device", "sdhci-pci,id=h", "-drive", "if=none,id=m,format=raw,file=" + chip, "-device", "emmc,drive=m"]
    q = Laptop(here, usb_stick(here) + device)
    try:
        q.check("UEFI starts AO OS", q.wait_shell())
        q.check("the eMMC is found", q.said("eMMC storage found"))
        q.type("write a.txt x\n"); q.type("install\n")
        q.check("the installer offers it", q.wait_for("internal storage (eMMC, 4096 MB)", 5))
        q.type("2"); q.check("and asks again", q.wait_for("Installing on: the internal eMMC", 5) and "Are you sure" in q.screen())
        q.type("n"); q.wait_for("cancelled", 5)
        with open(chip, "rb") as f:
            start = f.read(len(theirs)); f.seek(size - len(theirs))
            q.check("nothing was written to it so far", start == theirs and f.read() == theirs)
        q.type("clear\n"); q.type("install\n"); time.sleep(1)
        for answer in "2y3n": q.type(answer); time.sleep(1)
        done = q.wait_for("Installation complete", 100)
        q.check("it installs", done)
        if not done: print(q.screen())
    finally: q.close()

    # QEMU's firmware has no driver for the chip. So: the BIOS starts from the chip, and UEFI from the same volume on USB.
    q2 = Desktop(["-m", "256", "-net", "none"] + device)
    q2.dir = here
    try:
        q2.wait_boot()
        q2.say("mounts", "/ FAT32"); q2.say("cat welcome.txt", "This folder is yours")
        q2.type("write kept.txt it-is-here\n"); time.sleep(1); q2.type("reboot\n"); time.sleep(2); q2.wait_boot()
        q2.say("cat kept.txt", "it-is-here")
    finally: q2.close()
    q3 = Laptop(here, ["-device", "qemu-xhci", "-drive", "if=none,id=m,format=raw,file=" + chip, "-device", "usb-storage,drive=m,bootindex=0"])
    try:
        q3.check("UEFI starts what was installed", q3.wait_shell())
        q3.say("cat kept.txt", "it-is-here")
    finally: q3.close()
    q2.check("its volume is whole", subprocess.run([FSCK, "-n", chip], stdout=subprocess.DEVNULL).returncode == 0)
    return q.failed + q2.failed + q3.failed

PARTS = [stick, no_pit, emmc]

def run(part):
    here = os.path.join(OUT, part.__name__)
    os.makedirs(here, exist_ok=True)
    SYMS.update(qemu_files.kernel_symbols())
    qemu_files.PORT = PORT + PARTS.index(part)
    return 1 if part(here) else 0

if __name__ == "__main__":
    sys.exit(qemu_aode.main(PARTS, run, __file__))
