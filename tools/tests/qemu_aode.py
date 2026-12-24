#!/usr/bin/env python3
"""Uses the desktop inside AO OS under QEMU with the mouse and the keyboard, and checks the screen.

Needs what qemu_files.py needs. The parts run at the same time, each on its own copy of the image; the
pictures they take go to build/qemu-aode/<part>/.
Usage: python tools/tests/qemu_aode.py [desktop|settings|notepad|clipboard|tools|pictures|edges|folders|keys|games|lists|sheet|weather|busy|files|browser|bar|bulgarian|leaving|memory|install]
"""
import concurrent.futures, http.server, os, re, shutil, socket, struct, subprocess, sys, threading, time
import qemu_files
from qemu_files import Qemu, ROOT, SYMS

qemu_files.KEYS.update({'=': 'equal', '_': 'shift-minus', '*': 'shift-8', '\b': 'backspace', '\x1b': 'esc', '[': 'bracket_left', '!': 'shift-1', ',': 'comma', 'Z': 'shift-z', 'O': 'shift-o', 'N': 'shift-n', 'E': 'shift-e', ':': 'shift-semicolon', ';': 'semicolon', '(': 'shift-9', ')': 'shift-0', '+': 'shift-equal', '\t': 'tab'})
HERE, OUT = ROOT, os.path.join(ROOT, "build", "qemu-aode")

BLUE, GREY, WHITE = (0x2F, 0x6F, 0xE0), (0xF0, 0xF2, 0xF7), (255,) * 3
BAR = 768 - 40

class Desktop(Qemu):
    failed = 0
    greeted = False
    def cmd(self, c, wait=0):
        """As in Qemu, but done when the monitor shows its prompt again, not after a fixed time."""
        if not self.greeted: time.sleep(0.5)            # the greeting has a prompt of its own
        self.greeted = True
        self.s.settimeout(0.001)
        try:
            while self.s.recv(65536): pass
        except OSError: pass
        self.s.settimeout(5)
        self.s.sendall((c + "\n").encode())
        out = b""
        while not out.endswith(b"(qemu) "):
            more = self.s.recv(65536)
            if not more: break                          # it quit
            out += more
        time.sleep(wait)
        return out.decode(errors="ignore")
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
        self.cmd("sendkey %s 20" % name, 0.08)
    def shot(self, name):
        path = os.path.join(self.dir, name + ".ppm")
        self.cmd("screendump " + path)
        data = open(path, "rb").read()
        head = re.match(rb"P6\s+(\d+)\s+(\d+)\s+255\s", data)
        self.w, self.pixels = int(head.group(1)), data[head.end():]
    def at(self, x, y):
        o = (y * self.w + x) * 3
        return tuple(self.pixels[o:o + 3])
    def wall(self, x, y):
        """Is this the wallpaper in its first color? Blue to pink: never grey, and with little green."""
        seen = self.at(x, y)                    # nothing, if the screen is smaller now
        return len(seen) == 3 and max(seen) - min(seen) > 25 and seen[1] <= min(seen) + 12 and seen != BLUE
    def bar(self):
        """Is the bar there? It is nearly black, and in the middle no window has a button yet."""
        return max(self.at(700, BAR + 4)) < 90
    def check(self, what, good):
        print(("ok   " if good else "FAIL ") + what, flush=True)
        self.failed += not good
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
                if "AO-OS:/>" in self.screen(): break
            except Exception: pass
        time.sleep(1)
        self.type("echo warmup\n"); time.sleep(1); self.type("\n"); time.sleep(0.5)     # the first keys may get lost

def window(n):
    """The corner of the inside of the n-th window opened since the desktop started."""
    return 124 + 28 * ((n - 1) % 8), 40 + 28 * ((n - 1) % 8)

def icon(n): return (56, 28 + 65 * n) if n < 11 else (968, 28 + 65 * (n - 11))         # files, notepad, paint, snake, settings, browser, calculator, tasks, clock, mines, blocks | todo, planner, sheet, weather

def close_box(n, w): return window(n)[0] + w - 11, window(n)[1] - 11

def desktop(q):
    q.wait_boot()
    q.type("aode\n"); time.sleep(2)
    q.point(700, 600); q.shot("start")
    q.check("wallpaper, taskbar and the terminal's window", q.wall(900, 300) and q.bar() and q.windows() == 1)
    q.click(*icon(2)); q.shot("selected")
    q.check("one click selects", q.at(37, 12 + 130 + 51) == BLUE and q.windows() == 1)
    q.click(*icon(2), 2); time.sleep(1); q.shot("paint")
    q.check("a double click starts paint in a window", q.windows() == 2 and q.at(window(2)[0] + 100, window(2)[1] + 100) == (0x10, 0x18, 0x20))
    x, y = window(2)
    q.drag(x + 100, y + 100, x + 160, y + 100); q.shot("painted")
    q.check("paint paints", q.at(x + 100, y + 100) == WHITE)
    q.point(x + 100, y + 200); q.button(1); q.cmd("mouse_move 120 40", 0.3); q.button(0); time.sleep(0.4); q.shot("line")
    q.check("a fast move is a line, not dots", all(q.at(x + 100 + 3 * i, y + 200 + i) == WHITE for i in range(38)))     # the pointer is on its end
    q.click(450, BAR + 12); q.point(900, 600); q.shot("minimized")
    q.check("its button on the bar minimizes it", q.windows() == 2 and q.wall(x + 640, y + 480))
    q.click(450, BAR + 12); q.point(900, 600); q.shot("restored")
    q.check("and brings it back", q.at(x + 100, y + 100) == WHITE)
    q.click(*close_box(2, 640)); time.sleep(0.5); q.key("n"); time.sleep(1)
    q.check("its close button ends it", q.windows() == 1)

    q.click(20, BAR + 12); q.point(60, BAR - 100); q.shot("menu")
    q.check("the start menu opens", max(q.at(200, BAR - 8)) < 70)
    windows = sorted(re.search(r"^WINDOW_APPS = (.*)", open(os.path.join(HERE, "Makefile")).read(), re.M).group(1).split())
    order = windows + [a[:-4] for a in APPS if a[:-4] not in windows] + ["Shut down", "Restart", "Exit"]
    q.click(60, BAR - 10 - (len(order) - order.index("snake")) * 26 + 13); time.sleep(1); q.shot("snake")
    q.check("and starts snake", q.windows() == 2 and q.at(window(3)[0] + 300, window(3)[1] + 31) == (0x55,) * 3)
    q.key("up"); time.sleep(5); q.shot("snake_over")                # it runs into the wall above
    x, y = window(3)
    red = lambda: any(q.at(x + 104 + i, y + 16) == (0xFF, 0x55, 0x55) for i in range(200))
    over = red(); q.key("ret"); time.sleep(0.5); q.shot("snake_again")
    q.check("the arrows steer it, and Enter plays again", over and not red() and q.windows() == 2)

