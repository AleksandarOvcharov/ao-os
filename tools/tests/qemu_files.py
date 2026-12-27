#!/usr/bin/env python3
"""Builds tools/tests/user/files.c into files.aob, runs it inside AO OS under QEMU and checks that it reports no failures.

Needs: x86_64-elf-gcc and x86_64-elf-nm (or AO_CC="gcc <flags>" and AO_NM=nm), qemu-system-x86_64, build/mkfs-ao, build/aobcompile and build/libao.a (make host-tools) and ao-os.iso (make iso).
Usage: python tools/tests/qemu_files.py
"""
import os, re, shutil, socket, struct, subprocess, sys, time

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "build", "qemu-files")
EXE = ".exe" if os.name == "nt" else ""
MKFS = os.path.join(ROOT, "build", "mkfs-ao" + EXE)
PORT = 5611
KEYS = {' ': 'spc', '.': 'dot', '-': 'minus', '/': 'slash', '\n': 'ret', '(': 'shift-9', ')': 'shift-0'}

ANYWHERE = ["-fpie", "-pie", "-fvisibility=hidden", "-Wl,--no-dynamic-linker"]
FIXED = ["-fno-pie", "-no-pie", "-Wl,-Ttext-segment=0x200000"]

def program(name, how=ANYWHERE, called=None):
    """tools/tests/user/<name>.c as an executable of AO OS, called another name if there are several."""
    os.makedirs(OUT, exist_ok=True)
    linked = os.path.join(OUT, (called or name) + ".out")
    aob = os.path.join(OUT, (called or name) + ".aob")
    subprocess.check_call(os.environ.get("AO_CC", "x86_64-elf-gcc").split() + ["-std=gnu99", "-ffreestanding", "-O2", "-nostdlib", "-mno-red-zone",
                           "-mno-sse", "-I" + os.path.join(ROOT, "lib/include"), "-I" + os.path.join(ROOT, "include"), "-e", "_start"] + how + [
                           "-Wl,-z,max-page-size=4096", os.path.join(ROOT, "tools/tests/user", name + ".c"), os.path.join(ROOT, "build", "libao.a"), "-o", linked])
    subprocess.check_call([os.path.join(ROOT, "build", "aobcompile" + EXE), linked, aob, name])
    return open(aob, "rb").read()

def build_disk():
    return make_disk(os.path.join(OUT, "user.img"), {"FILES   AOB": program("files"), "UTF8    TXT": UTF8})

UTF8 = ("\u0437\u0434\u0440\u0430\u0432\u0435\u0439 " * 700).encode()     # more than cat reads at a time

def make_disk(img, files):
    """A FAT12 image with these files, {8.3 name of 11 characters: bytes}, in its root."""
    open(img, "wb").write(bytes(1440 * 1024))
    subprocess.check_call([MKFS, "-F", "12", "-q", img])
    d = bytearray(open(img, "rb").read())
    rsv, nfat, rootn = struct.unpack_from("<H", d, 14)[0], d[16], struct.unpack_from("<H", d, 17)[0]
    spf, spc = struct.unpack_from("<H", d, 22)[0], d[13]
    root = (rsv + nfat * spf) * 512
    data = root + rootn * 32
    first = 2
    for i, (name, blob) in enumerate(files.items()):
        count = (len(blob) + 512 * spc - 1) // (512 * spc)
        for c in range(first, first + count):       # one FAT12 chain
            val = 0xFFF if c == first + count - 1 else c + 1
            for f in range(nfat):
                o = (rsv + f * spf) * 512 + c * 3 // 2
                w = struct.unpack_from("<H", d, o)[0]
                w = (w & 0x000F) | (val << 4) if c & 1 else (w & 0xF000) | val
                struct.pack_into("<H", d, o, w)
        at = data + (first - 2) * spc * 512
        d[at:at + len(blob)] = blob
        d[root + i * 32:root + i * 32 + 11] = name.encode()
        d[root + i * 32 + 11] = 0x20
        struct.pack_into("<HI", d, root + i * 32 + 26, first, len(blob))
        first += count
    open(img, "wb").write(d)
    return img

