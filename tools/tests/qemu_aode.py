#!/usr/bin/env python3
"""Uses the desktop inside AO OS under QEMU with the mouse and the keyboard, and checks the screen.

Needs what qemu_files.py needs. The parts run at the same time, each on its own copy of the image; the
pictures they take go to build/qemu-aode/<part>/.
Usage: python tools/tests/qemu_aode.py [desktop|settings|notepad|files|leaving|memory|clipboard|typing|terminals|closing|cyrillic|folders|browser|install|
       tools|pictures|games|lists|sheet|weather|busy|edges|copies|keys|bar|crash|installer|bad_disk|bootmenu]
"""
import concurrent.futures, os, shutil, subprocess, sys, time
import qemu_files
from qemu_files import ROOT, SYMS
from aode.around import bar, copies, edges, keys
from aode.bootmenu import bootmenu
from aode.browser import browser
from aode.crash import crash
from aode.install import install, installer, bad_disk
from aode.programs import LOOP, busy, games, lists, pictures, sheet, tools, weather
from aode.screen import Desktop
from aode.terminals import closing, cyrillic, folders, terminals, typing
from aode.windows import clipboard, desktop, files, leaving, memory, notepad, settings

OUT = os.path.join(ROOT, "build", "qemu-aode")
PORT = 5711                                    # and the next ones, one for each part

PARTS = [desktop, settings, notepad, files, leaving, memory, clipboard, typing, terminals, closing, cyrillic, folders, browser, install,
         tools, pictures, games, lists, sheet, weather, busy, edges, copies, keys, bar, crash, installer, bad_disk, bootmenu]

def run(part):
    here = os.path.join(OUT, part.__name__)
    os.makedirs(here, exist_ok=True)
    SYMS.update(qemu_files.kernel_symbols())
    shutil.copy(os.path.join(ROOT, "ao-os.iso"), here)          # it is written to; Qemu takes it from ROOT
    qemu_files.ROOT = here
    qemu_files.PORT = PORT + PARTS.index(part)
    empty = os.path.join(here, "empty.img")
    open(empty, "wb").write(bytes(1440 * 1024))
    if part is folders: qemu_files.make_disk(empty, {"MINE    TXT": b"mine\n"})
    if part is cyrillic:
        text = "\u0437\u0434\u0440\u0430\u0432\u0435\u0439 \u201e\u4e2d\u201c\n".encode()
        qemu_files.make_disk(empty, {"ODD     TXT": text, "UTF8    TXT": text[:15], "OLD     TXT": text[:14].decode().encode("cp1251")})
    if part is busy: qemu_files.make_disk(empty, {"LOOP    AOB": LOOP})
    more = []
    if part in (browser, weather, bar): more += ["-netdev", "user,id=n", "-device", "ne2k_pci,netdev=n"]
    if part is bad_disk:
        with open(os.path.join(here, "drive.img"), "wb") as f: f.truncate(256 << 20)
        more += ["-drive", "if=none,id=m,format=raw,file=" + os.path.join(here, "drive.img"), "-device", "nvme,serial=1,drive=m"]
    if part is games: more += ["-audiodev", "wav,id=s,path=" + os.path.join(here, "sound.wav"), "-machine", "pcspk-audiodev=s"]
    if part is bar:                             # firmware that names a battery: Name (_HID, EisaId ("PNP0C0A"))
        table = os.path.join(here, "battery.aml")
        open(table, "wb").write(b"\x08_HID\x0C\x41\xD0\x0C\x0A")
        more += ["-acpitable", "sig=SSDT,data=" + os.path.relpath(table)]     # a colon, as after C, would end the name
    drives = ["-drive", "file=%s,format=raw,index=0,media=disk" % os.path.join(here, "ao-os.iso"), "-drive", "file=%s,format=raw,if=ide,index=1" % empty]
    q = Desktop(drives + more)
    q.disk = empty
    q.dir = here
    try:
        part(q)
    finally:
        q.close()
    return 1 if q.failed else 0

def main(parts, run, script):
    if len(sys.argv) > 1:
        began, bad = time.time(), run({p.__name__: p for p in parts}[sys.argv[1]])
        print("     %d s" % (time.time() - began))
        return bad
    # The parts work with the clock: with more of them than processors they would fail for no reason
    def child(p): return subprocess.run([sys.executable, os.path.abspath(script), p.__name__], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    bad = 0
    with concurrent.futures.ThreadPoolExecutor(max(2, (os.cpu_count() or 2) - 1)) as pool:
        for p, done in zip(parts, pool.map(child, parts)):
            text = done.stdout.decode(errors="replace")
            print("== " + p.__name__); print(text, end="", flush=True)
            bad += done.returncode != 0
            if done.returncode and "GITHUB_ACTIONS" in os.environ:     # on the page of the run, which needs no login to read
                for line in [l for l in text.splitlines() if l.startswith("FAIL")] or text.splitlines()[-1:]: print("::error::%s: %s" % (p.__name__, line))
    return 1 if bad else 0

if __name__ == "__main__":
    sys.exit(main(PARTS, run, __file__))
