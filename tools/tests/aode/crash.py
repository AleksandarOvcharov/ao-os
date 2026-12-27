"""The desktop is a program: when it crashes, the windows stay."""
import re, time
from aode.screen import WHITE, icon, window

def crash(q):
    q.wait_boot()
    q.say("aode.aob", "The desktop starts with the command aode.")
    q.type("aode\n"); time.sleep(2); began = time.time()
    q.click(*icon("notepad"), 2); time.sleep(1); q.type("not saved"); x, y = window(2)
    q.drag(x + 100, y - 10, x + 200, y + 100)

    def kill():
        q.click(130, 420); q.type("clear\nps\n"); time.sleep(1)
        row = re.search(r"^(\d+) .*aode \[user\]", q.screen(), re.M)
        q.check("the desktop is a program", bool(row))
        q.type("kill %s\n" % row.group(1)); time.sleep(2)
        return row.group(1)
    time.sleep(max(0, 11 - (time.time() - began)))              # sooner, and the kernel would give up on it
    first = kill()
    q.check("killed, it starts again with the windows as they were", q.soon("again", lambda: q.windows() == 2 and q.at(x + 300, y + 200) == WHITE))
    q.click(x + 300, y + 200); q.key("ctrl-s"); q.type("kept.txt\n"); time.sleep(1); q.key("ctrl-q"); time.sleep(0.7)
    q.check("a program is closed as before", q.windows() == 1)
    q.say("cat kept.txt", "not saved")
    q.type("aode exit\n"); time.sleep(2); q.type("aode\n"); time.sleep(1.5)
    q.check("another one runs then", kill() != first); q.shot("text")
    q.check("one that ends at once is given up, for the terminal", q.windows() == 0 and q.word("redirected") == 0)
    q.say("echo alive", "\nalive")