def kernel_symbols():
    nm = os.environ.get("AO_NM", "x86_64-elf-nm").split()
    out = subprocess.check_output(nm + [os.path.join(ROOT, "build", "ao-os.elf")]).decode()
    rows = [l.split() for l in out.splitlines() if len(l.split()) == 3]
    rows.sort(key=lambda r: r[1].isupper())     # globals last: they win over a file's own symbol of the same name
    return {name: int(addr, 16) for addr, _, name in rows}

SYMS = {}
SMAP = "qemu64,+smep,+smap"                    # the kernel is stopped when it touches a program's memory by accident
PACE = 0.045                                   # QEMU holds a key for 20 ms and waits as long before the next: faster would only fill its queue
STRIDE = 240                                   # TERM_MAX_WIDTH in include/vga.h

class Qemu:
    """img: the second IDE disk, or the arguments for all disks as a list."""
    due = 1                                         # prompts to come: the first is that of the greeting
    def __init__(self, img):
        args = ["qemu-system-x86_64"] + (img if isinstance(img, list) else ["-drive", "file=%s,format=raw,index=0,media=disk" % os.path.join(ROOT, "ao-os.iso"),
                "-drive", "file=%s,format=raw,if=ide,index=1" % img]) + ([] if "-m" in img else ["-m", "32"]) + ([] if "-smp" in img else ["-smp", os.environ.get("AO_SMP", "2")]) + ([] if "-cpu" in img else ["-cpu", SMAP]) + ["-accel", "tcg,tb-size=128", "-display", "none",      # it would reserve 1 GB each
                "-monitor", "tcp:127.0.0.1:%d,server,nowait" % PORT]
        # What AO OS wants on the disk is in the image, but this computer need not hurry: half of a start is writing the system files
        args = [a + ",cache=unsafe" if before == "-drive" and "file=" in a else a for before, a in zip([""] + args, args)]
        self.p = subprocess.Popen(args)
        try:
            for _ in range(50):
                try:
                    self.s = socket.create_connection(("127.0.0.1", PORT)); break
                except OSError:
                    time.sleep(0.2)
            self.cmd("")
        except BaseException:
            self.p.kill()                               # it would keep the output open, and whoever reads it waiting
            raise
    def send(self, c):
        self.s.sendall((c + "\n").encode()); self.due += 1
    def cmd(self, c, wait=0):
        """What the monitor answers. It shows a prompt after each command: those of the keys before this one can still be on their way."""
        self.send(c)
        self.s.settimeout(60)
        out = b""
        while out.count(b"(qemu) ") < self.due:
            more = self.s.recv(65536)
            if not more: break                          # it quit
            out += more
        self.due = 0
        time.sleep(wait)
        return (b"(qemu) " + out).split(b"(qemu) ")[-2].decode(errors="ignore")
    def type(self, text):
        for ch in text:
            self.send("sendkey %s 20" % KEYS.get(ch, ch)); time.sleep(PACE)
    def screen(self):
        """The last 30 lines of the terminal. The screen is a framebuffer, so this reads the terminal's own
        history out of the kernel's memory (addresses from the symbol table; the kernel is identity-mapped)."""
        cur = int(re.search(r"[0-9a-f]{8,}:\s+0x([0-9a-f]+)", self.cmd("xp /1xw 0x%x" % SYMS["first_terminal"])).group(1), 16)
        first = max(0, cur - 29)
        data = []
        for line in self.cmd("xp /%dxh 0x%x" % (30 * STRIDE, SYMS["term_buffer"] + first * STRIDE * 2)).splitlines():
            m = re.match(r"[0-9a-f]+:\s+(.*)", line.strip())
            if m: data += [int(x, 16) for x in re.findall(r"0x([0-9a-f]{4})", m.group(1))]
        return "\n".join("".join(chr(c) if c >= 32 else " " for c in data[r * STRIDE:(r + 1) * STRIDE]).rstrip()
                         for r in range(cur - first + 1))
    def wait_for(self, text, seconds):
        end = time.time() + seconds
        while time.time() < end:
            if text in self.screen(): return True
            time.sleep(0.2)
        return False
    def wait_boot(self):
        """Enter for the boot menu, until the shell is there: the first start writes the system files, which can take long."""
        for _ in range(40):
            self.type("\n")
            for _ in range(5):
                time.sleep(0.2)
                try:
                    there = self.screen()           # the old one stays in memory until the kernel starts again
                    if "AO-OS:/user>" in there and "Rebooting" not in there: return
                except AttributeError: pass     # the monitor gave no answer yet
    def close(self):
        try: self.cmd("quit", 0.1)
        except Exception: pass
        self.p.kill()