def settings(q):
    q.wait_boot()
    q.type("aode\n"); time.sleep(2)
    q.click(*icon(4), 2); time.sleep(1); q.shot("settings")
    x, y = window(2)
    q.check("settings opens", q.windows() == 2 and q.at(x + 5, y + 5) == GREY)
    before = q.at(900, 300)
    q.click(x + 16 + 44 + 10, y + 50); time.sleep(1.5); q.shot("navy")
    q.check("a chosen color is on the desktop within a second", q.at(900, 300) != before and q.at(900, 300)[2] > 2 * q.at(900, 300)[1])
    q.click(x + 60, y + 150); q.type("\b\b\b\b\b\b804020\n"); time.sleep(1.5); q.shot("other")
    q.check("so is a typed one", q.at(900, 300)[0] > q.at(900, 300)[2] + 20)
    q.click(x + 24, y + 192); time.sleep(0.5)
    q.click(*icon(1), 2); time.sleep(1); q.type("dark"); q.click(x + 18, y + 220); time.sleep(1.8); q.shot("dark"); a, b = window(3)
    q.check("dark windows, also those that are open", q.at(x + 5, y + 5) == (0x23, 0x28, 0x38) and q.at(a + 300, b + 200) == (0x17, 0x1A, 0x24))
    q.click(x + 18, y + 220); time.sleep(1.8); q.shot("light"); q.check("and light again", q.at(x + 5, y + 5) == GREY and q.at(a + 300, b + 200) == WHITE)
    q.click(a + 300, b + 200); q.key("ctrl-q"); q.key("n"); time.sleep(0.7)
    q.click(*close_box(2, 296)); time.sleep(0.5)
    q.click(300, 300); q.say("cat /aode.cfg", "boot=1"); q.check("the color is in the file", "color=804020" in q.screen())

    q.click(20, BAR + 12); q.click(60, BAR - 12); time.sleep(2); q.shot("shell")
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
    q.click(x + 200, y + 66); q.type("abc"); time.sleep(0.3)            # the end of the first line
    q.click(*close_box(2, 560)); q.shot("question")
    q.key("esc"); time.sleep(0.5); q.shot("cancelled")
    q.check("closing with changes asks, and Esc keeps the window", q.windows() == 2 and q.at(x + 280, y + 200) == WHITE)
    q.click(*close_box(2, 560)); q.key("esc"); time.sleep(0.5)
    q.check("so does closing it again after that", q.windows() == 2)
    q.drag(x + 560, y + 400, x + 400, y + 250); time.sleep(0.5); q.shot("smaller")
    q.check("it draws again in a new size", q.at(x + 200, y + 200) == WHITE and q.at(x + 450, y + 300) != WHITE)
    q.click(x + 400 - 29, y - 11); q.shot("maximized")
    q.check("it fills the desktop", q.at(1015, 600) == WHITE and q.at(300, BAR - 8) == WHITE and q.bar())
    q.click(300, 12, 2); q.shot("back")
    q.check("a double click on the title takes it back", q.wall(900, 600) and q.at(x + 200, y + 200) == WHITE)
    q.click(300, y - 11, 2); q.drag(500, 12, 600, 300); q.shot("pulled")
    q.check("so does pulling the title", q.wall(900, 600) and q.at(600, 420) == WHITE)
    q.key("ctrl-q"); time.sleep(0.5); q.key("y"); time.sleep(1)
    q.check("Yes saves and closes", q.windows() == 1)
    q.say("cat /note.txt", "helloabc")

    q.click(*icon(1), 2); time.sleep(1)
    q.key("ctrl-o"); q.type("wc.aob\n"); time.sleep(1); q.shot("binary")
    q.key("ret"); q.key("ctrl-o"); q.type("nothing\n"); time.sleep(0.5); q.shot("missing"); q.key("ret")
    q.type("x"); q.key("ctrl-q"); q.key("n"); time.sleep(1)
    q.check("No closes without saving", q.windows() == 1)

    q.click(*icon(1), 2); time.sleep(1); q.type("x")
    q.click(20, BAR + 12); q.click(60, BAR - 12); time.sleep(2); q.shot("exit_asks")
    q.check("Exit to shell waits for unsaved text", q.windows() == 2 and q.wall(900, 600))
    q.key("esc"); time.sleep(1.5); q.type("y")
    q.check("and Esc keeps the desktop and the text", q.windows() == 2)
    q.click(20, BAR + 12); q.click(60, BAR - 12); q.key("n"); time.sleep(1.5); q.shot("exit")
    q.check("No lets it exit", q.at(900, 600) == (0, 0, 0))

def clipboard(q):
    q.wait_boot()
    q.type("aode\n"); time.sleep(2)
    q.click(*icon(1), 2); time.sleep(1)
    x, y = window(2)
    q.type("one two three")
    for _ in range(5): q.key("shift-left")
    time.sleep(0.3); q.shot("selected")
    q.check("Shift and an arrow select", q.at(x + 4 + 8 * 8 + 3, y + 63) == BLUE and q.at(x + 4 + 7 * 8 + 3, y + 63) == WHITE)
    q.key("ctrl-x"); q.key("home"); q.key("ctrl-v"); q.type(" "); q.key("end"); q.key("shift-home"); q.key("ctrl-c"); q.key("end"); q.type("\n"); q.key("ctrl-v")
    q.key("home"); q.key("delete"); q.key("delete")                 # "three one two ", "ree one two "
    q.drag(x + 5, y + 58 + 5, x + 4 + 5 * 8, y + 58 + 5); q.shot("dragged"); q.type("3"); time.sleep(0.2)
    q.key("ctrl-s"); q.type("a.txt\n"); time.sleep(0.8)
    q.click(300, 480); q.say("cat a.txt", "3 one two"); q.check("cut, paste, Home, End and Delete", "ree one two" in q.screen())
    q.click(450, BAR + 12); q.key("ctrl-z"); q.key("ctrl-z"); q.key("ctrl-z"); q.key("ctrl-f"); q.type("ONE\n"); q.key("ctrl-g"); time.sleep(0.3); q.shot("found")
    q.check("find goes to the next one, and from the end to the start", q.at(x + 4 + 6 * 8 + 3, y + 63) == BLUE)
    q.type("1"); q.key("ctrl-s"); time.sleep(0.8); q.key("ctrl-a"); q.key("ctrl-c")
    q.click(300, 480); q.say("cat a.txt", "three one two"); q.check("undo takes back three changes", "three 1 two" in q.screen())
    q.type("echo "); q.key("ctrl-v"); q.type("\n"); time.sleep(0.8); q.shot("terminal")
    q.check("Ctrl+V in the terminal types the first line", q.screen().count("three 1 two") == 3 and "Unknown" not in q.screen())
    q.type("echo up\n"); q.type("clear\n"); q.key("shift-up"); q.key("shift-up"); q.key("ret"); time.sleep(0.5)
    q.check("Shift changes nothing for the terminal's arrows", "\nup" in q.screen())
    q.click(*icon(5), 2); time.sleep(1.5); q.key("ctrl-l"); q.key("ctrl-v"); time.sleep(0.3); q.shot("address")
    q.key("esc"); q.key("ctrl-c"); q.key("ctrl-q"); time.sleep(0.7)
    q.type("echo "); q.key("ctrl-v"); q.type("\n"); time.sleep(0.5)
    q.check("the browser copies its address", "about:home" in q.screen())

