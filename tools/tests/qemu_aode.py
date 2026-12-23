#!/usr/bin/env python3
"""Uses the desktop inside AO OS under QEMU with the mouse and the keyboard, and checks the screen.

Needs what qemu_files.py needs. The parts run at the same time, each on its own copy of the image; the
pictures they take go to build/qemu-aode/<part>/.
Usage: python tools/tests/qemu_aode.py [desktop|settings|notepad|files|leaving|memory|clipboard|typing|terminals|closing|cyrillic|folders|browser|install]
"""
import http.server, os, re, shutil, subprocess, sys, threading, time
import qemu_files
from qemu_files import Qemu, ROOT, SYMS

qemu_files.KEYS.update({'=': 'equal', '_': 'shift-minus', '*': 'shift-8', '\b': 'backspace', '\x1b': 'esc', '\t': 'tab', '+': 'shift-equal', '|': 'shift-backslash', ':': 'shift-semicolon', '&': 'shift-7'})
qemu_files.KEYS.update({chr(c): 'shift-' + chr(c + 32) for c in range(65, 91)})
OUT = os.path.join(ROOT, "build", "qemu-aode")
PORT = 5711                                    # and the next ones, one for each part

TEAL, NAVY, GREY, WHITE = (0, 0x80, 0x80), (0, 0, 0x80), (0xC0,) * 3, (255,) * 3
BAR = 768 - 28

class Desktop(Qemu):
    failed = 0
    def type(self, text):
        for ch in text: self.key(qemu_files.KEYS.get(ch, ch))
    def word(self, name):
        m = re.search(r"[0-9a-f]{8,}:\s+0x([0-9a-f]+)", self.cmd("xp /1xw 0x%x" % SYMS[name]))
        return int(m.group(1), 16)
    def point(self, x, y):
        """Moves the pointer there, looking at where the kernel says it is."""
        for _ in range(12):
            dx, dy = x - self.word("mx"), y - self.word("my")
            if not dx and not dy: return
            self.cmd("mouse_move %d %d" % (dx, dy), 0.1)
        raise RuntimeError("the pointer did not get to %d,%d" % (x, y))
    def button(self, state):
        self.cmd("mouse_button %d" % state, 0.06)
    def click(self, x, y, times=1):
        self.point(x, y)
        for _ in range(times): self.button(1); self.button(0)
        time.sleep(0.6)
    def drag(self, x0, y0, x1, y1):
        self.point(x0, y0); self.button(1); self.point(x1, y1); self.button(0); time.sleep(0.6)
    def key(self, name):
        self.cmd("sendkey %s 20" % name, 0.05)
    def shot(self, name):
        path = os.path.join(self.dir, name + ".ppm")
        self.cmd("screendump " + path)
        data = open(path, "rb").read()
        head = re.match(rb"P6\s+(\d+)\s+(\d+)\s+255\s", data)
        self.w, self.pixels = int(head.group(1)), data[head.end():]
    def at(self, x, y):
        o = (y * self.w + x) * 3
        return tuple(self.pixels[o:o + 3])
    def check(self, what, good):
        print(("ok   " if good else "FAIL ") + what, flush=True)
        self.failed += not good
    def title(self, i):
        """The i-th button on the bar."""
        found = re.findall(r"0x([0-9a-f]{2})\b", self.cmd("xp /32xb 0x%x" % (SYMS["wins"] + i * 44 + 4)).split("\n", 1)[1])
        return bytes(int(b, 16) for b in found).split(b"\0")[0].decode("cp1251")
    def windows(self):
        return self.word("nwins")
    def say(self, command, expect, seconds=15):
        """Types a command in the terminal and waits for its answer."""
        self.type("clear\n"); self.type(command + "\n")
        found = self.wait_for(expect, seconds)
        self.check(command, found)
        if not found: print(self.screen())
    def wait_boot(self):
        """Presses Enter for the boot menu until the kernel is up, then waits for the shell."""
        end = time.time() + 60
        while time.time() < end:
            self.key("ret"); time.sleep(1)
            try:
                if "AO-OS:/user>" in self.screen(): break
            except Exception: pass
        time.sleep(1)
        self.type("echo warmup\n"); time.sleep(1); self.type("\n"); time.sleep(0.5)     # the first keys may get lost

def window(n):
    """The corner of the inside of the n-th window opened since the desktop started."""
    return 124 + 28 * ((n - 1) % 8), 40 + 28 * ((n - 1) % 8)

def icon(n): return 56, 28 + 72 * n         # files, notepad, paint, snake, settings

def menu(n):
    """A line of the start menu, counted from below: Shut down, Restart, Exit, New terminal, Terminal, fm, snake."""
    return BAR + 7 - 20 * n

def close_box(n, w): return window(n)[0] + w - 11, window(n)[1] - 11

