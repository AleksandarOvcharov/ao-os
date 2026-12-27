#!/usr/bin/env python3
"""Starts AO OS from ao-os-usb.img with UEFI firmware under QEMU, on computers like the laptops of 2016 and later.

Needs what qemu_aode.py needs, e2fsprogs, ao-os-usb.img (make usb), and edk2 for x86-64: it comes with QEMU, or as OVMF.
The eMMC, the NVMe drive and the SATA disk are files of 4 GB in build/qemu-uefi, which the next run uses again.
Usage: python tools/tests/qemu_uefi.py [stick|no_pit|emmc|nvme|sata|beside|bad_drives|ext4|ext4_disk|users]
"""
import os, shutil, subprocess, sys, time
import qemu_aode, qemu_files, qemu_usb
from aode.bootmenu import chosen
from aode.screen import Desktop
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
    def __init__(self, here, disks, machine="q35", memory=4096):
        code, variables = firmware()
        shutil.copy(variables, os.path.join(here, "vars.fd"))
        self.log = os.path.join(here, "serial.log")
        open(self.log, "w").close()
        super().__init__(["-machine", machine, "-m", str(memory), "-net", "none", "-drive", "if=pflash,format=raw,readonly=on,file=" + code,
                          "-drive", "if=pflash,format=raw,file=" + os.path.join(here, "vars.fd"), "-serial", "file:" + self.log] + disks)
        self.dir = here
    def said(self, text):
        return text in open(self.log, errors="ignore").read()
    def wait_shell(self, seconds=60):
        """The boot menu starts by itself, or with the Enter here."""
        end = time.time() + seconds
        while time.time() < end:
            time.sleep(1)
            if self.said("Scheduler started"):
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
        q.check("the boot menu opens", chosen(q, 0, 60, (1280, 800))); q.key("down"); q.key("down"); q.key("down")
        q.check("without the resolution, which is the firmware's", chosen(q, 2, 6, (1280, 800))); q.key("up"); q.key("up"); q.key("ret")
        use(q)
        q.type("aode\n"); time.sleep(3); q.shot("desktop")
        q.check("the desktop fills the firmware's screen", q.w == 1280 and q.wall(900, 500))
    finally: q.close()
    return q.failed

def no_pit(here):
    q = Laptop(here, usb_stick(here), "q35,pit=off,hpet=off")
    try:
        use(q)
        q.check("with the processor's own timer", q.said("own timer is the clock"))
        q.type("shutdown\n"); time.sleep(3); q.check("shutdown switches it off", q.p.poll() == 0)
    finally: q.close()
    return q.failed

def whole(disk, start):
    return subprocess.run([FSCK, "-n", "-o", str(start), disk], stdout=subprocess.DEVNULL).returncode == 0