def tools(q):
    q.wait_boot()
    q.type("aode\n"); time.sleep(2)
    q.click(*icon(6), 2); time.sleep(1)
    x, y = window(2)
    q.type("12.5*4\n")
    for i, k in enumerate("/8"): q.click(x + 6 + 63 * (3 if k == "/" else 1) + 20, y + 104 + 6 + 43 * 1 + 15)
    q.click(x + 100, y + 104 + 6 + 43 * 5 + 15); time.sleep(0.3); q.key("ctrl-c"); q.type("1/0\n"); time.sleep(0.3); q.shot("calculator")
    q.click(300, 480); q.type("echo "); q.key("ctrl-v"); q.type("\n"); time.sleep(0.5)
    q.check("keys and buttons work out 12.5*4/8, and it can be copied", "\n6.25" in q.screen())
    q.click(*icon(7), 2); time.sleep(3.5); q.shot("tasks")
    x, y = window(3)
    q.check("tasks opens", q.windows() == 3)
    q.key("pgdn"); q.key("delete"); time.sleep(0.4); q.key("esc"); q.key("up"); time.sleep(0.2); q.shot("chosen"); q.key("delete"); time.sleep(0.4); q.shot("end"); q.key("ret"); time.sleep(1); q.shot("ended")
    q.check("tasks ends the calculator, which has no say", q.windows() == 2)
    q.key("pgup"); q.key("delete"); time.sleep(0.4); q.shot("system"); q.key("ret"); time.sleep(0.3)
    q.key("ctrl-q"); time.sleep(0.7)
    q.check("and Ctrl+Q closes it", q.windows() == 1)
    q.say("echo alive", "\nalive")

def pictures(q):
    q.wait_boot()
    q.type("aode\n"); time.sleep(2)
    q.click(*icon(2), 2); time.sleep(1)
    x, y = window(2)
    RED, GREEN, BACK = (0xFF, 0x55, 0x55), (0x55, 0xFF, 0x55), (0x10, 0x18, 0x20)
    for a, b in (((100, 150), (300, 150)), ((300, 150), (300, 350)), ((300, 350), (100, 350)), ((100, 350), (100, 150))):
        q.drag(x + a[0], y + a[1], x + b[0], y + b[1])
    q.key("f"); q.click(x + 6 + 30 * 4 + 14, y + 50); q.click(x + 200, y + 250); q.point(x + 500, y + 440); q.shot("filled")
    q.check("fill stays inside the lines", q.at(x + 200, y + 200) == GREEN and q.at(x + 105, y + 340) == GREEN and q.at(x + 100, y + 250) == WHITE and q.at(x + 50, y + 250) == BACK)
    q.key("ctrl-z"); time.sleep(0.3); q.shot("undone"); q.check("undo", q.at(x + 200, y + 200) == BACK and q.at(x + 100, y + 250) == WHITE)
    q.key("ctrl-z"); q.key("ctrl-s"); q.type("box\n"); time.sleep(1.5)
    q.key("c"); time.sleep(0.3); q.shot("cleared"); q.check("clear", q.at(x + 200, y + 200) == BACK)
    q.key("ctrl-o"); time.sleep(0.4); q.key("n"); time.sleep(0.4); q.type("box.bmp\n"); time.sleep(1.5); q.shot("opened")
    q.check("a saved picture opens as it was", q.at(x + 200, y + 200) == GREEN and q.at(x + 100, y + 250) == WHITE and q.at(x + 50, y + 250) == BACK)
    q.key("print"); time.sleep(4); q.shot("printed"); screen = q.pixels
    q.key("ctrl-o"); q.type("/screen1.bmp\n"); time.sleep(3); q.click(x + 640 - 29, y - 11); time.sleep(1); q.point(1000, 700); q.shot("screen")
    x, y = 4, 24
    q.check("Print Screen saves the screen", all(q.at(x + a, y + 68 + b) == tuple(screen[(b * 1024 + a) * 3:(b * 1024 + a) * 3 + 3]) for a in range(0, 900, 37) for b in range(0, 600, 31)))
    q.type("q"); time.sleep(0.7); q.click(700, 480); q.say("ls", "screen1.bmp (2359350 bytes)")

def edges(q):
    """Windows at the edges of the screen, the calendar, and Tab in the terminal."""
    q.wait_boot()
    q.type("aode\n"); time.sleep(2)
    q.click(*icon(1), 2); time.sleep(1); x, y = window(2)
    q.drag(x + 100, y - 11, 0, 300); time.sleep(0.4); q.point(700, 650); q.shot("left")
    q.check("a window let go at the left edge takes that half", q.at(500, 600) == WHITE and q.at(20, 600) == WHITE and q.wall(900, 600))
    q.drag(200, 12, 1023, 300); time.sleep(0.4); q.point(300, 650); q.shot("right")
    q.check("and the right one", q.at(530, 600) == WHITE and q.at(1010, 600) == WHITE and q.at(300, 600) != WHITE)
    q.drag(800, 12, 600, 0); time.sleep(0.4); q.point(700, 650); q.shot("top")
    q.check("at the top it takes everything", q.at(20, 600) == WHITE and q.at(1010, 600) == WHITE)
    q.key("ctrl-q"); time.sleep(0.7)
    q.click(980, BAR + 20); q.shot("calendar")
    dark = lambda: max(q.at(1024 - 4 - 250, BAR - 10)) < 70
    q.check("a click on the clock opens the calendar", dark()); now = q.pixels
    q.click(1024 - 4 - 258 + 20, BAR - 4 - 216 + 18); q.shot("month_before"); q.check("it turns to another month", dark() and q.pixels != now)
    q.click(300, 650); q.point(700, 500); q.shot("closed"); q.check("a click elsewhere closes it", not dark())
    q.click(700, 480); q.type("ec"); q.key("tab"); q.type("one\n"); time.sleep(0.4); q.check("Tab completes a command", "\none" in q.screen())
    q.type("mkdir longfolder\n"); q.type("write longfolder/inside.txt found\n"); q.type("cat lo"); q.key("tab"); q.type("i"); q.key("tab"); q.type("\n"); time.sleep(0.5)
    q.check("and folders and files", "\nfound" in q.screen())
    q.type("se"); q.key("tab"); q.type("\n"); time.sleep(1); q.check("and programs", q.windows() == 2); q.key("ctrl-q"); time.sleep(0.7)
    q.type("clear\n"); q.type("un"); q.key("tab"); time.sleep(0.4); q.check("nothing is typed when nothing fits", "un" == q.screen().split("> ")[-1].strip())
    q.key("backspace"); q.key("backspace"); q.type("ta"); q.key("tab"); time.sleep(0.4); q.shot("list")
    q.check("when several fit they are shown", "tail.aob" in q.screen() and "tasks.aob" in q.screen() and q.screen().split("> ")[-1].strip() == "ta")