def desktop(q):
    q.wait_boot()
    q.type("aode\n"); time.sleep(2)
    q.point(700, 600); q.shot("start")
    q.check("wallpaper, taskbar and the terminal's window", q.at(900, 300) == TEAL and q.at(600, BAR + 4) == GREY and q.windows() == 1)
    q.click(*icon(2)); q.shot("selected")
    q.check("one click selects", q.at(37, 12 + 144 + 38) == NAVY and q.windows() == 1)
    q.click(*icon(2), 2); time.sleep(1); q.shot("paint")
    q.check("a double click starts paint in a window", q.windows() == 2 and q.at(window(2)[0] + 100, window(2)[1] + 100) == (0x10, 0x18, 0x20))
    x, y = window(2)
    q.drag(x + 100, y + 100, x + 160, y + 100); q.shot("painted")
    q.check("paint paints", q.at(x + 100, y + 100) == WHITE)
    q.click(240, BAR + 12); q.point(900, 600); q.shot("minimized")
    q.check("its button on the bar minimizes it", q.windows() == 2 and q.at(x + 640, y + 480) == TEAL)
    q.click(240, BAR + 12); q.point(900, 600); q.shot("restored")
    q.check("and brings it back", q.at(x + 100, y + 100) == WHITE)
    q.click(*close_box(2, 640)); time.sleep(1)
    q.check("its close button ends it", q.windows() == 1)

    tx, ty = window(1)
    q.drag(tx + 100, ty - 10, 100, 767); q.shot("low")
    q.check("a window cannot be dragged under the bar", q.at(200, BAR - 10) == NAVY)
    q.drag(200, BAR - 10, tx + 200, ty - 10)
    q.click(130, 420); q.type("mount ramfs /bin\n"); time.sleep(0.5)      # hides the programs
    q.click(*icon(2), 2); q.shot("not_found")
    q.check("the bar says that a program is missing", q.word("notice") == int.from_bytes(b"Not ", "little"))
    q.click(130, 420); q.type("umount /bin\n"); time.sleep(0.5)

    q.click(20, BAR + 12); q.point(60, BAR - 100); q.shot("menu")
    q.check("the start menu opens", q.at(150, BAR - 10) == GREY)
    q.click(60, menu(7)); time.sleep(1); q.shot("snake")
    q.check("and starts snake", q.windows() == 2 and q.at(window(3)[0] + 300, window(3)[1] + 31) == (0x55,) * 3)

    q.key("q"); time.sleep(0.5)
    q.key("ctrl-esc"); q.key("up"); q.key("esc"); q.key("ctrl-esc")
    for _ in range(2): q.key("down")
    q.key("ret"); time.sleep(1); q.shot("by_keyboard")
    q.check("Ctrl+Esc, the arrows and Enter start notepad", q.windows() == 2 and q.at(window(4)[0] + 100, window(4)[1] + 100) == WHITE)

def settings(q):
    q.wait_boot()
    q.type("aode\n"); time.sleep(2)
    q.click(*icon(4), 2); time.sleep(1); q.shot("settings")
    x, y = window(2)
    q.check("settings opens", q.windows() == 2 and q.at(x + 5, y + 5) == GREY)
    q.click(x + 16 + 44 + 10, y + 50); time.sleep(1.5); q.shot("navy")
    q.check("a chosen color is on the desktop within a second", q.at(900, 300) == NAVY)
    q.click(x + 60, y + 150); q.type("\b\b\b\b\b\b804020\n"); time.sleep(1.5); q.shot("other")
    q.check("so is a typed one", q.at(900, 300) == (0x80, 0x40, 0x20))
    q.click(x + 24, y + 192); time.sleep(0.5)
    q.click(*close_box(2, 296)); time.sleep(0.5)
    q.click(300, 300); q.say("cat /etc/aode.cfg", "boot=1"); q.check("the color is in the file", "color=804020" in q.screen())

    q.click(20, BAR + 12); q.click(60, menu(3)); time.sleep(2); q.shot("shell")
    q.check("Exit to shell", q.at(900, 300) == (0, 0, 0))
    q.say("echo back", "back")
    q.type("settings.aob\n"); time.sleep(1.5); q.shot("fullscreen")
    q.check("settings works without the desktop", q.at(900, 600) == GREY)
    q.key("ctrl-q"); time.sleep(1)
    q.say("echo again", "again")

def notepad(q):
    q.wait_boot()
    q.type("aode\n"); time.sleep(2)
    q.click(*icon(1), 2); time.sleep(1)
    x, y = window(2)
    q.type("hello\nworld"); time.sleep(0.3); q.shot("typed")
    q.key("ctrl-s"); q.type("note.txt\n"); time.sleep(1); q.shot("saved")
    q.check("the title says which file it is", q.title(1) == "note.txt - Notepad")
    q.click(x + 200, y + 66); q.type("abc"); time.sleep(0.3)            # the end of the first line
    q.click(*close_box(2, 560)); q.shot("question")
    q.key("esc"); time.sleep(0.5); q.shot("cancelled")
    q.check("closing with changes asks, and Esc keeps the window", q.windows() == 2 and q.at(x + 280, y + 200) == WHITE)
    q.click(*close_box(2, 560)); q.key("esc"); time.sleep(0.5)
    q.check("so does closing it again after that", q.windows() == 2)
    q.drag(x + 560, y + 400, x + 400, y + 250); time.sleep(0.5); q.shot("smaller")
    q.check("it draws again in a new size", q.at(x + 200, y + 200) == WHITE and q.at(x + 450, y + 300) != WHITE)
    q.key("ctrl-q"); time.sleep(0.5); q.key("y"); time.sleep(1)
    q.check("Yes saves and closes", q.windows() == 1)
    q.say("cat note.txt", "helloabc")

    q.click(*icon(1), 2); time.sleep(1)
    q.key("ctrl-o"); q.type("/bin/wc.aob\n"); time.sleep(1); q.shot("binary")
    q.key("ret"); q.key("ctrl-o"); q.type("nothing\n"); time.sleep(0.5); q.shot("missing"); q.key("ret")
    q.type("x"); q.key("ctrl-q"); q.key("n"); time.sleep(1)
    q.check("No closes without saving", q.windows() == 1)

    q.click(*icon(1), 2); time.sleep(1)
    x, y = window(4)
    q.type("one two\nthree\n")
    q.drag(x + 4, y + 70, x + 4 + 3 * 8, y + 70); q.shot("selected")
    q.check("a drag selects", q.at(x + 5, y + 63) == NAVY and q.at(x + 4 + 3 * 8 + 5, y + 63) == WHITE)
    q.key("ctrl-c"); q.key("ctrl-a"); q.key("right"); q.key("ctrl-v"); q.key("ctrl-v")      # one two/three/oneone
    for _ in range(3): q.key("shift-left")
    q.key("ctrl-x"); q.key("up"); q.key("ctrl-v"); q.key("shift-up"); q.type("-")           # one tw-ee/one
    q.key("home"); q.key("delete"); q.type("o"); q.key("end"); q.key("delete"); q.key("shift-end"); q.key("delete")      # one tw-ee
    q.key("ctrl-s"); q.type("lXp.txt")
    for _ in range(5): q.key("left")
    q.key("backspace"); q.type("i"); q.key("home"); q.type("c"); q.shot("name"); q.type("\n"); time.sleep(1); q.shot("pasted")
    q.key("ctrl-a"); q.key("ctrl-c"); q.key("ctrl-q"); time.sleep(1)
    q.say("cat clip.txt", "\none tw-ee\nAO-OS")

    q.click(*icon(1), 2); time.sleep(1); q.key("ctrl-v"); time.sleep(0.3); q.shot("other")
    q.check("what was copied outlives the program", q.title(1) == "Notepad" and q.windows() == 2)
    q.click(20, BAR + 12); q.click(60, menu(3)); time.sleep(2); q.shot("exit_asks")
    q.check("Exit to shell waits for unsaved text", q.windows() == 2 and q.at(900, 600) == TEAL)
    q.key("esc"); time.sleep(1.5); q.type("y")
    q.check("and Esc keeps the desktop and the text", q.windows() == 2)
    q.click(20, BAR + 12); q.click(60, menu(3)); q.key("n"); time.sleep(1.5); q.shot("exit")
    q.check("No lets it exit", q.at(900, 600) == (0, 0, 0))