def install(here, kind, found, device, uefi):
    """The disk holds somebody's data: it is left alone until the installer is told to use it."""
    chip, size, theirs = os.path.join(here, "disk.img"), 4 << 30, b"their data " * 6000
    with open(chip, "wb") as f:
        f.truncate(size); f.seek(0); f.write(theirs); f.seek(size - len(theirs)); f.write(theirs)
    q = Laptop(here, usb_stick(here) + device)
    try:
        q.check("UEFI starts AO OS", q.wait_shell())
        q.check("the %s is found" % kind, q.said(found))
        q.type("write a.txt x\n"); q.type("install text\n")
        q.check("the installer offers it", q.wait_for("internal storage (%s, 4096 MB)" % kind, 5))
        q.type("2"); q.check("and asks again", q.wait_for("Installing on: the internal " + kind, 5) and "Are you sure" in q.screen())
        q.type("n"); q.wait_for("cancelled", 5)
        with open(chip, "rb") as f:
            start = f.read(len(theirs)); f.seek(size - len(theirs))
            q.check("nothing was written to it so far", start == theirs and f.read() == theirs)
        q.type("clear\n"); q.type("install text\n"); time.sleep(1)
        for answer in "2y3n": q.type(answer); time.sleep(1)
        done = q.wait_for("Installation complete", 100)
        q.check("it installs", done)
        if not done: print(q.screen())
    finally: q.close()

    q2 = Desktop(["-m", "256", "-net", "none"] + device)
    q2.dir = here
    try:
        q2.wait_boot()
        q2.say("mounts", "/ FAT32"); q2.say("cat welcome.txt", "This folder is yours")
        q2.type("write kept.txt it-is-here\n"); time.sleep(1); q2.type("reboot\n"); time.sleep(2); q2.wait_boot()
        q2.say("cat kept.txt", "it-is-here")
    finally: q2.close()
    q3 = Laptop(here, uefi)
    try:
        q3.check("UEFI starts what was installed", q3.wait_shell())
        q3.say("cat kept.txt", "it-is-here")
        if "intel-iommu" in str(uefi): q3.type("write b.txt through\n"); q3.say("cat b.txt", "through"); q3.say("sysinfo", "IOMMU:  on, 0 stopped"); q3.check("the drive's interrupts come through", q3.word("device_interrupts") > 0)
    finally: q3.close()
    parts = qemu_usb.read_gpt(chip)
    q2.check("it is in a partition of the firmware's kind", parts == [(qemu_usb.EFI, 2048, size // 512 - 4096)])
    q2.check("its volume is whole", whole(chip, 2048))
    return q.failed + q2.failed + q3.failed

def emmc(here):
    """QEMU's firmware has no driver for the chip, so UEFI starts from the same volume on USB."""
    drive = ["-drive", "if=none,id=m,format=raw,file=" + os.path.join(here, "disk.img")]
    return install(here, "eMMC", "eMMC storage found", drive + ["-device", "sdhci-pci,id=h", "-device", "emmc,drive=m"],
                   drive + ["-device", "qemu-xhci", "-device", "usb-storage,drive=m,bootindex=0"])

def nvme(here):
    """The last time with an IOMMU before the drive."""
    drive = ["-drive", "if=none,id=m,format=raw,file=" + os.path.join(here, "disk.img"), "-device", "nvme,serial=1,drive=m"]
    return install(here, "NVMe", "NVMe drive found", drive, ["-device", "intel-iommu,aw-bits=48"] + drive)

def sata(here):
    """Behind a controller of its own, that a computer with and one without a newer chipset can have."""
    drive = ["-drive", "if=none,id=m,format=raw,file=" + os.path.join(here, "disk.img"), "-device", "ich9-ahci,id=a", "-device", "ide-hd,drive=m,bus=a.0"]
    return install(here, "SATA", "SATA disk found", drive, ["-device", "intel-iommu,aw-bits=48"] + drive)

def beside(here):
    """Into the free space between two partitions of somebody else, and then once more over itself."""
    disk, sectors, theirs = os.path.join(here, "disk.img"), 1 << 20, os.urandom(1 << 20)
    others = [(qemu_usb.DATA, 2048, 204800, theirs), (qemu_usb.DATA, 819200, 204800, theirs[::-1])]
    qemu_usb.write_gpt(disk, sectors, others)
    def untouched():
        with open(disk, "rb") as f:
            boot = f.read(512); f.seek(2048 * 512); a = f.read(204800 * 512); f.seek(819200 * 512); b = f.read(204800 * 512)
        return boot[:446] == bytes(446) and a == theirs.ljust(len(a), b"\0") and b == theirs[::-1].ljust(len(b), b"\0")
    drive = ["-drive", "if=none,id=m,format=raw,file=" + disk, "-device", "nvme,serial=1,drive=m"]
    failed = 0
    for again in (False, True):
        q = Laptop(here, drive if again else usb_stick(here) + drive)
        try:
            q.check("UEFI starts AO OS", q.wait_shell())
            if again: q.say("mounts", "/ FAT32"); q.type("write old.txt x\n")
            q.type("clear\n"); q.type("install text\n")
            if not again:
                q.check("the free space is offered", q.wait_for("3. Free space on this computer's internal storage (NVMe, 299 MB)", 5))
                q.type("3")
            q.check("it says what it will do", q.wait_for("erase all data of AO OS" if again else "changes the partition table", 5)); time.sleep(0.5)
            if not again:
                q.type("y"); time.sleep(1); q.type("2")
                q.check("too large for FAT16: refused with nothing written", q.wait_for("choose FAT32", 5) and qemu_usb.read_gpt(disk) == [p[:3] for p in others])
                q.type("clear\n"); q.type("install text\n"); time.sleep(1); q.type("3")
            for answer in "y3n": time.sleep(1); q.type(answer)
            done = q.wait_for("Installation complete", 60)
            q.check("it installs", done)
            if not done: print(q.screen()); return q.failed
        finally: q.close()
        q.check("the others are as they were", untouched())
        q.check("and the table has all three", sorted(qemu_usb.read_gpt(disk), key=lambda p: p[1]) == [others[0][:3], (qemu_usb.EFI, 206848, 612352), others[1][:3]])
        failed += q.failed
    q = Laptop(here, drive)
    try:
        q.check("UEFI starts what was installed", q.wait_shell())
        q.type("clear\n"); q.type("ls\n"); time.sleep(1); q.check("it is new", "welcome.txt" in q.screen() and "old.txt" not in q.screen())
        q.type("write kept.txt it-is-here\n"); time.sleep(1)
    finally: q.close()
    q.check("its volume is whole, and nobody else's was touched", whole(disk, 206848) and untouched())
    return failed + q.failed

def bad_drives(here):
    """One with sectors of 4096 bytes, and one that lets a write wait for a minute."""
    for name in ("large", "slow"):
        with open(os.path.join(here, name + ".img"), "wb") as f: f.truncate(64 << 20)
    drives = ["-drive", "if=none,id=a,format=raw,file=" + os.path.join(here, "large.img"), "-device", "nvme,serial=1,drive=a,logical_block_size=4096,physical_block_size=4096",
              "-drive", "if=none,id=b,format=raw,throttling.bps-write=10,file=" + os.path.join(here, "slow.img"), "-device", "nvme,serial=2,drive=b"]
    log = os.path.join(here, "serial.log")
    q = Desktop(["-machine", "q35", "-m", "256", "-net", "none", "-serial", "file:" + log] + usb_stick(here) + drives)
    q.dir = here
    said = lambda text: text in open(log, errors="ignore").read()
    try:
        q.wait_boot()
        q.check("a drive with other sectors is not used", said("no sectors of 512 bytes"))
        q.check("the next one is", said("NVMe drive found"))
        q.type("clear\n"); q.type("install text\n"); time.sleep(1)
        for answer in "2y3n": q.type(answer); time.sleep(1)
        end = time.time() + 40
        while time.time() < end and not said("disk preparation failed"): time.sleep(1)
        q.check("one that does not answer is switched off", said("does not answer and is switched off") and said("disk preparation failed"))
        q.type("clear\n"); q.say("cat welcome.txt", "This folder is yours")
        q.type("install text\n"); q.check("and is not offered again", q.wait_for("Are you sure", 5) and "NVMe" not in q.screen()); q.type("n")
    finally: q.close()
    return q.failed

def ext4_sound(disk, partition, sectors):
    """What is behind the 16 MB of the small FAT volume. None: nobody here can tell."""
    if not qemu_files.e2fsprogs(): return None
    volume = disk + ".ext4"
    with open(disk, "rb") as f, open(volume, "wb") as v:
        f.seek((partition + 32768) * 512)
        for _ in range((sectors - 32768) // 2048):
            data = f.read(1 << 20)
            if any(data): v.write(data)
            else: v.seek(1 << 20, 1)
        v.truncate((sectors - 32768) * 512)
    r = subprocess.run(["e2fsck", "-fn", volume], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if r.returncode: print(r.stdout.decode(errors="ignore"))
    return r.returncode == 0

def ext4(here):
    """AO OS on ext4 on an NVMe drive, started by a BIOS and by UEFI, with the power cut in the middle of writing."""
    disk, sectors = os.path.join(here, "disk.img"), 1 << 20
    with open(disk, "wb") as f: f.truncate(sectors * 512)
    drive = ["-drive", "if=none,id=m,format=raw,file=" + disk, "-device", "nvme,serial=1,drive=m"]
    failed = 0
    for again in (False, True):
        q = Laptop(here, drive if again else usb_stick(here) + drive)
        try:
            q.check("UEFI starts AO OS", q.wait_shell())
            if again: q.say("mounts", "/ ext4\n"); q.say("mounts", "/boot FAT16"); q.type("write old.txt x\n")
            q.type("clear\n"); q.type("install text\n")
            for answer in "y4n" if again else "2y4n": time.sleep(1); q.type(answer)
            done = q.wait_for("Installation complete", 100)
            q.check("it installs", done)
            if not done: print(q.screen()); return q.failed
        finally: q.close()
        q.check("both volumes are whole", whole(disk, 2048) and ext4_sound(disk, 2048, sectors - 4096))
        failed += q.failed
    program = open(os.path.join(ROOT, "build", "apps", "paint.aob"), "rb").read()
    for i in range(4):
        q = Desktop(["-m", "256", "-net", "none"] + drive)
        q.dir = here
        try:
            q.wait_boot()
            if i == 0: q.say("cat welcome.txt", "This folder is yours"); q.say("checkfs", "Persistent"); q.type("clear\n"); q.type("ls /\n"); time.sleep(1); q.check("it is new", "old.txt" not in q.screen() and "boot" in q.screen())
            else: q.say("cat kept%d.txt" % (i - 1), "it-is-here")
            q.type("write kept%d.txt it-is-here\n" % i); time.sleep(1.5)
            q.type("cp /bin/paint.aob copy%d.aob\n" % i); time.sleep(0.1 + 0.15 * i)
        finally: q.close()                      # it is killed
        failed += q.failed
    q = Laptop(here, drive)
    try:
        q.check("UEFI starts it after four power cuts", q.wait_shell())
        for i in range(4): q.say("cat kept%d.txt" % i, "it-is-here")
        q.type("rm copy0.aob\n"); time.sleep(1)
    finally: q.close()
    q.check("both volumes are still whole", whole(disk, 2048) and ext4_sound(disk, 2048, sectors - 4096))
    return failed + q.failed

def ext4_disk(here):
    """The same over the disk that AO OS started from, without a table."""
    disk = os.path.join(here, "ao-os.iso")
    shutil.copy(os.path.join(ROOT, "ao-os.iso"), disk)
    q = Desktop(["-drive", "file=%s,format=raw,index=0,media=disk" % disk])
    q.dir = here
    try:
        q.wait_boot()
        q.type("install text\n")
        for answer in "y4n": time.sleep(1); q.type(answer)
        q.check("it installs", q.wait_for("Installation complete", 100))
        time.sleep(5); q.wait_boot()
        q.say("mounts", "/ ext4\n"); q.say("cat welcome.txt", "This folder is yours")
        q.type("write kept.txt it-is-here\n"); time.sleep(1); q.type("reboot\n"); time.sleep(2); q.wait_boot()
        q.say("cat /user/kept.txt", "it-is-here")
        q.type("clear\n"); q.type("install text\n")
        for answer in "y2n": time.sleep(1); q.type(answer)
        q.check("and FAT again over it", q.wait_for("Installation complete", 100))
        time.sleep(5); q.wait_boot()
        q.say("mounts", "/ FAT16")
    finally: q.close()
    return q.failed

def users(here):
    """Two users on ext4, and what each may do."""
    disk = os.path.join(here, "ao-os.iso")
    shutil.copy(os.path.join(ROOT, "ao-os.iso"), disk)
    q = Desktop(["-drive", "file=%s,format=raw,index=0,media=disk" % disk])
    q.dir = here
    def answer(question, text): q.check("it asks: " + question, q.wait_for(question, 20)); q.type(text + "\n"); time.sleep(0.3)
    def log_in(name, password): answer("Login:", name); answer("Password:", password)
    def add(name, first=False):
        q.type("clear\n"); q.type("user add %s\n" % name)
        for who in (["root"] if first else []) + [name]:
            answer("New password for %s:" % who, who + "-pass")
            q.check("and again", q.wait_for("Once more:", 5)); q.type(who + "-pass\n"); time.sleep(3)
        q.check("%s is added" % name, q.wait_for("User added: " + name, 20))
    try:
        q.wait_boot()
        q.say("user add ana", "Users need AO OS on ext4")
        q.type("install text\n")
        for key in "y4n": time.sleep(1); q.type(key)
        q.check("it installs", q.wait_for("Installation complete", 100))
        time.sleep(5); q.wait_boot()
        q.say("user", "No users"); q.type("write private.txt of-root\n"); time.sleep(0.5)
        add("ana", True); add("boris")
        q.say("stat /etc/users", "root 600 rw-------"); q.say("stat /home/ana", "ana 700 rwx------")
        if q.failed: return q.failed
        q.type("reboot\n"); time.sleep(3)
        end = time.time() + 90
        while time.time() < end and "Login:" not in q.screen(): q.key("ret"); time.sleep(1)
        log_in("ana", "wrong"); q.check("a wrong password is refused", q.wait_for("Wrong name or password", 20))
        q.check("and not shown", "wrong" not in q.screen())
        log_in("ana", "ana-pass"); time.sleep(2)
        q.say("whoami", "ana"); q.say("pwd", "/home/ana")
        q.type("write note.txt of-ana\n"); time.sleep(0.5); q.say("stat note.txt", "ana 644")
        for command in ("cat /etc/users", "cat /user/private.txt", "head /etc/users", "more /etc/users"): q.type("clear\n"); q.type(command + "\n"); time.sleep(1.5); q.check(command + ": no", "root:" not in q.screen() and "of-root" not in q.screen()); q.key("esc"); q.type("\n")
        q.say("write /etc/aode.cfg x", "Could not write"); q.say("write /boot/x.txt x", "belongs to the system"); q.say("rm /etc/services.cfg", "rror")
        q.say("install", "Only root"); q.say("mount ramfs /etc", "Only root"); q.say("user add eve", "Only root"); q.say("chown ana /etc/users", "Only root"); q.say("chmod 666 /etc/users", "Not yours")
        q.say("ls /bin", "wc.aob"); q.say("wc note.txt", "1")
        q.type("aode\n"); time.sleep(3); q.shot("desktop"); q.check("the desktop starts", q.wall(900, 300))
        q.type("todo\n"); time.sleep(2); q.type("milk\n"); time.sleep(1); q.key("alt-f4"); time.sleep(1)
        q.type("aode exit\n"); time.sleep(3)
        q.say("cat /home/ana/todo.txt", "milk")
        q.type("chmod 755 /home/ana\n"); time.sleep(0.5); q.type("write secret.txt only-mine\n"); time.sleep(0.5); q.say("chmod 600 secret.txt", "ana 600")
        q.type("passwd\n"); answer("Old password:", "ana-pass"); answer("New password for ana:", "new-pass"); answer("Once more:", "new-pass"); q.check("ana changes the password", q.wait_for("Password changed", 20))
        q.type("logout\n"); time.sleep(1); q.check("logout clears the screen", "changed" not in q.screen())
        log_in("boris", "boris-pass"); time.sleep(2)
        q.say("cat /home/ana/note.txt", "of-ana")
        q.type("clear\n"); q.type("cat /home/ana/secret.txt\n"); time.sleep(1); q.check("boris cannot read what ana closed", "only-mine" not in q.screen())
        q.say("rm /home/ana/note.txt", "rror"); q.say("cp /etc/version mine.txt", "->"); q.say("passwd ana", "Only root")
        q.type("logout\n"); time.sleep(1); log_in("ana", "ana-pass"); q.check("the old password is over", q.wait_for("Wrong name", 20))
        log_in("root", "root-pass"); time.sleep(2)
        q.say("cat /home/ana/secret.txt", "only-mine"); q.say("cat private.txt", "of-root"); q.say("cat /home/ana/note.txt", "of-ana")
        q.say("user del boris", "cannot log in"); q.type("logout\n"); time.sleep(1); log_in("boris", "boris-pass"); q.check("boris is out", q.wait_for("Wrong name", 20))
    finally: q.close()
    q.check("both volumes are whole", whole(disk, 0) and ext4_sound(disk, 0, os.path.getsize(disk) // 512))
    return q.failed

PARTS = [stick, no_pit, emmc, nvme, sata, beside, bad_drives, ext4, ext4_disk, users]

def run(part):
    here = os.path.join(OUT, part.__name__)
    os.makedirs(here, exist_ok=True)
    SYMS.update(qemu_files.kernel_symbols())
    qemu_files.PORT = PORT + PARTS.index(part)
    return 1 if part(here) else 0

if __name__ == "__main__":
    sys.exit(qemu_aode.main(PARTS, run, __file__))