def folders(q):
    q.wait_boot()
    q.type("mkdir docs\nmkdir docs/deep\nwrite docs/a.txt one\nwrite docs/deep/b.txt two\nmkdir other\n"); q.type("aode\n"); time.sleep(2)
    q.click(*icon(0), 2); time.sleep(1)
    q.key("ctrl-c"); q.key("down"); q.key("ret"); time.sleep(0.4); q.key("ctrl-v"); time.sleep(1.2); q.shot("copied")
    q.click(130, 420); q.say("cat other/docs/deep/b.txt", "two"); q.say("cat docs/a.txt", "one")
    q.click(450, BAR + 12); q.key("backspace"); time.sleep(0.4); q.key("ctrl-c"); q.key("ret"); time.sleep(0.4); q.key("ctrl-v"); time.sleep(0.6); q.shot("itself"); q.key("ret")
    q.key("backspace"); time.sleep(0.4); q.key("d"); time.sleep(0.4); q.shot("delete"); q.key("y"); time.sleep(1)
    q.click(130, 420); q.type("clear\n"); q.say("ls", "other"); q.check("a folder is deleted with what is in it, and the copy stays", "docs" not in q.screen())
    q.say("cat other/docs/a.txt", "one")

def keys(q):
    """The Windows key, the menu of the right button, and the clock alone on the screen."""
    LIGHT = (0xE6, 0xE9, 0xF0)
    dark = lambda x, y: max(q.at(x, y)) < 70
    q.wait_boot()
    q.type("aode\n"); time.sleep(2)
    q.click(*icon(1), 2); time.sleep(1); x, y = window(2); q.type("hi")
    q.key("meta_l"); time.sleep(0.4); q.shot("start"); q.check("the Windows key opens the start menu", dark(200, BAR - 8))
    q.type("calcul"); q.key("esc"); time.sleep(0.3); q.shot("start_closed"); q.check("Esc closes it", not dark(200, BAR - 8))
    q.key("meta_l-d"); time.sleep(0.5); q.shot("desktop")
    q.check("Win+D shows the desktop, and nothing is typed", q.wall(200, 300) and not dark(200, BAR - 8))
    q.check("with AO OS on it", sum(q.at(a, b) == WHITE for a in range(600, 860, 2) for b in range(230, 500, 2)) > 500)
    q.key("meta_l-d"); time.sleep(0.5); q.shot("back"); q.check("and again brings the windows back", q.at(x + 200, y + 200) == WHITE and q.windows() == 2)
    q.key("meta_l-d"); time.sleep(0.5)
    q.point(400, 300); q.button(2); q.button(0); time.sleep(0.3); q.point(450, 300 + 6 + 26 + 13); time.sleep(0.3); q.shot("popup")
    q.check("the right button opens a menu", dark(410, 310) and q.at(590, 345) == (0x3A, 0x40, 0x56))
    q.click(900, 650); q.shot("popup_closed"); q.check("a click elsewhere closes it", q.wall(410, 310))
    q.point(400, 300); q.button(2); q.button(0); q.key("down"); q.key("down"); q.key("ret"); time.sleep(1.2); q.check("Files in it starts files", q.windows() == 3)
    q.key("meta_l-l"); time.sleep(0.8); q.point(1000, 700); q.shot("rest")
    big = lambda: sum(q.at(a, b) == LIGHT for a in range(64, 440, 3) for b in range(460, 610, 3))
    q.check("Win+L leaves only the clock", big() > 500 and not dark(800, BAR + 4))
    q.key("a"); time.sleep(0.8); q.shot("awake"); q.check("a key ends it", big() < 50 and dark(800, BAR + 4) and q.windows() == 3)

