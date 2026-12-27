"""The boot menu."""
import time

def chosen(q, n, seconds=6, size=(1024, 768)):
    """Is the n-th line of the boot menu the chosen one?"""
    w, h = size
    x, y = max(16, w // 20) + 4, (h - 304) // 2 + 52 + 56 * n + 4
    def blue():
        seen = q.at(x, y) if q.w == w else ()
        return len(seen) == 3 and all(abs(a - b) < 24 for a, b in zip(seen, (0x2F, 0x6F, 0xE0)))
    return q.soon("menu", blue, seconds)

def bar(q):
    """The terminal's status bar: at 800x600 four rows are free under it."""
    return q.at(q.w - 4, q.w * 3 // 4 - 12) == (0x1F, 0x3A, 0x5F)

def bootmenu(q):
    q.check("it opens with the command line chosen", chosen(q, 0, 60))
    q.key("up"); q.check("there is nothing above", chosen(q, 0))
    q.key("down"); q.check("the arrows move", chosen(q, 1)); time.sleep(7)
    q.check("and then it does not start by itself", chosen(q, 1)); q.check("the status bar is not over it", not bar(q)); q.click(60, 284 + 56 * 3 + 40)
    q.check("a click on the screen's line chooses it", chosen(q, 3))
    q.key("right"); q.key("right"); q.key("right"); time.sleep(0.5); q.shot("screen"); q.key("left"); time.sleep(0.5); q.key("ret")
    q.check("it restarts with another resolution", chosen(q, 0, 60, (800, 600)))
    q.check("which it keeps", q.w == 800); q.shot("small")
    q.check("alone it starts after a while", q.wait_for("AO-OS:/user>", 15)); time.sleep(1); q.shot("shell"); q.check("and the status bar is back", bar(q))
    q.type("reboot\n"); time.sleep(2); q.check("the next start has that resolution too", chosen(q, 0, 60, (800, 600)))
    q.key("down"); q.key("ret"); time.sleep(3); q.shot("desktop"); q.check("the menu starts the desktop", q.word("redirected") == 1)
