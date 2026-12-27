"""A running AO OS with its mouse, keyboard and screen, and where things are on the desktop."""
import os, re, subprocess, time
import qemu_files
from qemu_files import Qemu, ROOT, SYMS

qemu_files.KEYS.update({'=': 'equal', '_': 'shift-minus', '*': 'shift-8', '\b': 'backspace', '\x1b': 'esc', '\t': 'tab', '+': 'shift-equal', '|': 'shift-backslash', ':': 'shift-semicolon', '&': 'shift-7'})
qemu_files.KEYS.update({chr(c): 'shift-' + chr(c + 32) for c in range(65, 91)})

BLUE, GREY, WHITE = (0x2F, 0x6F, 0xE0), (0xF0, 0xF2, 0xF7), (255,) * 3
BAR = 768 - 40
CELL, LINE, PAD = 9, 18, 8                  # a character in the terminal, and what is around the text

class Desktop(Qemu):
    failed, window_size = 0, 0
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
    def soon(self, name, good, seconds=4):
        """Pictures until this is good: a busy computer takes longer to draw."""
        end = time.time() + seconds
        while True:
            self.shot(name)
            if good() or time.time() > end: return good()
            time.sleep(0.1)
    def settle(self, name, seconds=20):
        """Until everything that was typed is drawn: a picture that stays the same."""
        end, before = time.time() + seconds, None
        while time.time() < end:
            self.shot(name)
            if self.pixels == before: return
            before = self.pixels
            time.sleep(0.5)
    def at(self, x, y):
        o = (y * self.w + x) * 3
        return tuple(self.pixels[o:o + 3])
    def wall(self, x, y):
        """Is this the wallpaper in its first color? Blue to pink: never grey, and with little green."""
        seen = self.at(x, y)                    # nothing, if the screen is smaller now
        return len(seen) == 3 and max(seen) - min(seen) > 25 and seen[1] <= min(seen) + 12 and seen != BLUE
    def bar(self):
        """Is the bar there? It is nearly black, and here no window has a button yet."""
        seen = self.at(700, BAR + 4)            # nothing, if the screen is smaller now
        return len(seen) == 3 and max(seen) < 90
    def right_click(self, x, y):
        self.point(x, y); self.button(2); self.button(0); time.sleep(0.3)
    def check(self, what, good):
        """good None: it cannot be checked here. On GitHub that is a failure, or nobody would notice."""
        skip = good is None and "GITHUB_ACTIONS" not in os.environ
        print(("ok   " if good else "skip " if skip else "FAIL ") + what, flush=True)
        self.failed += not good and not skip
    def title(self, i):
        """The i-th button on the bar."""
        at = sorted(self.open_windows())[i][1]
        found = re.findall(r"0x([0-9a-f]{2})\b", self.cmd("xp /64xb 0x%x" % (at + 8)).split("\n", 1)[1])
        return bytes(int(b, 16) for b in found).split(b"\0")[0].decode()
    def open_windows(self):
        """The number and the address of each window_t in use (kernel/window/window.h), which begins with used and id."""
        nm = os.environ.get("AO_NM", "x86_64-elf-nm").split()
        if not Desktop.window_size:
            out = subprocess.check_output(nm + ["-S", os.path.join(ROOT, "build", "ao-os.elf")]).decode()
            Desktop.window_size = int(re.search(r" ([0-9a-f]+) b windows\s", out).group(1), 16) // 16
        found = []
        for i in range(16):
            at = SYMS["windows"] + i * Desktop.window_size
            used, number = re.findall(r"0x([0-9a-f]{8})\b", self.cmd("xp /2xw 0x%x" % at).split("\n", 1)[1])
            if int(used, 16): found.append((int(number, 16), at))
        return found
    def windows(self):
        return len(self.open_windows())
    def told(self):
        """How many letters the longer line has that the bar tells above its right end, 0 if there is none."""
        self.shot("told"); x = 1019
        while max(self.at(x, BAR - 8)) < 70: x -= 1
        return (1019 - x - 24) // 9 if x < 1019 else 0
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
                there = self.screen()               # the old one stays in memory until the kernel starts again
                if "AO-OS:/user>" in there and "Rebooting" not in there: break
            except Exception: pass
        time.sleep(1)
        self.type("echo warmup\n"); time.sleep(1); self.type("\n"); time.sleep(0.5)     # the first keys may get lost

def window(n):
    """The corner of the inside of the n-th window opened since the desktop started."""
    return 124 + 28 * ((n - 1) % 8), 40 + 28 * ((n - 1) % 8)

ICONS = ["files", "notepad", "paint", "snake", "settings", "browser", "calculator", "tasks", "clock", "mines", "blocks", "todo", "planner", "sheet", "weather"]

def icon(name):
    n = ICONS.index(name)
    return (56, 28 + 65 * n) if n < 11 else (968, 28 + 65 * (n - 11))

def button(n):
    """The button on the bar of the n-th window that is open."""
    return 300 + 168 * (n - 1), BAR + 12

def cell(n, col, line):
    """A place on the left edge of a character in the n-th window, which is a terminal."""
    return window(n)[0] + PAD + col * CELL + 1, window(n)[1] + PAD + line * LINE + LINE // 2

def menu(n):
    """A line of the start menu, counted from below: Shut down, Restart, Exit, New terminal, Terminal, fm, weather, todo, tasks, snake."""
    return BAR + 3 - 26 * n

def close_box(n, w): return window(n)[0] + w - 11, window(n)[1] - 11

def size(app): return str(os.path.getsize(os.path.join(ROOT, "build", "apps", app + ".aob")))

APPS = sorted(f.split(".")[0] + ".aob" for kind in ("terminal", "window", "desktop") for f in os.listdir(os.path.join(ROOT, "apps", kind)) if not f.endswith(".h"))
