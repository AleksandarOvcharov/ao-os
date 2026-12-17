#!/usr/bin/env python3
"""Runs tools/tests/user/files.c inside AO OS under QEMU and checks that it reports no failures.

Needs: x86_64-elf-gcc (or AO_CC="gcc <flags>"), qemu-system-x86_64, build/mkfs-ao (make host-tools) and ao-os.iso (make iso).
Usage: python tools/tests/qemu_files.py
"""
import os, re, socket, struct, subprocess, sys, time

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "build", "qemu-files")
EXE = ".exe" if os.name == "nt" else ""
PORT = 5611
KEYS = {' ': 'spc', '.': 'dot', '-': 'minus', '/': 'slash', '\n': 'ret'}

def build_disk():
    os.makedirs(OUT, exist_ok=True)
    elf = os.path.join(OUT, "files.elf")
    subprocess.check_call(os.environ.get("AO_CC", "x86_64-elf-gcc").split() + ["-std=gnu99", "-ffreestanding", "-O2", "-nostdlib", "-mno-red-zone",
                           "-mno-sse", "-I" + os.path.join(ROOT, "include"), "-e", "_start", "-s",
                           "-Wl,-z,max-page-size=4096", os.path.join(ROOT, "tools/tests/user/files.c"), "-o", elf])
    img = os.path.join(OUT, "user.img")
    open(img, "wb").write(bytes(1440 * 1024))
    subprocess.check_call([os.path.join(ROOT, "build", "mkfs-ao" + EXE), "-F", "12", "-q", img])
    d = bytearray(open(img, "rb").read())
    rsv, nfat, rootn = struct.unpack_from("<H", d, 14)[0], d[16], struct.unpack_from("<H", d, 17)[0]
    spf, spc = struct.unpack_from("<H", d, 22)[0], d[13]
    root = (rsv + nfat * spf) * 512
    data = root + rootn * 32
    blob = open(elf, "rb").read()
    count = (len(blob) + 512 * spc - 1) // (512 * spc)
    for k in range(count):                      # one FAT12 chain starting at cluster 2
        c = 2 + k
        val = 0xFFF if k == count - 1 else c + 1
        for f in range(nfat):
            o = (rsv + f * spf) * 512 + c * 3 // 2
            w = struct.unpack_from("<H", d, o)[0]
            w = (w & 0x000F) | (val << 4) if c & 1 else (w & 0xF000) | val
            struct.pack_into("<H", d, o, w)
    d[data:data + len(blob)] = blob
    d[root:root + 11] = b"FILES   ELF"
    d[root + 11] = 0x20
    struct.pack_into("<HI", d, root + 26, 2, len(blob))
    open(img, "wb").write(d)
    return img

class Qemu:
    def __init__(self, img):
        args = ["qemu-system-x86_64", "-drive", "file=%s,format=raw,index=0,media=disk" % os.path.join(ROOT, "ao-os.iso"),
                "-drive", "file=%s,format=raw,if=ide,index=1" % img, "-m", "32", "-display", "none",
                "-monitor", "tcp:127.0.0.1:%d,server,nowait" % PORT]
        self.p = subprocess.Popen(args)
        for _ in range(50):
            try:
                self.s = socket.create_connection(("127.0.0.1", PORT)); break
            except OSError:
                time.sleep(0.2)
        self.s.settimeout(0.5)
        self.cmd("")
    def cmd(self, c, wait=0.15):
        self.s.sendall((c + "\n").encode()); time.sleep(wait)
        out = b""
        try:
            while True:
                d = self.s.recv(65536)
                if not d: break
                out += d
        except Exception:
            pass
        return out.decode(errors="ignore")
    def type(self, text):
        for ch in text:
            self.cmd("sendkey " + KEYS.get(ch, ch), 0.12)
    def screen(self):
        words = []
        for line in self.cmd("xp /2000xh 0xb8000", 0.6).splitlines():
            m = re.match(r"[0-9a-f]+:\s+(.*)", line.strip())
            if m: words += [int(x, 16) for x in re.findall(r"0x([0-9a-f]{4})", m.group(1))]
        return "\n".join("".join(chr(w & 0xFF) if 32 <= (w & 0xFF) < 127 else " " for w in words[r * 80:(r + 1) * 80]).rstrip()
                         for r in range(25))
    def wait_for(self, text, seconds):
        end = time.time() + seconds
        while time.time() < end:
            if text in self.screen(): return True
            time.sleep(1)
        return False
    def close(self):
        try: self.cmd("quit", 0.1)
        except Exception: pass
        self.p.kill()

def main():
    q = Qemu(build_disk())
    ok = True
    try:
        time.sleep(18)                          # boot
        q.type("echo warmup\n"); time.sleep(3); q.type("\n"); time.sleep(2)   # the first keys after boot are unreliable
        for command, done in (("files.elf", "files done, failures: 0"),
                              ("mount ramfs /ram", "Mounted ramfs"),
                              ("files.elf ram", "ram done, failures: 0")):
            q.type("clear\n"); q.type(command + "\n")
            found = q.wait_for(done, 60)
            print(("ok   " if found else "FAIL ") + command)
            ok = ok and found
            if not found: print(q.screen())
    finally:
        q.close()
    return 0 if ok else 1

if __name__ == "__main__":
    sys.exit(main())