def files(q):
    q.wait_boot()
    q.type("write note.txt first\n"); q.type("aode\n"); time.sleep(2)
    q.click(*icon(0), 2); time.sleep(1)
    x, y = window(2)
    q.key("n"); q.type("my docs\n"); time.sleep(0.5); q.shot("files")
    q.click(x + 60, y + 58 + 10, 2); time.sleep(0.5); q.shot("in_docs")
    q.key("backspace"); time.sleep(0.5)
    row = (["my docs"] + ["note.txt"]).index("note.txt")
    q.click(x + 60, y + 58 + 10 + row * 18, 2); time.sleep(1.5); q.shot("opened")
    q.check("a text file opens in notepad", q.windows() == 3)
    q.type("abc"); q.key("ctrl-s"); time.sleep(0.5); q.key("ctrl-q"); time.sleep(1)
    q.check("which leaves files open", q.windows() == 2)
    q.key("d"); time.sleep(0.3); q.shot("delete"); q.key("esc"); time.sleep(0.3)
    q.click(130, 420); q.say("cat note.txt", "abcfirst")
    q.click(300, BAR + 12); q.key("d"); q.key("y"); time.sleep(1); q.shot("deleted")
    q.click(130, 420); q.say("ls", "my docs")
    q.check("Delete deletes", "note.txt" not in q.screen())
    q.click(300, BAR + 12); q.key("backspace"); time.sleep(0.3); q.shot("root"); q.key("ret"); time.sleep(0.5)     # bin is the first
    for _ in range(3): q.key("pgdn")
    q.key("ret"); time.sleep(0.5); q.shot("text_program"); q.key("ret")      # wc, the last one
    q.check("a program for the terminal is not started", q.windows() == 2)
    row = APPS.index("paint.aob")
    q.click(x + 60, y + 58 + 10 + row * 18, 2); time.sleep(1)
    q.check("a program with a window is", q.windows() == 3)
    q.type("q"); time.sleep(0.5)
    q.key("d"); q.key("y"); time.sleep(0.5); q.shot("protected"); q.key("ret")
    q.key("backspace"); time.sleep(0.3); q.key("pgdn"); q.key("pgdn"); q.key("ret"); time.sleep(0.5); q.key("d"); q.key("y"); time.sleep(0.5); q.shot("folder_deleted")
    q.key("ctrl-q"); time.sleep(0.5)
    q.check("Ctrl+Q closes files", q.windows() == 1)
    q.say("ls", "welcome.txt"); q.check("Delete deletes an empty folder", "docs" not in q.screen())
    q.say("ls /bin", "paint.aob")

def leaving(q):
    q.wait_boot()
    q.type("aode\n"); time.sleep(2)
    q.say("install", "Leave the desktop first: aode exit", 6)
    q.click(*icon(1), 2); time.sleep(1); q.type("x"); time.sleep(0.5)
    q.check("the desktop still reacts", q.windows() == 2)

    q.click(130, 420); q.type("clear\nreboot\n"); time.sleep(2.5); q.key("esc"); time.sleep(1.5); q.shot("reboot")
    q.check("reboot waits for unsaved text", q.at(900, 600) == TEAL and q.windows() == 2)
    q.check("and says so", "A program is still open." in q.screen())
    q.key("ctrl-q"); q.key("n"); time.sleep(1.5); q.shot("closed")
    q.check("the text can still be given up", q.windows() == 1)

    q.click(*icon(1), 2); time.sleep(1); q.type("x"); q.click(20, BAR + 12); q.click(60, menu(2)); time.sleep(1.5); q.key("esc"); time.sleep(1); q.shot("restart_asks")
    q.check("Restart in the menu waits for it too", q.at(900, 600) == TEAL and q.windows() == 2)
    q.key("ctrl-q"); q.key("n"); time.sleep(1.5)
    q.click(130, 420); q.type("edit a.txt\n"); time.sleep(1); q.click(20, BAR + 12); q.click(60, menu(2)); time.sleep(1.5); q.shot("editor")
    q.check("and for the editor in the terminal", q.at(900, 600) == TEAL and q.word("notice") == int.from_bytes(b"The ", "little"))
    q.click(130, 420); q.key("esc"); time.sleep(1); q.shot("editor_left")
    q.type("clear\nreboot\n"); time.sleep(2); q.shot("rebooted")
    q.check("then it reboots", q.at(900, 600) != TEAL)