def games(q):
    """The clock and minesweeper."""
    LIT, CLOSED = (0x7E, 0xE7, 0x87), (0x7C, 0x9C, 0xE8)
    q.wait_boot()
    q.type("aode\n"); time.sleep(2)
    q.click(*icon(8), 2); time.sleep(1); x, y = window(2)
    face = lambda: [q.at(a, b) == LIT for a in range(x + 4, x + 436, 4) for b in range(y + 60, y + 160, 4)]
    q.shot("clock"); one = face(); time.sleep(1.5); q.shot("clock_later"); q.check("the clock runs", sum(one) > 60 and one != face())
    q.key("2"); time.sleep(0.3); q.shot("zero"); zero = face(); q.key("spc"); time.sleep(1.5); q.key("l"); q.key("spc"); time.sleep(0.3); q.shot("stopped"); one = face()
    time.sleep(0.6); q.shot("still"); q.check("the stopwatch runs and stops", one != zero and one == face())
    q.key("r"); time.sleep(0.3); q.shot("reset"); q.check("and starts again", face() == zero)
    q.key("3"); [q.key("minus") for _ in range(4)]; time.sleep(0.3); q.shot("timer"); one = face(); q.key("spc"); time.sleep(1.5); q.shot("timer_runs"); q.check("the timer counts down", one != face())
    q.type("q"); time.sleep(0.7)
    q.type("clock.aob 2\n"); x, y = window(3); time.sleep(5); q.shot("over")
    q.check("a timer from the terminal runs out", any(q.at(a, b) == (0xC0, 0x20, 0x20) for a in range(x + 150, x + 290) for b in range(y + 210, y + 236)))
    sound = open(os.path.join(q.dir, "sound.wav"), "rb").read()[44:]
    q.check("and beeps", len(set(sound)) > 1)
    q.type("q"); time.sleep(0.7)
    q.click(*icon(9), 2); time.sleep(1); x, y = window(4)
    s = 48; place = lambda a, b: (x + 4 + a * s + s // 2, y + 40 + b * s + s // 2)
    closed = lambda: sum(q.at(place(a, b)[0] - 16, place(a, b)[1] + 16) == CLOSED for a in range(9) for b in range(9))
    q.shot("mines"); q.check("a new field is closed", closed() == 81)
    q.click(*place(0, 0)); time.sleep(0.4); q.shot("opened"); left = closed(); q.check("the first click opens a safe area", 10 <= left <= 77)
    spot = next((a, b) for a in range(9) for b in range(9) if q.at(place(a, b)[0] - 16, place(a, b)[1] + 16) == CLOSED)
    q.point(*place(*spot)); q.button(2); q.button(0); time.sleep(0.3); q.click(*place(*spot)); time.sleep(0.3); q.shot("flag")
    q.check("a flag protects its place", closed() == left)
    for a in range(9):                          # sooner or later a mine
        for b in range(9): q.click(*place(a, b))
        q.shot("lost")
        if any(q.at(place(a, b)[0] - 16, place(a, b)[1] + 16) == (0xE0, 0x40, 0x38) for a in range(9) for b in range(9)): break
    else: a = -1
    q.check("a mine ends the game", a >= 0)
    q.key("3"); time.sleep(0.4); q.shot("hard"); q.type("q"); time.sleep(0.7)
    q.click(*icon(10), 2); time.sleep(1); x, y = window(5)
    filled = lambda: [(a, b) for a in range(10) for b in range(20) if q.at(x + 12 + a * 22 + 10, y + 12 + b * 22 + 10) != (0x17, 0x1B, 0x28)]
    q.key("p"); time.sleep(0.3); q.shot("blocks"); one = filled(); time.sleep(1.2); q.shot("blocks_paused"); q.check("a piece is there, and a pause holds it", 4 <= len(one) == len(filled()) and one == filled())
    q.key("p"); time.sleep(1.2); q.shot("blocks_fall"); q.check("it falls by itself", min(b for a, b in filled()) > min(b for a, b in one))
    q.key("spc"); [q.key("left") for _ in range(6)]; q.key("spc"); [q.key("right") for _ in range(6)]; q.key("spc"); time.sleep(0.3); q.shot("blocks_lie")
    q.check("Space drops it", sum(b > 14 for a, b in filled()) >= 12)
    for _ in range(14): q.key("spc")
    time.sleep(0.4); q.shot("blocks_over"); high = filled(); time.sleep(1); q.shot("blocks_end"); q.check("a full well ends the game", len(high) > 40 and high == filled())

def lists(q):
    q.wait_boot()
    q.type("aode\n"); time.sleep(2)
    q.click(*icon(11), 2); time.sleep(1); x, y = window(2); q.shot("todo")
    q.check("to-do opens", q.windows() == 2)
    q.type("buy milk\ncall mum\nfix it\n"); time.sleep(0.3); q.key("up"); q.key("spc"); q.click(x + 22, y + 46 + 9); time.sleep(0.4); q.shot("todo_done")
    q.key("down"); q.key("down"); q.key("delete"); time.sleep(0.4); q.key("ctrl-q"); time.sleep(0.7)
    q.say("cat todo.txt", "[x] buy milk"); text = q.screen(); q.check("ticked off, deleted and kept", "[x] call mum" in text and "fix it" not in text)
    q.type("clear\n"); q.click(*icon(12), 2); time.sleep(1); q.shot("planner")
    q.check("the planner opens", q.windows() == 2)
    q.type("18:00 dinner\n09:00 dentist\n"); time.sleep(0.4); q.shot("planner_day"); q.key("pgdn"); q.key("right"); q.type("later\n"); time.sleep(0.4); q.shot("planner_next")
    q.key("home"); q.type("gone\n"); q.key("delete"); time.sleep(0.4); q.key("ctrl-q"); time.sleep(0.7)
    q.say("cat planner.txt", "later"); lines = [l[11:] for l in q.screen().splitlines() if re.match(r"\d{4}-\d\d-\d\d ", l)]
    q.check("what was written is kept, in order", lines == ["09:00 dentist", "18:00 dinner", "later"])

def sheet(q):
    q.wait_boot()
    q.type("aode\n"); time.sleep(2)
    q.click(*icon(13), 2); time.sleep(1); x, y = window(2); q.shot("sheet")
    q.check("sheet opens", q.windows() == 2)
    q.type("bread\t2.40\nmilk\t3\n"); time.sleep(0.3); q.shot("typed")
    q.key("home"); q.type("total\t=sum(b1:"); q.click(x + 28 + 88 + 40, y + 62 + 20 + 30); q.type(")*2\n"); time.sleep(0.4); q.shot("sum")
    q.key("right"); q.type("=b3/0\n"); q.key("up"); time.sleep(0.4); q.shot("error"); q.key("delete")
    q.key("up"); q.key("ctrl-c"); q.key("right"); q.key("ctrl-v"); time.sleep(0.3)
    q.type("(" * 3); q.key("esc"); q.type("=" + "(" * 55 + "1\n"); time.sleep(0.5); q.shot("deep"); q.key("up"); q.key("delete")
    q.check("a formula that is too deep is an error, no more", q.windows() == 2)
    q.key("ctrl-s"); q.key("ret"); time.sleep(0.6); q.shot("saved"); q.key("ctrl-q"); time.sleep(0.7)
    q.say("cat table.csv", "total"); q.shot("file"); text = q.screen()
    q.check("the table is in the file", "\nbread,2.40\nmilk,3\n" in text and "total,=sum(b1:B2)*2" in text)
    q.type("clear\n"); q.key("meta_l"); q.type("table\n"); time.sleep(1.5); q.shot("again")
    q.check("the search opens it again", q.windows() == 2)
    q.key("ctrl-q"); time.sleep(0.6)
    q.type("sheet.aob snake.aob\n"); time.sleep(1.5); q.shot("no_table"); q.key("ret"); q.key("ctrl-q"); time.sleep(0.6)
    q.check("what is no table is refused", q.windows() == 1)

def weather(q):
    asked = []
    class Service(http.server.BaseHTTPRequestHandler):
        def log_message(self, *a): pass
        def do_GET(self):
            asked.append(self.path)
            days = lambda *v: ",".join(v)
            text = '{"generationtime_ms":0.1}' if "Nowhere" in self.path or "nowhere" in self.path else \
                '{"results":[{"name":"Oslo","latitude":59.9,"longitude":-10.7,"country":"Norway"}]}' if "search" in self.path else \
                ('{"current":{"temperature_2m":-3.5,"relative_humidity_2m":82,"weather_code":73,"wind_speed_10m":13.7},"daily":{"time":["2026-12-24","2026-12-25","2026-12-26","2026-12-27","2026-12-28","2026-12-29"],'
                 '"weather_code":[0,2,3,61,45,95],"temperature_2m_max":[-1,2,3,4,5,6],"temperature_2m_min":[-9,-8,-7,0,1,2],"precipitation_probability_max":[0,5,20,90,null,100]}}')
            self.send_response(200); self.send_header("Content-Length", str(len(text))); self.end_headers(); self.wfile.write(text.encode())
    site = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Service)
    threading.Thread(target=site.serve_forever, daemon=True).start()
    q.wait_boot()
    q.type("aode\n"); time.sleep(2)
    q.click(*icon(14), 2); time.sleep(1); x, y = window(2); q.shot("empty")
    q.check("weather opens and asks nobody by itself", q.windows() == 2 and not asked)
    q.key("ctrl-q"); time.sleep(0.7)
    q.type("weather.aob new york http://10.0.2.2:%d\n" % site.server_port); time.sleep(3); q.shot("weather"); x, y = window(3)
    q.check("it asks for the city and then its weather", len(asked) == 2 and "name=new+york" in asked[0] and "latitude=59.9&longitude=-10.7&" in asked[1])
    q.check("and shows it", q.at(x + 10 + 26 + 20, y + 46 + 8 + 128 + 30 + 28) == (0xFF, 0xDC, 0x60))
    q.type("nowhere\n"); time.sleep(2); q.shot("nowhere")
    q.check("an unknown city changes nothing", len(asked) == 3 and q.at(x + 10 + 26 + 20, y + 46 + 8 + 128 + 30 + 28) == (0xFF, 0xDC, 0x60))
    q.key("ctrl-q"); time.sleep(0.7)
    q.say("cat weather.txt", "new york")
    site.shutdown()

