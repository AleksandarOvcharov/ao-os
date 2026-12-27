#!/usr/bin/env python3
"""AO OS on ext4 on each kind of disk under QEMU: large files, how fast they are, and whether others can work while a slow disk does.

Needs what qemu_aode.py needs, and e2fsprogs. Usage: python tools/tests/qemu_disk.py [ata|nvme|emmc|usb|sata|interrupts|asked|bad_sata]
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
           "emmc": ["-device", "sdhci-pci,id=h", "-device", "emmc,drive=m"], "usb": ["-device", "usb-storage,bus=x.0,drive=m,bootindex=%d"],
           "sata": ["-machine", "q35", "-device", "ide-hd,drive=m,bus=ide.0,bootindex=%d"]}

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
        q.wait_boot(); q.type("install text\n")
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
            done = q.wait_for("disk done", 200) and q.wait_for("failures: 0", 5); text = q.screen()        # the number comes a moment later
            print("\n".join("     " + l for l in text.splitlines() if "KB/s" in l), flush=True)
            q.check("what was written is read again", done)
            if not done: print(text)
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
def sata(here): return disk(here, "sata")

def busy(q):
    """Ticks of the clock that found a processor at work."""
    q.type("clear\n"); q.type("cat /proc/cpus\n"); time.sleep(1)
    return sum(int(m) for m in re.findall(r"^\d+ (\d+) \S+$", q.screen(), re.M))

def interrupts(here, kinds=("nvme", "sata"), more=[]):
    """A disk that needs 2 ms for each command: whoever waits for it sleeps, and goes on at once when it is ready."""
    failed = 0
    for kind in kinds:
        path, stick = os.path.join(here, kind + ".img"), os.path.join(here, "stick.img")
        shutil.copy(os.path.join(ROOT, "ao-os.iso"), path); os.truncate(path, SIZE)
        qemu_files.make_disk(stick, {"DISK    AOB": qemu_files.program("disk")})
        q = Desktop(["-m", "256", "-smp", "1", "-net", "none", "-device", "qemu-xhci,id=x", "-drive", "if=none,id=m,format=raw,file=" + path] + [a.replace("%d", "1") for a in DEVICES[kind]] + more +
                    ["-drive", "if=none,id=s,format=raw,file=" + stick]); q.dir = here
        try:
            q.wait_boot()
            q.type("install text\n")
            for key in "y4n": time.sleep(1); q.type(key)
            q.check("%s: it installs" % kind, q.wait_for("Installation complete", 100)); time.sleep(5); q.wait_boot()
            q.cmd("device_add usb-storage,bus=x.0,drive=s"); time.sleep(4)
            q.cmd("block_set_io_throttle m 0 0 0 500 0 0")
            before = q.word("device_interrupts")
            q.type("clear\n"); q.type("/usb/disk.aob 1024\n")
            done = q.wait_for("disk done", 200) and q.wait_for("failures: 0", 5); text = q.screen()        # the number comes a moment later
            print("\n".join("     " + l for l in text.splitlines() if "KB/s" in l), flush=True)
            q.check("%s: what was written is read again" % kind, done)
            if not done: print(text)
            came = q.word("device_interrupts") - before
            speed = re.search(r"read busy: (\d+) KB/s, others had (\d+)%", text)
            if "-apic" in str(more): q.check("%s: without interrupts" % kind, came == 0)
            else:
                q.check("%s: it interrupted (%d times)" % (kind, came), came > 100)
                q.check("%s: faster than a command in each tick, and others work" % kind, speed and int(speed.group(1)) > 9000 and int(speed.group(2)) > 30)     # GitHub's computers are at 50 to 63; a driver that does not sleep fails below
                q.cmd("block_set_io_throttle m 0 0 0 %d 0 0" % SLOW)
                worked, ticks = busy(q), q.word("system_ticks")
                q.type("clear\n"); q.type("cp /bin/browser.aob b.aob\n"); time.sleep(0.5); q.type("echo it-is-over\n")
                q.check("%s: it copies" % kind, q.wait_for("\nit-is-over", 100))
                part = 100 * (busy(q) - worked) // (q.word("system_ticks") - ticks)
                q.check("%s: the processor sleeps meanwhile (busy for %d%% of the time)" % (kind, part), part < 15)
        finally: q.close()
        failed += q.failed
    return failed

def asked(here):
    """A computer without an APIC, so without such interrupts."""
    return interrupts(here, more=["-cpu", "qemu64,-apic"])

def bad_sata(here):
    """One disk whose data cannot be read, one that stops answering, a CD drive, and behind them the one that AO OS is on."""
    log = os.path.join(here, "serial.log")
    system, other = shutil.copy(os.path.join(ROOT, "ao-os.iso"), here), os.path.join(here, "other.img")
    with open(other, "wb") as f: f.write(bytes(510) + b"\x55\xAA"); f.truncate(100 << 20)
    drives = ["driver=raw,file.driver=blkdebug,file.image.driver=file,file.image.filename=%s,file.inject-error.0.event=read_aio,file.inject-error.0.errno=5" % shutil.copy(other, os.path.join(here, "bad.img")).replace("\\", "/"),
              "format=raw,throttling.bps-read=1,file=" + other, "media=cdrom", "format=raw,file=" + system]
    args = ["-machine", "q35", "-m", "256", "-net", "none", "-serial", "file:" + log]
    for i, d in enumerate(drives): args += ["-drive", "if=none,id=d%d,%s" % (i, d), "-device", "%s,drive=d%d,bus=ide.%d%s" % ("ide-cd" if i == 2 else "ide-hd", i, i, ",bootindex=0" if i == 3 else "")]
    q = Desktop(args); q.dir = here
    said = lambda text: open(log, errors="ignore").read().count(text)
    starts = 0
    def started():
        """With half a minute for the one that is silent."""
        nonlocal starts
        starts += 1
        end = time.time() + 120
        while time.time() < end and said("Scheduler started") < starts: q.key("ret"); time.sleep(1)
        q.check("AO OS starts", said("Scheduler started") == starts); q.wait_boot()
    try:
        started()
        q.check("the CD drive is left alone", said("no disk is not used")); q.check("the silent one is switched off", said("does not answer and is switched off"))
        q.type("clear\n"); q.type("install text\n")
        q.check("only the one that answers is offered", q.wait_for("2. This computer's internal storage (SATA, 100 MB)", 5) and "3." not in q.screen())
        for key in "2y3n": q.type(key); time.sleep(1)
        q.check("and cannot be used", q.wait_for("ERROR", 30))
        q.type("clear\n"); q.type("install text\n")
        for key in "1y2n": time.sleep(1); q.type(key)
        q.check("the one AO OS is on can", q.wait_for("Installation complete", 100))
        q.cmd("block_set_io_throttle d1 0 0 0 0 0 0"); started()        # QEMU on Linux does not restart a computer while a disk is that slow
        q.type("write kept.txt it-is-here\n"); time.sleep(1); q.type("reboot\n"); started(); q.say("cat kept.txt", "it-is-here")
    finally: q.close()
    return q.failed

PARTS = [ata, nvme, emmc, usb, sata, interrupts, asked, bad_sata]

def run(part):
    SYMS.update(qemu_files.kernel_symbols())
    here = os.path.join(OUT, part.__name__)
    os.makedirs(here, exist_ok=True)
    qemu_files.OUT, qemu_files.PORT = here, PORT + PARTS.index(part)
    return 1 if part(here) else 0

if __name__ == "__main__": sys.exit(qemu_aode.main(PARTS, run, __file__))