def memory(q):
    q.wait_boot()
    def free():                                     # a command first: it clears away what has ended
        q.type("echo\n"); time.sleep(0.7)
        return q.word("free_pages")
    def run(command, active):                       # the desktop has the keyboard exactly while it runs
        q.type(command)
        end = time.time() + 10
        while q.word("redirected") != active and time.time() < end: pass
        return q.word("redirected") == active
    before, good = free(), True
    for _ in range(20): good = good and run("aode\n", 1) and run("aode exit\n", 0)
    q.check("the desktop starts and ends 20 times", good)
    after = free()
    q.check("and gives all its memory back (%d pages free, %d before)" % (after, before), after == before)
    q.type("aode\n"); time.sleep(1.5)
    q.click(20, BAR + 12); q.point(60, menu(1)); q.shot("menu"); q.button(1)
    end = time.time() + 10
    while q.p.poll() is None and time.time() < end: time.sleep(0.2)
    q.check("Shut down turns the computer off", q.p.poll() is not None)

def clipboard(q):
    q.wait_boot()
    q.type("write a.txt one-two\n"); q.type("aode\n"); time.sleep(2)
    x, y = window(1)
    q.say("cat a.txt", "\none-two")
    q.drag(x + 1, y + 24, x + 7 * 8, y + 24); q.shot("terminal")
    q.check("a drag in the terminal selects", q.at(x + 60, y + 17) == (0, 0, 0) and q.at(x + 1, y + 17) != (0, 0, 0))
    q.key("ctrl-c"); q.type("clear\n"); q.type("echo "); q.key("ctrl-v"); q.type("-three\n"); time.sleep(0.5)
    q.check("and it is copied and pasted", "\none-two-three" in q.screen())

    q.say("cat a.txt", "\none-two")
    q.drag(x + 13 * 8, y + 8, x + 7 * 8, y + 24); q.key("ctrl-c"); q.type("clear\n")
    q.key("ctrl-v"); time.sleep(1)
    q.check("a pasted command waits for Enter", q.screen().rstrip().endswith("> cat a.txt"))
    q.type("\n"); time.sleep(0.5)
    q.check("which runs it", "\none-two" in q.screen())
    q.type("edit b.txt\n"); time.sleep(0.5); q.key("ctrl-v"); time.sleep(1); q.key("esc"); time.sleep(1)
    q.say("cat b.txt", "\ncat a.txt\none-two")

    q.click(*icon(1), 2); time.sleep(1)
    q.type("0123456789\n")
    for _ in range(6): q.key("ctrl-a"); q.key("ctrl-c"); q.key("right"); q.key("ctrl-v")
    q.key("ctrl-a"); q.key("ctrl-c"); q.key("ctrl-q"); q.key("n"); time.sleep(1)
    q.type("edit c.txt\n"); time.sleep(0.5); q.key("ctrl-v"); time.sleep(4); q.key("esc"); time.sleep(1)
    q.say("wc c.txt", "704")                                    # 64 lines: more than the keys that can wait

    q.say("echo b.txt", "\nb.txt")
    q.drag(x + 1, y + 24, x + 5 * 8, y + 24); q.key("ctrl-c")
    q.click(*icon(1), 2); time.sleep(1); q.key("ctrl-o"); q.key("ctrl-v"); q.key("ret"); time.sleep(0.5); q.shot("field")
    q.check("a text field takes it too", q.title(1) == "b.txt - Notepad")