def busy(q):
    """A program that never waits (two bytes: jmp to itself) must leave the others their turn."""
    loop = struct.pack("<IHHIIII32s16x", 0x424F41, 2, 0, 0, 4096, 4096, 0, b"loop") + b"\xEB\xFE".ljust(4096, b"\0")
    class Site(http.server.BaseHTTPRequestHandler):
        def log_message(self, *a): pass
        def do_GET(self):
            self.send_response(200); self.send_header("Content-Length", str(len(loop))); self.end_headers(); self.wfile.write(loop)
    site = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Site)
    threading.Thread(target=site.serve_forever, daemon=True).start()
    q.wait_boot()
    q.type("aode\n"); time.sleep(2)
    q.type("wget http")
    for c in "://10.0.2.2:%d/ loop.aob\n" % site.server_port: q.key("shift-semicolon") if c == ":" else q.type(c)
    time.sleep(2); q.say("ls", "loop.aob"); q.type("loop.aob\n"); time.sleep(0.5)
    q.click(*icon(6), 2); time.sleep(1.5); q.click(*icon(7), 2); time.sleep(4); q.shot("busy")
    q.check("programs start and draw while another one is busy", q.windows() == 3)
    x, y = window(3)
    q.check("tasks shows that the processor is busy", q.at(x + 96 + 150, y + 18) == BLUE)
    q.key("pgup"); q.key("down"); q.key("down"); q.key("delete"); time.sleep(0.7); q.shot("end"); q.key("ret"); time.sleep(3); q.shot("ended")
    q.check("and ends the program", q.at(x + 96 + 150, y + 18) == WHITE)
    q.key("ctrl-q"); time.sleep(0.7); q.click(700, 480); q.say("echo free", "\nfree")

def files(q):
    q.wait_boot()
    q.type("write note.txt first\n"); q.type("aode\n"); time.sleep(2)
    q.click(*icon(0), 2); time.sleep(1)
    x, y = window(2)
    q.key("n"); q.type("docs\n"); time.sleep(0.5); q.shot("files")
    q.click(x + 60, y + 58 + 10, 2); time.sleep(0.5); q.shot("in_docs")
    q.key("backspace"); time.sleep(0.5)
    row = (["docs"] + sorted(APPS + ["note.txt"])).index("note.txt")
    q.click(x + 60, y + 58 + 10 + row * 18, 2); time.sleep(1.5); q.shot("opened")
    q.check("a text file opens in notepad", q.windows() == 3)
    q.type("abc"); q.key("ctrl-s"); time.sleep(0.5); q.key("ctrl-q"); time.sleep(1)
    q.check("which leaves files open", q.windows() == 2)
    q.key("e"); time.sleep(0.3); q.key("ctrl-u"); q.type("a b.txt"); q.shot("rename"); q.key("ret"); time.sleep(0.5)
    q.key("ctrl-c"); q.key("ctrl-v"); time.sleep(0.5); q.shot("copy"); q.key("ctrl-u"); q.type("two.txt\n"); time.sleep(0.8)
    q.key("ctrl-x"); q.key("pgup"); q.key("pgup"); q.key("ret"); time.sleep(0.5); q.key("ctrl-v"); time.sleep(0.8); q.shot("moved")
    q.click(130, 420); q.say("cat docs/two.txt", "abcfirst"); q.type("ls\n"); time.sleep(0.8)
    q.check("rename, copy and move", "a b.txt" in q.screen() and "two.txt" not in q.screen().split("ls")[-1] and "note.txt" not in q.screen().split("ls")[-1])
    q.type("clear\n"); q.click(450, BAR + 12); q.key("d"); q.key("y"); time.sleep(0.5); q.key("backspace"); time.sleep(0.5)
    row = (["docs"] + sorted(APPS + ["a b.txt"])).index("a b.txt")
    q.click(x + 60, y + 58 + 10 + row * 18); q.key("e"); time.sleep(0.3); q.key("ctrl-u"); q.type("note.txt\n"); time.sleep(0.5)
    q.key("d"); time.sleep(0.3); q.shot("delete"); q.key("esc"); time.sleep(0.3)
    q.click(130, 420); q.say("cat /note.txt", "abcfirst")
    q.click(450, BAR + 12); q.key("d"); q.key("y"); time.sleep(1); q.shot("deleted")
    q.click(130, 420); q.say("ls", "docs")
    q.check("Delete deletes", "note.txt" not in q.screen())
    q.click(450, BAR + 12)
    for _ in range(3): q.key("pgdn")
    for _ in range(len(APPS) - 1 - APPS.index("wc.aob")): q.key("up")
    q.key("ret"); time.sleep(0.5); q.shot("text_program"); q.key("ret")
    q.check("a program for the terminal is not started", q.windows() == 2)
    q.key("pgup"); q.key("pgup")                                    # the list is longer than the window
    row = (["docs"] + APPS).index("paint.aob")
    q.click(x + 60, y + 58 + 10 + row * 18, 2); time.sleep(1)
    q.check("a program with a window is", q.windows() == 3)
    q.type("q"); time.sleep(0.5)
    q.key("pgup"); q.key("pgup"); q.key("d"); q.key("y"); time.sleep(0.5); q.shot("folder_deleted")
    q.key("ctrl-q"); time.sleep(0.5)
    q.check("Ctrl+Q closes files", q.windows() == 1)
    q.say("ls", "paint.aob"); q.check("Delete deletes an empty folder", "docs" not in q.screen())

