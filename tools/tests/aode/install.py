"""The installer, and the desktop at boot."""
import time
from aode.screen import menu, window

def install(q):
    q.wait_boot()
    q.type("install text\n"); time.sleep(1.5); q.shot("ask0")
    q.type("yes\n"); time.sleep(1); q.type("2"); time.sleep(1); q.shot("ask")
    q.check("the installer asks about the desktop", "Start the desktop at boot?" in q.screen())
    q.type("y")
    q.check("it installs", q.wait_for("Installation complete", 60))
    end = time.time() + 70
    while time.time() < end:
        q.key("ret"); time.sleep(1.5); q.shot("booted")
        if q.wall(900, 300) and q.bar(): break
    q.check("the desktop starts by itself after boot", q.wall(900, 300))

    q.cmd("system_reset")                          # memory survives it, until the kernel clears its own
    end = time.time() + 60
    while time.time() < end and q.word("aode_config") != 0: q.key("ret")     # the boot menu
    while time.time() < end and q.word("aode_config") != 1: q.key("esc")     # it reads the file, then asks
    q.key("esc"); q.type("\n"); time.sleep(2); q.shot("esc")
    q.check("it offers the shell before the desktop", "Press Esc for the shell." in q.screen())
    q.check("Esc at boot stays in the shell", not q.wall(900, 300))
    q.say("cat /etc/aode.cfg", "boot=1")

FULL, SIDE = (192, 164), 150                       # the corner of the installer on the whole screen, and how wide its steps are
def step(q, corner, n, seconds=6):
    """Is the n-th step the one it is at?"""
    x, y = corner[0] + 4, corner[1] + 66
    return q.soon("step%d" % n, lambda: q.at(x, y + 30 * n) == (0x2F, 0x6F, 0xE0), seconds)
def row(corner, n): return corner[0] + 200, corner[1] + 85 + 48 * n
def go(corner): return corner[0] + 580, corner[1] + 408       # "Next" and what it becomes
def started(q, corner, answers):
    q.type("install\n"); q.check("the installer opens", step(q, corner, 0))
    for n, answer in enumerate(answers):
        q.click(*row(corner, answer)); q.click(*go(corner))
        q.check("it goes on to step %d" % (n + 2), step(q, corner, n + 1))

def installer(q):
    """With the keys on the whole screen, and with the mouse in a window."""
    q.wait_boot()
    q.type("install\n"); q.check("the installer has the whole screen", step(q, FULL, 0))
    q.key("esc"); q.say("echo back", "back\n")
    q.type("install\n"); step(q, FULL, 0); q.key("ret"); step(q, FULL, 1); q.key("ret"); q.check("Enter goes on", step(q, FULL, 2))
    q.key("ret"); time.sleep(1); q.check("but erases nothing before the box is marked", step(q, FULL, 2))
    q.cmd("block_set_io_throttle ide0-hd0 0 0 0 200 0 0")
    q.key("down"); q.key("spc"); q.key("ret"); q.check("then it installs", step(q, FULL, 3)); time.sleep(3); q.shot("working")
    q.check("and nothing is written over it", all(q.at(x, y) == (0x10, 0x18, 0x30) for y in range(20, 160) for x in range(0, 60, 3)))
    q.cmd("block_set_io_throttle ide0-hd0 0 0 0 0 0 0")
    q.check("and gets to its end", step(q, FULL, 4, 60)); q.key("ret"); time.sleep(4); q.wait_boot()
    q.say("mounts", "/ FAT16"); q.say("cat welcome.txt", "This folder is yours"); q.say("cat /etc/aode.cfg", "boot=0")

    q.type("write old.txt x\n"); q.type("aode\n"); time.sleep(4)
    here = window(2)
    started(q, here, [0, 3])
    q.click(*row(here, 1)); q.click(*go(here)); q.check("it installs from the desktop too", step(q, here, 4, 60))
    q.click(*go(here)); time.sleep(4)
    end = time.time() + 60
    while time.time() < end:
        q.key("ret"); time.sleep(1.5); q.shot("booted")
        if q.wall(900, 300) and q.bar(): break
    q.check("the desktop starts by itself, as it was running", q.wall(900, 300))
    q.say("mounts", "/ ext4"); q.type("clear\n"); q.type("ls\n"); time.sleep(1); q.check("and all is new", "welcome.txt" in q.screen() and "old.txt" not in q.screen())

def bad_disk(q):
    """An internal drive that does not answer; and the installer from the boot menu."""
    q.wait_boot(); q.type("aode\n"); time.sleep(4)
    here = window(2)
    started(q, here, [1, 3])
    q.cmd("block_set_io_throttle m 0 0 10 0 0 0")
    q.click(*row(here, 1)); q.click(*go(here)); q.check("it tries", step(q, here, 3))
    q.check("and says that it cannot", q.soon("bad", lambda: q.at(here[0] + 540, here[1] + 400) == (0x2F, 0x6F, 0xE0), 60)); q.shot("bad")
    q.click(*go(here)); q.check("it can be tried again", step(q, here, 0)); q.click(*row(here, 1)); q.shot("again")
    q.check("without that drive", q.at(here[0] + 176, here[1] + 113) == (0xF0, 0xF2, 0xF7))
    q.key("esc"); time.sleep(1); q.say("cat welcome.txt", "This folder is yours")

    q.cmd("system_reset"); q.w = 1024; end = time.time() + 30
    while time.time() < end and q.w == 1024: time.sleep(0.5); q.shot("menu")
    time.sleep(1)
    for key in ("down", "ret", "left", "ret"): q.key(key); time.sleep(0.5)
    q.check("\"Reinstall\" in the boot menu opens it", step(q, FULL, 0, 60))
    q.key("esc"); time.sleep(1); q.say("echo back", "back\n")