def typing(q):
    q.wait_boot()
    q.type("mkdir docs\n"); q.type("write docs/inner.txt deep\n"); q.type("write other.txt one\n"); q.type("write otter.txt two\n")
    def left(n):
        for _ in range(n): q.key("left")
    def line(): return q.screen().rstrip().split("\n")[-1]
    q.type("clear\n"); q.type("ech bc"); left(3); q.type("o"); q.key("right"); q.type("a"); q.key("right"); q.key("backspace"); q.type("B\n")
    q.check("Left and Right move in the line", q.wait_for("\naBc", 5))
    q.type("echo two\n"); q.type("clear\n")
    for _ in range(3): q.key("up")
    q.check("Up goes back", line().endswith("> echo aBc"))
    q.key("down"); q.check("and Down forward", line().endswith("> echo two"))
    q.key("down"); q.key("down"); q.check("to an empty line", line().endswith(">"))

    q.type("clear\n"); q.type("cho aXbc"); q.key("home"); q.type("e"); q.key("end"); q.type("d"); left(4); q.key("delete"); q.key("end"); q.key("delete"); q.type("\n")
    q.check("Home, End and Delete work in the line", q.wait_for("\nabcd", 5))

    q.type("edit e.txt\n"); time.sleep(0.5); q.type("one\ntwo\nthree")
    q.key("home"); q.type("- "); q.key("up"); q.key("up"); q.key("end"); q.key("shift-1"); q.key("down"); q.key("home"); q.key("delete"); q.key("esc"); time.sleep(1)
    q.say("cat e.txt", "\none!\nwo\n- three")
    q.type("edit long.txt\n"); time.sleep(0.5); q.type("a\n" * 60 + "last")
    for _ in range(3): q.key("pgup")
    q.type("top"); time.sleep(0.5); q.shot("edit"); q.key("pgdn"); q.key("pgdn"); q.key("end"); q.type("bottom"); q.key("esc"); time.sleep(1)
    q.say("cat long.txt", "lastbottom"); q.say("head long.txt 1", "atop")

    q.type("cat oth\t"); q.check("Tab completes a file", line().endswith("> cat other.txt")); q.type("\n")
    q.check("which opens", q.wait_for("\none", 5))
    q.type("cat DO\t"); q.type("i\t"); q.check("and in a folder, in any case", line().endswith("> cat docs/inner.txt")); q.type("\n")
    q.check("which opens too", q.wait_for("\ndeep", 5))
    q.type("pwd\n"); q.check("the folder is the same after it", q.wait_for("\n/user\n", 5))
    q.type("clear\n"); q.type("cat o\t"); q.check("Tab stops where names differ", line().endswith("> cat ot"))
    q.type("\t"); time.sleep(0.5); seen = q.screen()
    q.check("and then shows them", "other.txt" in seen and "otter.txt" in seen and line().endswith("> cat ot"))
    q.type("t\t\n"); q.check("one more letter is enough", q.wait_for("\ntwo", 5))
    q.type("nslo\t"); q.check("it completes a command", line().endswith("> nslookup"))
    for _ in range(9): q.key("backspace")
    q.type("echo hi | note\t"); q.check("and a program after a pipe", line().endswith("| notepad.aob"))
    for _ in range(25): q.key("backspace")
    q.type("cd do\t\n"); q.check("a folder's name can be used with its /", q.wait_for("AO-OS:/user/docs", 5))
    q.type("cd\n"); q.type("aode\n"); time.sleep(2)

    q.type("clear\n"); q.type("echo " + "0123456789" * 8); left(75); q.type("-"); q.key("backspace"); q.type("+"); q.shot("wrapped")
    q.type("\n"); time.sleep(0.5)
    text = q.screen().replace("\n", "")
    q.check("a line longer than the window can be edited", text.count("01234+56789" + "0123456789" * 7) == 2 and "clear" not in text)

def size(app): return str(os.path.getsize(os.path.join(ROOT, "build", "apps", app + ".aob")))

def two_terminals(q):
    """The desktop with a second terminal, and what goes to another one, to the first and to the second."""
    q.wait_boot()
    q.type("mkdir docs\n"); q.type("mkdir gone\n"); q.type("aode\n"); time.sleep(2)
    def new(): q.click(20, BAR + 12); q.click(60, menu(4)); time.sleep(0.5)
    new()
    return new, lambda: q.click(130, 420), lambda: q.click(780, 460)        # the last: what the first one does not cover

def terminals(q):
    new, first, second = two_terminals(q); q.shot("two")
    x, y = window(2)
    q.check("the menu opens another terminal", q.windows() == 2 and q.title(1) == "Terminal 2" and q.at(x + 300, y + 200) == (0, 0, 0))
    q.type("cd docs\n"); q.type("write a.txt one-two\n"); time.sleep(0.5)
    first(); q.say("pwd", "\n/user\n"); q.say("cat docs/a.txt", "\none-two")
    q.check("each has its own text", "write" not in q.screen())
    q.type("rm docs/a.txt\n"); second(); q.key("up"); q.key("ret"); time.sleep(0.5)
    first(); q.say("cat docs/a.txt", "\none-two"); q.check("and its own history", q.windows() == 2)

    second(); q.type("clear\n"); q.type("cat a.txt\n"); time.sleep(0.5)
    q.drag(x + 1, y + 24, x + 7 * 8, y + 24); q.shot("selected"); q.key("ctrl-c")
    first(); q.type("clear\n"); q.type("echo "); q.key("ctrl-v"); time.sleep(0.5); q.type("-three\n"); time.sleep(0.5)
    q.check("text goes from one to the other", "\none-two-three" in q.screen())

    q.type("edit y.txt\n"); time.sleep(0.5); q.type("abc")
    second(); q.type("edit x.txt\n"); time.sleep(0.5); q.type("one"); first(); q.type("def"); second(); q.type("two"); q.shot("editors"); q.key("esc")
    first(); q.key("esc"); time.sleep(1)
    q.say("cat y.txt", "\nabcdef"); q.say("cat docs/x.txt", "\nonetwo")

    second(); q.type("fm\n"); time.sleep(1); q.shot("programs")
    first(); q.say("ps", "RUNNING"); q.check("a program runs in one beside the shell of the other", " fm" in q.screen())
    q.type("fm.aob\n"); time.sleep(1); q.shot("both"); second(); q.key("ctrl-c"); time.sleep(0.5); q.type("write c.txt back\n"); time.sleep(0.5); q.shot("one")
    first(); q.key("ctrl-c"); time.sleep(0.5); q.say("cat docs/c.txt", "\nback")
    q.say("ps", "RUNNING"); q.check("Ctrl+C ends only the one in front", " fm" not in q.screen())