def browser(q):
    asked = []
    class Site(http.server.BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"
        def log_message(self, *a): pass
        def do_GET(self):
            asked.append(self.path)
            if self.path == "/old":
                self.send_response(302); self.send_header("Location", "sub/../new?a=1#low"); self.send_header("Content-Length", "0"); self.end_headers()
            elif self.path == "/long":
                self.send_response(200); self.send_header("Transfer-Encoding", "chunked"); self.end_headers()
                for i in range(200): self.wfile.write(b"9\r\nline <br>\r\n")
                self.wfile.write(b"10\r\n<a href=/end>end\r\n0\r\n\r\n")
            else:
                text = {"/": b"<a href=/old>first link</a><form action=/find><input type=hidden name=h value=1><input name=q></form>",
                        "/new?a=1": b"<p>new<p id=low><a href='/long'>next</a>"}.get(self.path, b"a page")
                self.send_response(200); self.send_header("Content-Length", str(len(text))); self.end_headers(); self.wfile.write(text)
    site = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Site)
    threading.Thread(target=site.serve_forever, daemon=True).start()
    def wait(path):
        end = time.time() + 15
        while path not in asked and time.time() < end: time.sleep(0.1)
        time.sleep(0.7)
        return path in asked
    q.wait_boot()
    q.type("aode\n"); time.sleep(2)
    q.click(*icon(5), 2); time.sleep(1.5); q.shot("home")
    q.check("the browser opens", q.windows() == 2)
    q.key("tab"); q.key("tab"); q.key("tab"); q.key("tab"); q.key("tab"); q.shot("home_tab"); q.key("ret"); time.sleep(0.7); q.shot("keys")
    q.key("backspace"); time.sleep(0.7); q.type("abc"); q.shot("home_typed"); q.key("esc")
    q.key("ctrl-l"); q.type("10.0.2.2"); q.key("shift-semicolon"); q.type("%d\n" % site.server_port)
    q.check("it asks the server for the page", wait("/")); q.shot("page")
    q.key("tab"); q.key("ret")
    q.check("a link is followed through a redirect", wait("/old") and wait("/new?a=1")); q.shot("new")
    q.key("tab"); q.key("ret")
    q.check("the next page arrives in chunks", wait("/long"))
    for _ in range(12): q.key("pgdn")
    q.shot("long"); q.key("tab"); q.key("ret")
    q.check("and is there to its last row", wait("/end"))
    for _ in range(3): q.key("backspace"); time.sleep(0.8)
    q.check("Backspace goes back", asked[-3:] == ["/long", "/new?a=1", "/"])
    q.key("tab"); q.key("tab"); q.key("ret"); time.sleep(0.5); q.type("a cat"); q.shot("form"); q.key("ret")
    q.check("a form is sent", wait("/find?h=1&q=a+cat")); q.shot("found")
    q.drag(953, 669, 700, 500); time.sleep(0.5); q.shot("smaller")
    q.check("it draws again in a new size", q.at(400, 300) == WHITE and q.wall(850, 600))
    q.key("ctrl-s"); q.key("ret"); time.sleep(0.5)
    q.key("ctrl-q"); time.sleep(1)
    q.check("Ctrl+Q closes it", q.windows() == 1)
    q.say("cat page.htm", "a page")
    site.shutdown()

def bulgarian(q):
    q.wait_boot()
    q.type("aode\n"); time.sleep(2)
    q.click(*icon(1), 2); time.sleep(1)
    q.key("alt-shift"); q.type("Zdrawej, swqt! ["); q.key("alt-shift"); q.type(" abc"); time.sleep(0.3); q.shot("typed")
    q.key("ctrl-s"); q.type("bg.txt\n"); time.sleep(0.8); q.key("ctrl-q"); time.sleep(0.5)
    q.click(300, 300); q.say("cat bg.txt", "Здравей, свят! ш abc"); q.shot("terminal")
    q.say("ls", "bg.txt (32 bytes)")                # in UTF-8 on the disk
    q.key("alt-shift"); q.say("echo english", "english")
    q.type("notepad.aob bg.txt\n"); time.sleep(1.5); q.type("q"); q.shot("again"); q.key("ctrl-s"); q.key("ctrl-q"); time.sleep(0.5)
    q.click(300, 300); q.say("cat bg.txt", "яЗдравей, свят! ш abc")
    q.click(140, BAR + 20); q.type("note\n"); time.sleep(1.5); q.shot("search")
    q.check("the search finds programs in Bulgarian too", q.windows() == 2)
    q.key("ctrl-q"); time.sleep(0.5)
    q.click(300, 300); q.type("clear\naode exit\n"); time.sleep(1.5)
    q.say("cat bg.txt", "яЗдравей, свят! ш abc"); q.shot("text_screen")

def leaving(q):
    q.wait_boot()
    q.type("aode\n"); time.sleep(2)
    q.say("install", "Leave the desktop first: aode exit", 6)
    q.click(*icon(1), 2); time.sleep(1); q.type("x"); time.sleep(0.5)
    q.check("the desktop still reacts", q.windows() == 2)

    q.click(130, 420); q.type("clear\nreboot\n"); time.sleep(2.5); q.key("esc"); time.sleep(1.5); q.shot("reboot")
    q.check("reboot waits for unsaved text", q.wall(900, 600) and q.windows() == 2)
    q.check("and says so", "A program is still open." in q.screen())
    q.key("ctrl-q"); q.key("n"); time.sleep(1.5); q.shot("closed")
    q.check("the text can still be given up", q.windows() == 1)
    q.click(*icon(1), 2); time.sleep(1); q.type("x"); q.key("meta_l"); q.type("restart\n"); time.sleep(2.5); q.key("esc"); time.sleep(0.5)
    q.check("Restart in the menu waits for it too", q.word("active") == 1 and q.windows() == 2)
    q.key("ctrl-q"); q.key("n"); time.sleep(1.5)
    q.type("reboot\n"); time.sleep(2); q.shot("rebooted")
    q.check("then it reboots", not q.wall(900, 600))
    q.wait_boot(); q.type("aode\n"); time.sleep(2); q.key("meta_l"); q.type("restart\n"); time.sleep(2.5); q.shot("restarted")
    q.check("Restart in the menu does too", not q.wall(900, 600))
    q.wait_boot(); q.type("aode\n"); time.sleep(2); q.key("meta_l"); q.type("shut\n"); time.sleep(3)
    q.check("and Shut down turns the computer off", q.p.poll() is not None)

