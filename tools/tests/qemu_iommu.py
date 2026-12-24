#!/usr/bin/env python3
"""The IOMMU under QEMU: USB works through it, and a device that reads memory it was not given gets nothing.

Needs what qemu_uefi.py needs. The device is a network card (RTL8139) that AO OS has no driver for: the test
itself tells it, through QEMU's monitor, to send a piece of the kernel, and looks at what went out.
Usage: python tools/tests/qemu_iommu.py [without|bios|uefi]
"""
import os, re, sys, time
import qemu_aode, qemu_files, qemu_usb
from aode.screen import Desktop
from qemu_files import ROOT, SYMS
from qemu_uefi import Laptop, usb_stick

OUT = os.path.join(ROOT, "build", "qemu-iommu")
PORT = 5781                                    # and the next ones, one for each part

def card(here):
    return ["-netdev", "user,id=n", "-device", "rtl8139,netdev=n,addr=0x9", "-object", "filter-dump,id=f,netdev=n,file=" + os.path.join(here, "sent.pcap")]

def steal(q):
    """Whether the card can send the first 256 bytes of the kernel."""
    def address(): return re.search(r"device\s+9, function 0:.*?BAR0: I/O (?:at 0x([0-9a-f]+)|\(not)", q.cmd("info pci"), re.S).group(1)
    q.cmd("o /w 0xcf8 0x80004804"); q.cmd("o /h 0xcfc 7")
    if not address(): q.cmd("o /w 0xcf8 0x80004810"); q.cmd("o /w 0xcfc 0xd000")      # newer UEFI firmware gives none to what it has no use for
    at = int(address(), 16)
    q.cmd("o /b 0x%x 4" % (at + 0x37)); q.cmd("o /w 0x%x 0x100000" % (at + 0x20)); q.cmd("o /w 0x%x 256" % (at + 0x10)); time.sleep(1)
    with open(os.path.join(ROOT, "ao-os.iso"), "rb") as f:
        f.seek(7 * 512); kernel = f.read(256)
    return kernel in open(os.path.join(q.dir, "sent.pcap"), "rb").read()

def bios_start(here, extra):
    q = Desktop(["-machine", "q35", "-m", "256"] + usb_stick(here) + extra + card(here))
    q.dir = here
    q.wait_boot()
    return q

def without(here):
    q = bios_start(here, [])
    try:
        q.say("sysinfo", "IOMMU:  no")
        q.check("without an IOMMU the card reads the kernel", steal(q))
    finally: q.close()
    return q.failed

def protected(q, here):
    stick = os.path.join(here, "a.img")
    qemu_usb.make_stick(stick, {"HELLO   TXT": b"hello from a stick\n"})
    q.say("sysinfo", "IOMMU:  on, 0 stopped")
    for _ in range(3):                                      # its memory is given and taken back
        q.cmd("drive_add 0 if=none,id=a,format=raw,file=" + stick.replace("\\", "/"))
        q.cmd("device_add usb-storage,id=da,drive=a"); time.sleep(3)
        q.say("cat /usb/hello.txt", "hello from a stick")
        q.cmd("device_del da"); time.sleep(2)
    q.type("write kept.txt it-is-here\n"); time.sleep(1)
    q.say("cat kept.txt", "it-is-here")
    q.say("sysinfo", "IOMMU:  on, 0 stopped")
    q.check("the card does not get the kernel", not steal(q))
    time.sleep(1); q.say("sysinfo", "the last: device 0:9.0")
    q.say("ls /bin", "wc.aob")

def bios(here):
    q = bios_start(here, ["-device", "intel-iommu,aw-bits=39"])
    try: protected(q, here)
    finally: q.close()
    return q.failed

def uefi(here):
    q = Laptop(here, ["-device", "intel-iommu,aw-bits=48"] + usb_stick(here) + card(here))
    try:
        q.check("UEFI starts AO OS", q.wait_shell())
        protected(q, here)
    finally: q.close()
    return q.failed

PARTS = [without, bios, uefi]

def run(part):
    here = os.path.join(OUT, part.__name__)
    os.makedirs(here, exist_ok=True)
    SYMS.update(qemu_files.kernel_symbols())
    qemu_files.PORT = PORT + PARTS.index(part)
    return 1 if part(here) else 0

if __name__ == "__main__":
    sys.exit(qemu_aode.main(PARTS, run, __file__))