def closing(q):
    """Files copied by two terminals at once, and what happens when one of them goes away."""
    new, first, second = two_terminals(q)
    second(); q.type("cd docs\n"); first()
    q.type("cp /bin/paint.aob p1\n"); second(); q.type("cp /bin/snake.aob s1\n"); q.type("tree\n"); first(); q.type("cp /bin/notepad.aob n1\n"); second(); q.type("cp /bin/wc.aob w1\n"); time.sleep(2)
    first(); q.say("wc p1", size("paint")); q.say("wc docs/s1", size("snake")); q.say("wc n1", size("notepad")); q.say("wc docs/w1", size("wc"))

    second(); q.type("cd /user/gone\n"); time.sleep(0.5)
    first(); q.type("rmdir gone\n"); second(); q.type("write lost.txt x\n"); time.sleep(0.5); q.shot("gone")
    first(); q.say("ls", "docs"); q.check("nothing is written elsewhere when the folder is gone", "lost.txt" not in q.screen())

    before = q.word("free_pages")
    for _ in range(3): new(); q.key("alt-f4"); time.sleep(0.5)
    q.check("a closed one gives its memory back", q.windows() == 2 and q.word("free_pages") == before)
    second(); q.type("fm.aob\n"); time.sleep(1)
    q.click(*close_box(2, 640)); time.sleep(1); q.shot("closed")
    q.check("closing one ends its program too", q.windows() == 1)

    first(); q.type("edit y.txt\n"); time.sleep(0.5); q.click(20, BAR + 12); q.click(60, menu(6)); time.sleep(1.5); q.shot("fm")
    q.check("a text program gets a new terminal when the first is busy", q.windows() == 2 and q.title(1) == "Terminal 2")
    q.key("ctrl-c"); time.sleep(0.5); q.type("reboot\n"); time.sleep(1.5)
    q.check("reboot there waits for the editor in the first", q.windows() == 2 and q.word("redirected") == 1)
    q.key("esc"); time.sleep(0.5)
    q.click(300, BAR + 12); q.type("aode exit\n"); time.sleep(2); q.shot("left")
    q.check("and the desktop can be left from there", q.word("redirected") == 0)
    q.say("echo alone", "\nalone")
    q.type("aode\n"); time.sleep(2); new(); q.type("reboot\n"); time.sleep(3); q.shot("rebooted")
    q.check("reboot works from there", q.w != 1024)              # the boot menu is in text mode

def cyrillic(q):
    word, page = "\u0437\u0434\u0440\u0430\u0432\u0435\u0439", "\u0441\u0442\u0440\u0430\u043d\u0438\u0446\u0430"
    q.wait_boot()
    q.say("cat /odd.txt", "\n" + word + "  ?")                      # what the page does not have is a ?
    q.type("clear\n"); q.type("echo "); q.key("alt-shift"); q.type("zdrawej"); q.key("alt-shift"); q.type(" abc\n"); time.sleep(0.5); q.shot("shell")
    q.check("Alt+Shift changes the letters", "\n" + word + " abc" in q.screen())
    q.type("keyb bg\n"); q.type("write "); q.type("PISMO.txt"); q.type(" strANica\n"); time.sleep(0.5); q.type("clear\n")
    q.check("commands need the English letters", "\u0446\u043b\u0435\u0430\u0440" in q.screen())
    q.key("alt-shift"); q.type("write a.txt "); q.key("alt-shift"); q.type("stranica\n"); q.key("alt-shift")
    q.type("write "); q.key("alt-shift"); q.type("PISMO"); q.key("alt-shift"); q.type(".txt one\n"); time.sleep(1)
    q.type("clear\n"); q.type("cat "); q.key("alt-shift"); q.type("pis\t"); q.key("alt-shift"); time.sleep(0.5)
    q.check("a file's name can be Cyrillic, and Tab completes it", "cat \u041f\u0418\u0421\u041c\u041e.txt" in q.screen())
    q.type("\n"); q.check("it opens", q.wait_for("\none", 5)); q.say("cat a.txt", "\n" + page)

    q.type("aode\n"); time.sleep(2)
    q.click(*icon(1), 2); time.sleep(1)
    q.key("ctrl-o"); q.type("/utf8.txt\n"); time.sleep(0.5)
    q.click(1024 - 56 - 28 + 4, BAR + 12); q.click(300, 200); q.key("pgup"); q.type("Bylgariq "); time.sleep(0.5); q.shot("notepad")
    q.key("ctrl-s"); time.sleep(1); q.key("ctrl-q"); time.sleep(1)
    q.check("the bar's button changes the letters, and Ctrl+Q works with them", q.windows() == 1 and q.word("bulgarian") == 1)
    q.key("alt-shift"); q.say("cat /utf8.txt", "\u0411\u044a\u043b\u0433\u0430\u0440\u0438\u044f")
    data = open(q.disk, "rb").read()
    q.check("a UTF-8 file stays UTF-8", "\u0411\u044a\u043b\u0433\u0430\u0440\u0438\u044f".encode() in data)
    q.check("a new file has one byte for a letter", page.encode("cp1251") in data)
    q.check("a name is on the disk in Unicode", "\u041f\u0418\u0421\u041c\u041e".encode("utf-16-le")[:10] in data)

