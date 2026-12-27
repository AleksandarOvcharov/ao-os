#!/usr/bin/env python3
"""USB under QEMU: keyboard and mouse, sticks that come and go, hubs, and AO OS started from a stick.

Needs what qemu_files.py needs, without the cross compiler, and e2fsprogs.
Usage: python tools/tests/qemu_usb.py [part]        all parts at once without one
"""
import os, shutil, struct, subprocess, sys, time, uuid, zlib

import qemu_aode, qemu_files
from aode.screen import BAR, Desktop, close_box, icon

ROOT = qemu_files.ROOT
OUT = os.path.join(ROOT, "build", "qemu-usb")
PORT = 5751
FSCK = os.path.join(ROOT, "build", "fsck-ao" + qemu_files.EXE)
XHCI = ["-device", "qemu-xhci,id=x"]

def boot_disk(q_dir): return ["-drive", "file=%s,format=raw,index=0,media=disk" % os.path.join(q_dir, "ao-os.iso")]

def stick(name, path, bus="x.0", port=None):
    return ["-drive", "if=none,id=%s,format=raw,file=%s" % (name, path), "-device", "usb-storage,id=d%s,drive=%s,bus=%s" % (name, name, bus) + (",port=%s" % port if port else "")]

def make_stick(path, files, partition=False):
    """A volume of its own or, as most sticks have it, in the first partition."""
    qemu_files.make_disk(path, files)
    if not partition: return
    volume = open(path, "rb").read()
    table = bytearray(63 * 512)
    struct.pack_into("<B3sB3sII", table, 446, 0, b"\0\0\0", 0x01, b"\0\0\0", 63, len(volume) // 512)
    table[510:512] = b"\x55\xaa"
    open(path, "wb").write(table + volume)

EFI, DATA = "c12a7328-f81f-11d2-ba4b-00a0c93ec93b", "ebd0a0a2-b9e5-4433-87c0-68b6b72699c7"

def write_gpt(path, sectors, parts):
    """A disk of this size with a GPT. parts: (type, first sector, sectors, what it begins with)"""
    entries = b"".join(struct.pack("<16s16sQQQ72s", uuid.UUID(kind).bytes_le, uuid.uuid4().bytes_le, first, first + n - 1, 0, "p".encode("utf-16le")) for kind, first, n, _ in parts).ljust(16384, b"\0")
    def header(here, other, table):
        h = struct.pack("<8sIIIIQQQQ16sQIII", b"EFI PART", 0x10000, 92, 0, 0, here, other, 34, sectors - 34, uuid.uuid5(uuid.NAMESPACE_DNS, "x").bytes_le, table, 128, 128, zlib.crc32(entries))
        return h[:16] + struct.pack("<I", zlib.crc32(h)) + h[20:]
    with open(path, "wb") as f:
        f.truncate(sectors * 512)
        for at, data in [(0, bytes(446) + struct.pack("<B3sB3sII", 0, b"\0\2\0", 0xEE, b"\xff" * 3, 1, sectors - 1) + bytes(48) + b"\x55\xaa"), (1, header(1, sectors - 1, 2)), (2, entries),
                         (sectors - 33, entries), (sectors - 1, header(sectors - 1, 1, sectors - 33))] + [(first, data) for _, first, _, data in parts]:
            f.seek(at * 512); f.write(data)

def read_gpt(path):
    """[(type, first sector, sectors)], after a look at both copies."""
    found = []
    with open(path, "rb") as f:
        sectors = f.seek(0, 2) // 512
        for here, other in ((1, sectors - 1), (sectors - 1, 1)):
            f.seek(here * 512); h = f.read(92)
            magic, _, size, crc, _, a, b, first, last, _, table, count, each, table_crc = struct.unpack("<8sIIIIQQQQ16sQIII", h)
            f.seek(table * 512); entries = f.read(count * each)
            if (magic, size, a, b, each) != (b"EFI PART", 92, here, other, 128) or crc != zlib.crc32(h[:16] + bytes(4) + h[20:]) or table_crc != zlib.crc32(entries): return []
            parts = [struct.unpack_from("<16s16sQQ", entries, i) for i in range(0, len(entries), 128)]
            found.append([(str(uuid.UUID(bytes_le=t)), p, q - p + 1) for t, _, p, q in parts if any(t)])
    return found[0] if found[0] == found[1] else []

def volume_of(path, partition=False):
    data = open(path, "rb").read()[63 * 512 if partition else 0:]
    alone = path + ".volume"
    open(alone, "wb").write(data)
    return data, subprocess.run([FSCK, "-n", alone], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode == 0

def start(here, args):
    q = Desktop(boot_disk(here) + args)
    q.dir = here
    return q

def input_devices(here):
    q = start(here, XHCI + ["-device", "usb-kbd,bus=x.0", "-device", "usb-mouse,bus=x.0"])
    try:
        q.wait_boot()                                       # QEMU gives the keys to the USB keyboard
        q.say("lsusb", "keyboard"); q.check("the mouse is there too", "mouse" in q.screen())
        q.type("clear\n"); q.type("ECHO x\b\b\b\b\b\b"); [q.key("backspace") for _ in range(4)]; q.type("echo A+b_\n")
        q.check("Shift and Backspace", q.wait_for("\nA+b_", 5))
        q.type("clear\n"); q.cmd("sendkey z 1500", 2); q.type("\n"); time.sleep(0.5)
        held = q.screen().count("z")
        q.check("a key held down repeats (%d)" % held, held > 10)
        q.type("clear\n"); q.type("snake.aob\n"); time.sleep(1); q.key("ctrl-c"); time.sleep(0.5)     # the keys below need it to end
        q.type("clear\n"); q.type("echo bcd"); q.key("left"); q.key("home"); q.key("delete"); q.type("e"); q.key("end"); q.type("\n")
        q.check("arrows, Home, End and Delete", q.wait_for("\nbcd", 5))
        q.type("aode\n"); time.sleep(2)
        q.click(*icon("paint"), 2); time.sleep(1); q.shot("paint")
        q.check("the mouse points and clicks", q.windows() == 2)
        q.click(*close_box(2, 640)); time.sleep(0.5); q.key("n")
        q.check("and closes the window", q.soon("closed", lambda: q.windows() == 1))
        return q.failed
    finally: q.close()

def sticks(here):
    a, b, c = (os.path.join(here, n) for n in ("a.img", "b.img", "c.img"))
    make_stick(a, {"HELLO   TXT": b"hello from a stick\n"}, partition=True)
    make_stick(b, {"OTHER   TXT": b"another stick\n"})
    open(c, "wb").write(bytes(1440 * 1024))                 # nothing on it
    before = open(b, "rb").read()
    q = start(here, XHCI + stick("a", a) + ["-drive", "if=none,id=b,format=raw,file=" + b, "-drive", "if=none,id=c,format=raw,file=" + c])
    try:
        q.wait_boot()
        q.say("lsusb", "disk")
        q.type("cd /\n"); q.say("ls", "usb")
        q.say("cat /usb/hello.txt", "hello from a stick")
        q.type("mkdir docs\n"); q.type("cd /usb\n"); time.sleep(0.5)
        q.say("pwd", "/usb")
        q.say("ls", "HELLO.TXT")
        q.type("mkdir sub\n"); q.type("cd sub\n"); q.type("write note.txt kept\n"); time.sleep(0.5)
        q.say("cat ../hello.txt", "hello from")
        q.say("cat /usb/sub/note.txt", "kept")
        q.type("cp /bin/snake.aob s.aob\n"); time.sleep(1); q.type("cp s.aob /back.aob\n"); time.sleep(1)
        q.say("ls", "s.aob")
        q.type("cd ../..\n"); time.sleep(0.5)
        q.say("pwd", "\n/\n")
        q.say("ls", "back.aob")
        q.type("cd /usb/sub\n"); time.sleep(0.5)
        q.cmd("device_del da"); time.sleep(2)               # pulled out while a shell is in it
        q.say("write lost.txt x", "removed")
        q.say("ls", "docs"); q.check("the folder of the stick is gone", "usb" not in q.screen())
        q.cmd("device_add usb-storage,id=db,drive=b,bus=x.0"); time.sleep(3)
        q.say("cat /usb/other.txt", "another stick")
        q.cmd("device_del db"); time.sleep(2)
        q.cmd("device_add usb-storage,id=dc,drive=c,bus=x.0"); time.sleep(3)
        q.say("lsusb", "disk")
        q.say("ls", "docs"); q.check("an empty stick is not mounted", "usb" not in q.screen())
        q.cmd("device_del dc")
        add = "drive_add 0 if=none,id=e,format=raw,file=" + b.replace("\\", "/")
        for i in range(8):                                  # pulled out while it is being set up, sooner or later
            q.cmd(add); q.cmd("device_add usb-storage,id=de,drive=e,bus=x.0", 0.1 + i % 4 * 0.2); q.cmd("device_del de", i % 3 * 0.3)
        q.cmd(add); q.cmd("device_add usb-storage,id=de,drive=e,bus=x.0"); time.sleep(3)
        q.say("cat /usb/other.txt", "another stick")
    finally: q.close()
    time.sleep(0.5)
    volume, sound = volume_of(a, True)
    q.check("the first stick is sound and has the files", sound and b"kept" in volume)
    program = open(os.path.join(ROOT, "build", "apps", "snake.aob"), "rb").read()
    q.check("a program was copied whole", program in volume)
    q.check("nothing was written to the second", open(b, "rb").read() == before)
    return q.failed

def hub(here):
    a = os.path.join(here, "a.img")
    make_stick(a, {"HELLO   TXT": b"in the firmware's partition\n"}); efi = open(a, "rb").read()      # with a GPT, as Windows and macOS make them
    make_stick(a, {"HELLO   TXT": b"behind two hubs\n"}); data = open(a, "rb").read()
    write_gpt(a, 16384, [(EFI, 2048, 4096, efi), (DATA, 6144, 4096, data)])
    q = start(here, ["-device", "nec-usb-xhci,id=first", "-device", "usb-mouse,bus=first.0"] + XHCI +
              ["-device", "usb-hub,id=h1,bus=x.0,port=1", "-device", "usb-hub,id=h2,bus=x.0,port=1.2", "-device", "usb-kbd,bus=x.0,port=1.1",
               "-drive", "if=none,id=a,format=raw,file=" + a, "-device", "usb-storage,id=da,drive=a,bus=x.0,port=1.2.3"])
    try:
        q.wait_boot()
        q.say("lsusb", "hub"); q.check("both hubs, and what is on two controllers", q.screen().count("hub") == 2 and "mouse" in q.screen() and "keyboard" in q.screen())
        q.say("cat /usb/hello.txt", "behind two hubs")
        q.cmd("device_del h2"); time.sleep(2)               # with the stick still in it
        q.type("clear\n"); q.type("lsusb\n"); time.sleep(1)
        q.check("a hub takes what is in it along", q.screen().count("hub") == 1 and "disk" not in q.screen())
        return q.failed
    finally: q.close()

def linux(here):
    """A disk with Linux on it: the firmware's partition first, then ext4."""
    if not qemu_files.e2fsprogs():
        Desktop.check(Desktop, "a disk with Linux on it", None)
        return Desktop.failed
    a, volume, files = (os.path.join(here, n) for n in ("a.img", "ext4.img", "files"))
    make_stick(a, {"HELLO   TXT": b"in the firmware's partition\n"}); efi = open(a, "rb").read()
    shutil.rmtree(files, ignore_errors=True)
    os.makedirs(os.path.join(files, "home", "ana"))
    open(os.path.join(files, "hello.txt"), "w").write("hello from Linux\n")
    open(os.path.join(files, "home", "ana", "note.txt"), "w").write("deep in ext4\n")
    shutil.copy(os.path.join(ROOT, "build", "apps", "snake.aob"), files)
    os.symlink("home/ana", os.path.join(files, "me"))
    open(volume, "wb").truncate(16 << 20)
    subprocess.check_call(["mke2fs", "-q", "-F", "-t", "ext4", "-d", files, volume])
    write_gpt(a, 40960, [(EFI, 2048, 4096, efi), ("0fc63daf-8483-4772-8e79-3d69d8477de4", 6144, 32768, open(volume, "rb").read())])
    firmware = open(a, "rb").read(6144 * 512)
    b = os.path.join(here, "b.img"); make_stick(b, {"OTHER   TXT": b"a FAT stick\n"})
    q = start(here, XHCI + stick("a", a, port="1") + stick("b", b, port="2"))
    try:
        q.wait_boot()
        q.say("mounts", "/usb ext4")
        q.say("cat /usb/hello.txt", "hello from Linux")
        q.type("cd /usb/me\n"); time.sleep(0.5)
        q.say("cat note.txt", "deep in ext4")
        q.type("write new.txt from-ao-os\n"); q.type("mkdir sub\n"); q.type("mv note.txt other.txt\n"); q.type("cp /bin/paint.aob sub/paint.aob\n"); q.type("rm ../hello.txt\n"); time.sleep(2)
        q.type("clear\n"); q.say("ls", "other.txt"); q.check("files can be made and renamed there", "new.txt" in q.screen() and "sub" in q.screen() and "note.txt" not in q.screen())
        q.type("cp /usb/snake.aob /usb2/back.aob\n"); time.sleep(1.5)
        q.type("cd /usb2\n"); q.say("ls", "back.aob"); q.type("cd /\n")
        q.cmd("device_del da"); time.sleep(2)
        q.type("clear\n"); q.say("mounts", "/usb2 FAT"); q.check("it leaves when it is pulled out", "ext4" not in q.screen())
        def partition():
            open(volume, "wb").write(open(a, "rb").read()[6144 * 512:(6144 + 32768) * 512])
            return volume
        def sound(): return subprocess.run(["e2fsck", "-fn", partition()], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode == 0
        def inside(name): return subprocess.run(["debugfs", "-R", "cat " + name, volume], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL).stdout
        program = open(os.path.join(ROOT, "build", "apps", "paint.aob"), "rb").read()
        q.check("e2fsck finds nothing wrong", sound())
        q.check("and what was written is there", inside("home/ana/new.txt").strip() == b"from-ao-os" and inside("home/ana/other.txt") == b"deep in ext4\n" and inside("home/ana/sub/paint.aob") == program and not inside("hello.txt"))
        for i in range(6):                                  # pulled out while it is written to
            q.cmd("drive_add 0 if=none,id=e,format=raw,file=" + a.replace("\\", "/")); q.cmd("device_add usb-storage,id=de,drive=e,bus=x.0,port=1"); time.sleep(2)
            q.type("cp /bin/paint.aob /usb/copy%d.aob\n" % i); time.sleep(0.05 + i * 0.12); q.cmd("device_del de"); time.sleep(1.5)
        q.cmd("drive_add 0 if=none,id=e,format=raw,file=" + a.replace("\\", "/")); q.cmd("device_add usb-storage,id=de,drive=e,bus=x.0,port=1"); time.sleep(2.5)
        q.type("clear\n"); q.say("mounts", "/usb ext4\n"); q.say("cat /usb/me/new.txt", "from-ao-os")
        q.cmd("device_del de"); time.sleep(1.5)
        q.check("sound after being pulled out in the middle", sound())
        copies = [inside("copy%d.aob" % i) for i in range(6)]       # cp writes 64 KB at a time
        q.check("each file is whole, or ends after one of its pieces", all(c == program or (program.startswith(c) and len(c) % 65536 == 0) for c in copies))
    finally: q.close()
    q.check("the other partition is as it was", open(a, "rb").read(6144 * 512) == firmware)
    q.check("a program was copied from it whole", open(os.path.join(files, "snake.aob"), "rb").read() in open(b, "rb").read())
    return q.failed

def boot(here):
    image, blank = os.path.join(here, "stick.img"), os.path.join(here, "ide.img")
    shutil.copy(os.path.join(ROOT, "ao-os.iso"), image)
    open(blank, "wb").write(bytes(4 << 20))
    q = Desktop(["-drive", "file=%s,format=raw,if=ide,index=0" % blank, "-device", "qemu-xhci,id=x,p3=0"] + ["-device", "usb-kbd,bus=x.0"] +
                stick("a", image)[:3] + ["usb-storage,id=da,drive=a,bus=x.0,bootindex=0"])
    q.dir = here
    try:
        q.wait_boot()
        q.type("install text\n"); q.check("the installer asks about the stick AO OS runs from", q.wait_for("the USB disk, 64 MB", 5) and "Are you sure" in q.screen())
        q.type("n"); q.check("and takes no for an answer", q.wait_for("Installation cancelled", 5))
        q.type("install text\n"); time.sleep(1); q.type("y"); time.sleep(1); q.type("2"); time.sleep(1)
        q.type("n"); q.check("it installs", q.wait_for("Installation complete", 90))
        time.sleep(5); q.wait_boot()
        q.say("cat welcome.txt", "Welcome to AO OS")
        q.type("write kept.txt it-is-here\n"); time.sleep(1); q.type("reboot\n"); time.sleep(2); q.wait_boot()
        q.say("cat /user/kept.txt", "it-is-here")
        q.say("mounts", "/ FAT16")
    finally: q.close()
    q.check("the other disk was left alone", not any(open(blank, "rb").read()))
    return q.failed

PARTS = [input_devices, sticks, hub, linux, boot]

def run(part):
    here = os.path.join(OUT, part.__name__)
    os.makedirs(here, exist_ok=True)
    qemu_files.SYMS.update(qemu_files.kernel_symbols())
    shutil.copy(os.path.join(ROOT, "ao-os.iso"), here)
    qemu_files.PORT = PORT + PARTS.index(part)
    return 1 if part(here) else 0

if __name__ == "__main__":
    sys.exit(qemu_aode.main(PARTS, run, __file__))