def bar(q):
    seen = []
    class Site(http.server.BaseHTTPRequestHandler):
        def log_message(self, *a): pass
        def do_GET(self):
            seen.append(self.path); self.send_response(200); self.end_headers(); self.wfile.write(b"<p>found")
    site = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Site)
    threading.Thread(target=site.serve_forever, daemon=True).start()
    q.wait_boot()
    q.type("cp snake.aob mygame.aob\n"); time.sleep(2)
    q.type("aode\n"); time.sleep(2.5)
    q.check("the network is connected", q.word("online") == 1)
    q.check("the battery is found", q.word("has_battery") == 1)
    q.click(788 + 36 + 15, BAR + 20); q.shot("battery")
    q.check("a click on it tells more", max(q.at(1010, BAR - 10)) < 70)
    q.click(140, BAR + 20); q.type("note"); time.sleep(0.3); q.shot("search"); q.key("ret"); time.sleep(1.5); q.shot("found")
    q.check("the search starts notepad", q.windows() == 2)
    q.type("abc"); q.click(20, BAR + 12); q.type("zz"); q.key("esc"); q.type("d\n"); q.key("ctrl-s"); q.type("bar.txt\n"); time.sleep(0.8)
    q.click(300, BAR + 12); q.say("cat /bar.txt", "abcd")
    q.check("what is typed in the search goes nowhere else", "zz" not in q.screen())
    q.type("mkdir letters\n"); q.type("write letters/holiday.txt plans\n"); time.sleep(0.5)
    q.key("meta_l"); q.type("holi"); time.sleep(0.5); q.shot("file"); q.key("ret"); time.sleep(1.5); q.shot("file_open")
    q.check("the search finds a file in a folder", q.windows() == 3); q.key("ctrl-a"); q.key("ctrl-c"); q.key("ctrl-q"); time.sleep(0.7)
    q.type("clear\necho "); q.key("ctrl-v"); time.sleep(0.4); q.check("and notepad has it", "echo plans" in q.screen()); q.type("\n")
    q.click(140, BAR + 20)
    for c in "10.0.2.2:%d/from-search" % site.server_port: q.key("shift-semicolon") if c == ":" else q.type(c)
    q.key("ret"); time.sleep(3); q.shot("web")
    q.check("what is no program goes to the browser", q.windows() == 3 and seen == ["/from-search"])
    site.shutdown()

    q.click(*close_box(4, 800)); time.sleep(1)
    q.point(20, BAR + 20); time.sleep(0.4); q.shot("hover")
    q.check("the menu opens under the pointer", q.word("is_open") == 1)
    q.point(700, 600); time.sleep(0.4)
    q.check("and closes when it leaves", q.word("is_open") == 0)
    q.point(20, BAR + 20); time.sleep(0.3); q.type("mygame\n"); time.sleep(1.5); q.shot("mygame")
    q.check("a program that was added to the disk is there", q.windows() == 3)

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
        if q.wall(900, 300) and q.bar(): break
    q.check("the desktop starts by itself after boot", q.wall(900, 300))

    q.cmd("system_reset")                          # memory survives it, until the kernel clears its own
    end = time.time() + 60
    while time.time() < end and q.word("aode_config") != 0: q.key("ret")     # the boot menu
    while time.time() < end and q.word("aode_config") != 1: q.key("esc")     # it reads the file, then asks
    q.key("esc"); q.type("\n"); time.sleep(2); q.shot("esc")
    q.check("it offers the shell before the desktop", "Press Esc for the shell." in q.screen())
    q.check("Esc at boot stays in the shell", not q.wall(900, 300))
    q.say("cat /aode.cfg", "boot=1")

APPS = sorted(f[:-2] + ".aob" for f in os.listdir(os.path.join(ROOT, "apps")) if f.endswith(".c"))
PARTS = [desktop, settings, notepad, clipboard, tools, pictures, edges, folders, keys, games, lists, sheet, weather, busy, files, browser, bar, bulgarian, leaving, memory, install]

def run(part):
    here = os.path.join(OUT, part.__name__)
    os.makedirs(here, exist_ok=True)
    SYMS.update(qemu_files.kernel_symbols())
    shutil.copy(os.path.join(ROOT, "ao-os.iso"), here)          # it is written to; Qemu takes it from ROOT
    qemu_files.ROOT = here
    with socket.socket() as s:                  # a free port: other tests may be running
        s.bind(("127.0.0.1", 0)); qemu_files.PORT = s.getsockname()[1]
    if part in (browser, bar, busy, weather): qemu_files.NETWORK = ["-netdev", "user,id=n0", "-device", "ne2k_pci,netdev=n0"]
    if part is games: qemu_files.NETWORK = ["-audiodev", "wav,id=s,path=" + os.path.join(here, "sound.wav"), "-machine", "pcspk-audiodev=s"]
    if part is bar:                             # firmware that names a battery: Name (_HID, EisaId ("PNP0C0A"))
        table = os.path.join(here, "battery.aml")
        open(table, "wb").write(b"\x08_HID\x0C\x41\xD0\x0C\x0A")
        qemu_files.NETWORK += ["-acpitable", "sig=SSDT,data=" + table]
    empty = os.path.join(here, "empty.img")
    open(empty, "wb").write(bytes(1440 * 1024))
    q = Desktop(empty)
    q.dir = here
    try:
        part(q)
    finally:
        q.close()
    return 1 if q.failed else 0

def main():
    if len(sys.argv) > 1:
        return run({p.__name__: p for p in PARTS}[sys.argv[1]])
    # Each QEMU needs a processor of its own: the parts work with the clock
    def child(p): return subprocess.run([sys.executable, os.path.abspath(__file__), p.__name__], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    bad = 0
    with concurrent.futures.ThreadPoolExecutor(len(os.sched_getaffinity(0)) if hasattr(os, "sched_getaffinity") else os.cpu_count()) as pool:
        for p, done in zip(PARTS, pool.map(child, PARTS)):
            text = done.stdout.decode(errors="replace")
            print("== " + p.__name__); print(text, end="", flush=True)
            if done.returncode and "GITHUB_ACTIONS" in os.environ:          # its log needs an account, this does not
                why = [l for l in text.splitlines() if l.startswith("FAIL")] or text.splitlines()[-1:]
                print("::error::%s: %s" % (p.__name__, "; ".join(why)), flush=True)
            bad += done.returncode != 0
    return 1 if bad else 0

if __name__ == "__main__":
    sys.exit(main())