def folders(q):
    """A disk with nothing but a file on it gets the system's folders at the first start."""
    q.wait_boot()
    q.say("cat welcome.txt", "This folder is yours")
    q.say("ls /", "[DIR] user"); seen = q.screen()
    q.check("all folders are there", all("[DIR] " + f in seen for f in ("bin", "dev", "etc", "proc", "tmp")) and "MINE.TXT" in seen)
    q.say("ls /bin", "wc.aob"); q.say("cat /etc/version", "programs ")
    q.type("write a.txt one\n"); q.say("cat a.txt | sort", "\none"); q.say("cat a.txt | wc", "3")      # no .aob, from /bin
    q.say("which paint", "/bin/paint.aob"); q.say("nonsense", "Unknown command")
    q.type("cd /tmp\n"); q.type("cp /bin/wc.aob mine.aob\n"); time.sleep(0.5); q.say("cat /user/a.txt | mine", "3")
    q.say("ls", "mine.aob"); q.type("cd\n")
    q.type("cd /dev\n"); q.say("ls", "random"); q.type("cd ../proc/net\n"); q.say("ls", "arp"); q.say("cat ../processes", "kernel"); q.say("cat arp", "\n"); q.type("cd\n")
    for command in ("rm /bin/paint.aob", "rm /BIN/PAINT.AOB", "rmdir /user", "write /etc/version x", "mv /bin/wc.aob w", "cp a.txt /bin/wc.aob"):
        q.say(command, "belongs to the system")
    q.say("rmdir /tmp", "belongs to the system")
    q.type("cp /bin/wc.aob /bin/count.aob\n"); time.sleep(0.5); q.say("cat a.txt | count", "3")
    q.say("rm /bin/count.aob", "File removed")
    q.say("cat /dev/random | wc", "AO-OS")
    q.type("reboot\n"); time.sleep(3); q.wait_boot()
    q.say("cat a.txt", "\none"); q.say("ls /bin", "wc.aob")
    q.say("ls /tmp", "No files found")
    q.type("mount root /all\n"); q.type("write /all/etc/version old\n"); q.type("rm /all/bin/paint.aob\n"); q.type("write /all/bin/wc.aob bad\n"); time.sleep(0.5)
    q.say("ls /bin", "wc.aob (3 bytes)"); q.type("reboot\n"); time.sleep(3); q.wait_boot()
    q.say("ls /bin", "paint.aob"); q.check("another version's programs are renewed", "wc.aob (3 bytes)" not in q.screen())
    q.say("cat a.txt", "\none")

class Site(http.server.BaseHTTPRequestHandler):
    """What the browser is shown: links of every kind, forms, a redirect, a page in chunks, a long one and one that is cut off."""
    protocol_version = "HTTP/1.1"
    asked = []
    pages = {
        "/": b"<title>Start</title><h1>Hello</h1><p><a href='sub/next.html?a=1&amp;b=2'>next</a> <b>bold</b> <a href=/old>old</a> <a href='/long#there'>long</a>"
             b" <a href=/cut>cut</a> <a href=/file>file</a> <a href=/none>none</a> <a href='mailto:x'>mail</a><script>document.title='bad'</script>",
        "/sub/next.html?a=1&b=2": "<title>\u0421\u0442\u0440\u0430\u043d\u0438\u0446\u0430</title><p><a href='../'>up</a>".encode(),
        "/form": b"<title>Form</title><form action=/find><input name=q><input type=checkbox name=c><select name=s><option>one<option>two</select>"
                 b"<input type=submit value=Find></form><form action=/form method=post><input type=password name=p><button name=b value=1>Go</button></form>",
        "/new": b"<title>Moved here</title>x", "/cut": b"<title>Cut</title>x",
        "/long": b"<title>Long</title>" + b"<p>line" * 500 + b"<h2 id=there>There</h2>" + b"<p>line" * 500, "/file": b"\0\1\2",
    }
    def login(self):
        """A page for who has logged in; the address says it all, so that it can be a link."""
        said = self.headers["Cookie"]
        self.asked.append((self.path, said))
        body = b"<title>Welcome</title><a href=/login/out>out</a>" if said == "theme=dark; sid=a1b2" else \
               b"<title>Log in</title><form action=/login method=post><input name=u><input type=password name=p><input type=submit></form>"
        self.send_response(303 if self.command == "POST" or self.path == "/login/out" else 200)
        if self.command == "POST":
            self.asked.append((self.rfile.read(int(self.headers["Content-Length"])), self.headers["Origin"]))
            self.send_header("Set-Cookie", "sid=a1b2; Path=/; HttpOnly; SameSite=Lax"); self.send_header("Set-Cookie", "theme=dark; path=/login")
        if self.path == "/login/out": self.send_header("Set-Cookie", "sid=; Path=/; Expires=Thu, 01 Jan 1970 00:00:00 GMT")
        self.send_header("Location", "/login"); self.send_header("Content-Length", str(len(body))); self.send_header("Connection", "close"); self.end_headers()
        self.wfile.write(body); self.close_connection = True
    def do_POST(self):
        if self.path == "/login": return self.login()
        self.asked.append((self.path, self.headers["Content-Type"], self.rfile.read(int(self.headers["Content-Length"]))))
        self.send_response(303 if len(self.asked) % 2 else 200)       # a redirect the second time
        self.send_header("Location", "/new"); self.send_header("Content-Length", "21"); self.send_header("Connection", "close"); self.end_headers()
        self.wfile.write(b"<title>Thanks</title>"); self.close_connection = True
    def do_GET(self):
        if self.path.startswith("/login"): return self.login()
        self.asked.append((self.path, self.headers["Host"]))
        body = self.pages.get(self.path, b"<title>404</title>no")
        self.send_response(302 if self.path == "/old" else 200 if self.path in self.pages else 404)
        if self.path == "/old": self.send_header("Location", "/new")
        self.send_header("Content-Type", "image/png" if self.path == "/file" else "text/html; charset=utf-8")
        self.send_header("Connection", "close")
        if self.path == "/long": self.send_header("Transfer-Encoding", "chunked")
        else: self.send_header("Content-Length", str(len(body) + 1000 * (self.path == "/cut")))
        self.end_headers()
        if self.path == "/long":
            for i in range(0, len(body), 700): self.wfile.write(b"%x\r\n%s\r\n" % (len(body[i:i + 700]), body[i:i + 700]))
            body = b"0\r\n\r\n"
        self.wfile.write(body)
        self.close_connection = True
    def log_message(self, *a): pass

