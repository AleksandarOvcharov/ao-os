"""The installer, and the desktop at boot."""
import time
from aode.screen import BAR, GREY, TEAL, menu

def install(q):
    q.wait_boot()
    q.type("install\n"); time.sleep(1.5); q.shot("ask0")
    q.type("yes\n"); time.sleep(1); q.type("2"); time.sleep(1); q.shot("ask")
    q.check("the installer asks about the desktop", "Start the desktop at boot?" in q.screen())
    q.type("y")
    q.check("it installs", q.wait_for("Installation complete", 60))
    end = time.time() + 70
    while time.time() < end:
        q.key("ret"); time.sleep(1.5); q.shot("booted")
        if q.at(900, 300) == TEAL and q.at(600, BAR + 4) == GREY: break
    q.check("the desktop starts by itself after boot", q.at(900, 300) == TEAL)

    q.cmd("system_reset")                          # memory survives it, until the kernel clears its own
    end = time.time() + 60
    while time.time() < end and q.word("aode_config") != 0: q.key("ret")     # the boot menu
    while time.time() < end and q.word("aode_config") != 1: q.key("esc")     # it reads the file, then asks
    q.key("esc"); q.type("\n"); time.sleep(2); q.shot("esc")
    q.check("it offers the shell before the desktop", "Press Esc for the shell." in q.screen())
    q.check("Esc at boot stays in the shell", q.at(900, 300) != TEAL)
    q.say("cat /etc/aode.cfg", "boot=1")
