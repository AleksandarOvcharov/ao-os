"""A running AO OS with its mouse, keyboard and screen, and where things are on the desktop."""
import os, re, time
import qemu_files
from qemu_files import Qemu, ROOT, SYMS

qemu_files.KEYS.update({'=': 'equal', '_': 'shift-minus', '*': 'shift-8', '\b': 'backspace', '\x1b': 'esc', '\t': 'tab', '+': 'shift-equal', '|': 'shift-backslash', ':': 'shift-semicolon', '&': 'shift-7'})
qemu_files.KEYS.update({chr(c): 'shift-' + chr(c + 32) for c in range(65, 91)})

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

def size(app): return str(os.path.getsize(os.path.join(ROOT, "build", "apps", app + ".aob")))

APPS = sorted(f.split(".")[0] + ".aob" for kind in ("terminal", "window") for f in os.listdir(os.path.join(ROOT, "apps", kind)) if not f.endswith(".h"))
