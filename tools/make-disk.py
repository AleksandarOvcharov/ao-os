#!/usr/bin/env python3
"""Makes a disk for QEMU with AO OS installed on it: files and settings stay there when QEMU is closed.

It does what a user would do: starts a copy of ao-os.iso, types "install text" and answers. The desktop starts at boot.
Needs what tools/tests/qemu_files.py needs, and a build ("make").
Usage: python tools/make-disk.py ao-os-disk.img
       qemu-system-x86_64 -drive file=ao-os-disk.img,format=raw -m 64
"""
import os, shutil, socket, sys, tempfile, time
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "tests"))
import qemu_files
from aode.screen import Desktop

def main():
    if len(sys.argv) != 2: sys.exit(__doc__)
    if os.path.exists(sys.argv[1]): sys.exit("%s is there already, maybe with somebody's files: give another name" % sys.argv[1])
    qemu_files.SYMS.update(qemu_files.kernel_symbols())
    with tempfile.TemporaryDirectory() as here:
        disk, empty = os.path.join(here, "ao-os.iso"), os.path.join(here, "empty.img")
        shutil.copy(os.path.join(qemu_files.ROOT, "ao-os.iso"), disk)
        open(empty, "wb").write(bytes(1440 * 1024))
        qemu_files.ROOT = here
        with socket.socket() as s:
            s.bind(("127.0.0.1", 0)); qemu_files.PORT = s.getsockname()[1]
        q = Desktop(empty)
        try:
            q.wait_boot()
            q.type("install text\n"); time.sleep(1.5)
            q.type("yes\n"); time.sleep(1); q.type("2"); time.sleep(1); q.type("y")
            done = q.wait_for("Installation complete", 60)
        finally:
            q.close()
            q.p.wait()
        if not done: sys.exit("the installer did not get to its end")
        shutil.copy(disk, sys.argv[1])
    print("made " + sys.argv[1])

if __name__ == "__main__":
    main()