def slow_disk(img):
    """A disk that takes half a second for each sector is slow, not broken."""
    q = Qemu(img)
    try:
        q.wait_boot()                               # the boot menu's program alone is 470 sectors
        q.cmd("block_set_io_throttle ide0-hd1 0 0 0 2 0 0")
        q.type("echo warmup\n"); time.sleep(2)
        q.type("clear\n"); q.type("write slow.txt it-is-there\n")
        ok = q.wait_for("File written", 60)
        print(("ok   " if ok else "FAIL ") + "write to a slow disk")
        if not ok: print(q.screen())
        q.cmd("block_set_io_throttle ide0-hd1 0 0 0 1 0 0"); letters = "abcdefghijklmnopqrstuvwxyz"
        q.type("write slow.txt again\n"); q.type("echo " + letters + "\n")
        kept = q.wait_for("\n" + letters, 60)
        print(("ok   " if kept else "FAIL ") + "no key is lost while the disk is busy")
        if not kept: print(q.screen())
        return ok and kept
    finally:
        q.close()

def utf8(img):
    """A UTF-8 file is shown and edited as text, and stays UTF-8."""
    q = Qemu(img)
    try:
        q.wait_boot()
        q.type("echo warmup\n"); time.sleep(1)
        q.type("clear\n"); q.type("cat /utf8.txt\n"); time.sleep(3)
        text = q.screen().split("AO-OS")[0 if "cat /utf8" not in q.screen() else 1]
        shown = set(text) <= set(UTF8.decode() + "\n") and len(text) > 1000
        q.type("edit /utf8.txt\n"); time.sleep(3); q.type("end"); q.send("sendkey esc 20"); time.sleep(3)
    finally:
        q.close()
    kept = b"end" in open(img, "rb").read() and open(img, "rb").read().count(UTF8[:14]) >= 690     # some cross a sector's end
    print(("ok   " if shown else "FAIL ") + "cat a long UTF-8 file")
    print(("ok   " if kept else "FAIL ") + "edit keeps it UTF-8")
    return shown and kept

def e2fsprogs():
    """Whether the tools for ext4 are here. Windows has none; Debian keeps them where only root looks."""
    if "/usr/sbin" not in os.environ["PATH"].split(os.pathsep): os.environ["PATH"] += os.pathsep + "/usr/sbin"
    if shutil.which("e2fsck"): return True
    print("     e2fsck is missing (package e2fsprogs)", flush=True)
    return False

def main():
    SYMS.update(kernel_symbols())
    img = build_disk()
    q = Qemu(img)
    ok = True
    try:
        q.wait_boot()
        q.type("echo warmup\n"); time.sleep(3); q.type("\n"); time.sleep(2); q.type("cd /\n"); time.sleep(1)   # the first keys after boot are unreliable
        for command, done in (("files.aob", "files done, failures: 0"),
                              ("mount ramfs /ram", "Mounted ramfs"),
                              ("files.aob ram", "ram done, failures: 0")):
            q.type("clear\n"); q.type(command + "\n")
            found = q.wait_for(done, 200)             # every sector is flushed: slow on some hosts
            print(("ok   " if found else "FAIL ") + command)
            ok = ok and found
            if not found: print(q.screen())
    finally:
        q.close()
    ok = utf8(img) and ok
    ok = slow_disk(img) and ok
    return 0 if ok else 1

if __name__ == "__main__":
    sys.exit(main())
