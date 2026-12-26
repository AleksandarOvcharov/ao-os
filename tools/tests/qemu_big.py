#!/usr/bin/env python3
"""Computers with 1 to 8 GB under QEMU, started by a BIOS and by UEFI: all of the memory is used, and a stick, the
network and the disk work in them as well.

Needs what qemu_uefi.py needs, and 6 GB of free memory: one part at a time.
Usage: python tools/tests/qemu_big.py [bios_1g|bios_3g|bios_6g|sata_6g|uefi_3g|uefi_8g]
"""
import os, re, shutil, sys, time
import qemu_files, qemu_usb
from aode.screen import Desktop
from qemu_files import ROOT, SYMS
from qemu_uefi import Laptop, usb_stick

OUT = os.path.join(ROOT, "build", "qemu-big")
PORT = 5891                                    # and the next ones, one for each part

def network(card): return ["-netdev", "user,id=n", "-device", card + ",netdev=n"]

def programs(here):
    """A second stick, with the program that fills the memory."""
    path = os.path.join(here, "big.img")
    qemu_usb.make_stick(path, {"BIG     AOB": qemu_files.program("big")})
    return ["-drive", "if=none,id=b,format=raw,file=" + path, "-device", "usb-storage,drive=b"]

def use(q, megabytes, fill):
    def free_pages(): return int(re.search(r":\s+(\d+)", q.cmd("xp /1dg 0x%x" % SYMS["free_pages"])).group(1))
    total = int(re.search(r":\s+(\d+)", q.cmd("xp /1dg 0x%x" % SYMS["total_pages"])).group(1)) >> 8
    q.check("all memory is there (%d of %d MB)" % (total, megabytes), megabytes - 40 < total <= megabytes)
    q.type("cd /usb\n"); time.sleep(1)
    q.say("ls", "BIG.AOB")
    before = free_pages()
    q.say("big.aob %d" % fill, "%d MB: big done, failures: 0" % fill, 240)
    time.sleep(1)
    q.check("all of it came back (%d pages free, %d before)" % (free_pages(), before), free_pages() == before)
    q.type("cd /\n"); time.sleep(0.5)
    q.type("cp /usb/big.aob /copy.aob\n"); time.sleep(2); q.type("cp /copy.aob /usb/again.aob\n"); time.sleep(2)
    q.say("ls /usb", "again.aob"); q.say("copy.aob 10", "10 MB: big done, failures: 0")
    q.say("ping 10.0.2.2", "reply from 10.0.2.2", 20)

def bios(here, megabytes, fill, card, image="ao-os.iso", more=[]):
    disk = shutil.copy(os.path.join(ROOT, image), here)
    q = Desktop(["-drive", "file=%s,format=raw,index=0,media=disk" % disk, "-m", str(megabytes), "-device", "qemu-xhci"] + programs(here) + network(card) + more)
    q.dir = here
    try:
        q.wait_boot()
        if more: q.say("mounts", "/ FAT16"); q.say("lspci", "ahci")
        use(q, megabytes, fill)
        if megabytes == 3400:                   # the last of it shares a gigabyte with the screen, which is not cached
            page = re.search(r"^0*c0000000: 0*c0000000 (\S+)", q.cmd("info tlb"), re.M)
            q.check("memory beside the screen is cached", page and "C" not in page.group(1) and "T" not in page.group(1))
        q.type("aode\n"); time.sleep(4); q.shot("desktop")
        q.check("the desktop is drawn", q.wall(900, 500))
    finally: q.close()
    return q.failed

def bios_1g(here): return bios(here, 1024, 900, "ne2k_pci")
def bios_3g(here): return bios(here, 3400, 3200, "virtio-net-pci")
def bios_6g(here): return bios(here, 6144, 5500, "virtio-net-pci")

def sata_6g(here):
    """The newer chipset has its first disk behind AHCI, and here a volume is on it."""
    return bios(here, 6144, 5500, "virtio-net-pci", "ao-os-usb.img", ["-machine", "q35"])

def uefi(here, megabytes, fill, start):
    q = Laptop(here, start + programs(here) + network("virtio-net-pci"), memory=megabytes)
    try:
        q.check("UEFI starts AO OS", q.wait_shell())
        use(q, megabytes, fill)
        if "intel-iommu" in str(start): q.say("sysinfo", "IOMMU:  on, 0 stopped")
    finally: q.close()
    return q.failed

def uefi_3g(here): return uefi(here, 3072, 2800, usb_stick(here))

def uefi_8g(here):
    """From an NVMe drive, behind an IOMMU."""
    disk = shutil.copy(os.path.join(ROOT, "ao-os-usb.img"), os.path.join(here, "disk.img"))
    return uefi(here, 8192, 3000, ["-device", "intel-iommu,aw-bits=48", "-device", "qemu-xhci", "-drive", "if=none,id=m,format=raw,file=" + disk,
                                   "-device", "nvme,serial=1,drive=m,bootindex=0"])

PARTS = [bios_1g, bios_3g, bios_6g, sata_6g, uefi_3g, uefi_8g]

def main():
    SYMS.update(qemu_files.kernel_symbols())
    bad = 0
    for part in PARTS:
        if len(sys.argv) > 1 and part.__name__ != sys.argv[1]: continue
        here = os.path.join(OUT, part.__name__)
        os.makedirs(here, exist_ok=True)
        qemu_files.PORT = PORT + PARTS.index(part)
        print("== " + part.__name__, flush=True)
        bad += part(here)
    return 1 if bad else 0

if __name__ == "__main__":
    sys.exit(main())