def browser(q):
    site = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Site)
    threading.Thread(target=site.serve_forever, daemon=True).start()
    home = "10.0.2.2:%d" % site.server_port
    def titled(name, seconds=15):
        end = time.time() + seconds
        while time.time() < end and q.title(1) != name: time.sleep(0.3)
        return q.title(1) == name
    def follow(n):                                          # the n-th link, from the top of the page
        q.key("home"); [q.key("tab") for _ in range(n)]; q.key("ret")
    q.wait_boot()
    q.type("aode\n"); time.sleep(2)
    q.click(*icon(5), 2); time.sleep(1); q.shot("empty")
    q.check("its icon opens the browser", q.windows() == 2 and q.title(1) == "Browser")
    q.type("http://" + home + "\n")
    q.check("it shows a page", titled("Start")); q.shot("start")
    x, y = window(2)
    q.check("with links", any(q.at(x + 6 + i, y + 36 + 6 + 32 + 15) == (0, 0, 0xE0) for i in range(8)))
    follow(1); q.check("Tab and Enter follow a link", titled("\u0421\u0442\u0440\u0430\u043d\u0438\u0446\u0430"))
    follow(1); q.check("up from its folder", titled("Start"))
    q.check("the server was asked properly", Site.asked == [("/", home), ("/sub/next.html?a=1&b=2", home), ("/", home)])
    q.key("backspace"); q.key("backspace"); q.check("Backspace goes back", titled("Start"))
    q.click(x + 6 + 8 * 11 - 4 + 8, y + 36 + 6 + 32 + 8); q.check("a click follows a redirect", titled("Moved here"))
    q.key("backspace"); titled("Start"); follow(3); q.check("a page in chunks", titled("Long")); q.point(5, 5); q.shot("there")
    q.check("at the place the link names", any(q.at(x + 6 + i, y + 36 + 6 + j) == (0x80, 0, 0) for i in range(8) for j in range(16)))
    q.key("backspace"); titled("Start"); follow(4); q.check("what came of a page that was cut off", titled("Cut"))
    q.key("backspace"); titled("Start"); follow(5); q.check("a picture is not a page", titled("Browser"))
    q.key("backspace"); titled("Start"); follow(6); q.check("a page that is not there", titled("404"))
    q.key("backspace"); titled("Start"); n = len(Site.asked); follow(7); time.sleep(1)
    q.check("a mail address is not opened", q.title(1) == "Start" and len(Site.asked) == n)
    q.key("ctrl-l"); q.type("http://" + home + "/form\n"); titled("Form"); del Site.asked[:]
    q.key("tab"); q.type("a bc\b+"); q.key("tab"); q.type(" "); q.key("tab"); q.type("t"); q.point(5, 5); q.shot("form"); q.key("tab"); q.key("ret")
    q.check("a form is filled in and sent", titled("404") and Site.asked == [("/find?q=a+b%2B&c=on&s=two", home)])
    q.key("backspace"); titled("Form"); del Site.asked[:]
    [q.key("tab") for _ in range(5)]; q.type("x&y\n")
    form = ("/form", "application/x-www-form-urlencoded", b"p=x%26y&b=1")
    q.check("Enter sends one with POST, and a redirect is followed", titled("Moved here") and Site.asked == [form, ("/new", home)])
    q.key("ctrl-r"); time.sleep(1); q.check("loading that page again sends nothing", Site.asked[2:] == [("/new", home)])
    q.key("backspace"); titled("Form"); Site.asked[:] = [0]
    [q.key("tab") for _ in range(5)]; q.type("x&y\n"); q.check("the answer to it", titled("Thanks") and Site.asked == [0, form])
    q.key("ctrl-r"); time.sleep(1); q.check("it is not sent again without asking", len(Site.asked) == 2); q.type("n")
    q.key("backspace"); q.check("back to the form", titled("Form"))
    q.key("ctrl-l"); q.type("http://" + home + "/login\n"); titled("Log in"); del Site.asked[:]
    q.key("tab"); q.type("me"); q.key("tab"); q.type("pw\n"); q.check("logging in works", titled("Welcome"))
    q.check("with the cookies the server gave", Site.asked == [("/login", None), (b"u=me&p=pw", "http://" + home), ("/login", "theme=dark; sid=a1b2")] or print(Site.asked))
    q.key("ctrl-r"); time.sleep(1); q.check("and lasts", titled("Welcome") and len(Site.asked) == 4)
    follow(1); q.check("until one logs out", titled("Log in") and Site.asked[-1] == ("/login", "theme=dark"))
    q.key("ctrl-l"); q.type("http://10.0.2.2:1/\n"); q.check("a server that is not there", titled("Not found", 40))
    q.key("ctrl-q"); time.sleep(1); q.check("Ctrl+Q ends it", q.windows() == 1)
    site.shutdown()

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

APPS = sorted(f.split(".")[0] + ".aob" for kind in ("terminal", "window") for f in os.listdir(os.path.join(ROOT, "apps", kind)) if not f.endswith(".h"))
PARTS = [desktop, settings, notepad, files, leaving, memory, clipboard, typing, terminals, closing, cyrillic, folders, browser, install]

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
        qemu_files.make_disk(empty, {"ODD     TXT": text, "UTF8    TXT": text[:15]})
    q = Desktop(empty if part is not browser else ["-drive", "file=%s,format=raw,index=0,media=disk" % os.path.join(here, "ao-os.iso"),
                                                     "-netdev", "user,id=n", "-device", "ne2k_pci,netdev=n"])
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
    children = [(p.__name__, subprocess.Popen([sys.executable, os.path.abspath(script), p.__name__],
                                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT)) for p in parts]
    bad = 0
    for name, child in children:
        print("== " + name); print(child.communicate()[0].decode(errors="replace"), end="")
        bad += child.returncode != 0
    return 1 if bad else 0

if __name__ == "__main__":
    sys.exit(main(PARTS, run, __file__))
