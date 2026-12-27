"""What is around the windows: the edges, keys for the whole desktop, the bar with its menu and search."""
import http.server, re, threading, time
from aode.screen import BAR, WHITE, button, close_box, icon, window

def edges(q):
    """Windows at the edges of the screen, the calendar, and Tab in the terminal."""
    q.wait_boot()
    q.type("aode\n"); time.sleep(2)
    q.click(*icon("notepad"), 2); time.sleep(1); x, y = window(2)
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

def copies(q):
    q.wait_boot()
    q.type("mkdir docs\nmkdir docs/deep\nwrite docs/a.txt one\nwrite docs/deep/b.txt two\nmkdir other\n"); q.type("aode\n"); time.sleep(2)
    q.click(*icon("files"), 2); time.sleep(1)
    q.key("ctrl-c"); q.key("down"); q.key("ret"); time.sleep(0.4); q.key("ctrl-v"); time.sleep(1.2); q.shot("copied")
    q.click(130, 420); q.say("cat other/docs/deep/b.txt", "two"); q.say("cat docs/a.txt", "one")
    q.click(*button(2)); q.key("backspace"); time.sleep(0.4); q.key("ctrl-c"); q.key("ret"); time.sleep(0.4); q.key("ctrl-v"); time.sleep(0.6); q.shot("itself"); q.key("ret")
    q.key("backspace"); time.sleep(0.4); q.key("d"); time.sleep(0.4); q.shot("delete"); q.key("y"); time.sleep(1)
    q.click(130, 420); q.type("clear\n"); q.say("ls", "other"); q.check("a folder is deleted with what is in it, and the copy stays", "docs" not in q.screen())
    q.say("cat other/docs/a.txt", "one")

def keys(q):
    """The Windows key, the menu of the right button, and the clock alone on the screen."""
    LIGHT = (0xE6, 0xE9, 0xF0)
    dark = lambda x, y: max(q.at(x, y)) < 70
    q.wait_boot()
    q.type("aode\n"); time.sleep(2)
    q.click(*icon("notepad"), 2); time.sleep(1); x, y = window(2); q.type("hi")
    q.key("meta_l"); q.check("the Windows key opens the start menu", q.soon("start", lambda: dark(200, BAR - 8)))
    q.type("calcul"); q.key("esc"); q.check("Esc closes it", q.soon("start_closed", lambda: not dark(200, BAR - 8)))
    q.key("meta_l-d"); q.check("Win+D shows the desktop, and nothing is typed", q.soon("desktop", lambda: q.wall(200, 300) and not dark(200, BAR - 8)))
    q.check("with AO OS on it", q.soon("letters", lambda: sum(q.at(a, b) == WHITE for a in range(600, 860, 2) for b in range(230, 500, 2)) > 500))
    q.key("meta_l-d"); q.check("and again brings the windows back", q.soon("back", lambda: q.at(x + 200, y + 200) == WHITE and q.windows() == 2))
    q.key("meta_l-d"); time.sleep(0.5)
    q.right_click(400, 300); q.point(450, 300 + 6 + 26 + 13)
    q.check("the right button opens a menu", q.soon("popup", lambda: dark(410, 310) and q.at(590, 345) == (0x3A, 0x40, 0x56)))
    q.click(900, 650); q.check("a click elsewhere closes it", q.soon("popup_closed", lambda: q.wall(410, 310)))
    q.right_click(400, 300); q.key("down"); q.key("down"); q.key("ret"); q.check("Files in it starts files", q.soon("files", lambda: q.windows() == 3))
    time.sleep(0.5); q.key("meta_l-l"); time.sleep(0.8); q.point(1000, 700)
    big = lambda: sum(q.at(a, b) == LIGHT for a in range(64, 440, 3) for b in range(460, 610, 3))
    q.check("Win+L leaves only the clock", q.soon("rest", lambda: big() > 500 and not dark(800, BAR + 4)))
    q.key("a"); q.check("a key ends it", q.soon("awake", lambda: big() < 50 and dark(800, BAR + 4) and q.windows() == 3))

def bar(q):
    seen = []
    class Site(http.server.BaseHTTPRequestHandler):
        def log_message(self, *a): pass
        def do_GET(self):
            seen.append(self.path); self.send_response(200); self.end_headers(); self.wfile.write(b"<p>found")
    site = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Site)
    threading.Thread(target=site.serve_forever, daemon=True).start()
    q.wait_boot()
    q.type("cp /bin/snake.aob /bin/mygame.aob\n"); time.sleep(2)
    q.type("aode\n"); time.sleep(2.5)
    time.sleep(1); q.click(788 + 36 + 45, BAR + 20); q.check("the network is connected", q.told() == len("Network: connected by cable"))
    q.click(788 + 36 + 15, BAR + 20)
    q.check("the battery is found", q.told() == len("Its charge cannot be read yet."))
    q.click(140, BAR + 20); q.type("note"); time.sleep(0.3); q.shot("search"); q.key("ret"); time.sleep(1.5); q.shot("found")
    q.check("the search starts notepad", q.windows() == 2)
    q.type("abc"); q.click(20, BAR + 12); q.type("zz"); q.key("esc"); q.type("d\n"); q.key("ctrl-s"); q.type("bar.txt\n"); time.sleep(0.8)
    q.click(*button(1)); q.say("cat bar.txt", "abcd")
    q.check("what is typed in the search goes nowhere else", "zz" not in q.screen())
    q.type("mkdir letters\n"); q.type("write letters/holiday.txt plans\n"); time.sleep(0.5)
    q.key("meta_l"); q.type("holi"); time.sleep(0.5); q.shot("file"); q.key("ret"); time.sleep(1.5); q.shot("file_open")
    q.check("the search finds a file in a folder", q.windows() == 3); q.key("ctrl-a"); q.key("ctrl-c"); q.key("ctrl-q"); time.sleep(0.7)
    q.type("clear\necho "); q.key("ctrl-v"); time.sleep(0.4); q.check("and notepad has it", "echo plans" in q.screen()); q.type("\n")
    q.click(140, BAR + 20)
    for c in "http://10.0.2.2:%d/from-search" % site.server_port: q.key("shift-semicolon") if c == ":" else q.type(c)
    q.key("ret"); time.sleep(3); q.shot("web")
    q.check("what is no program goes to the browser", q.windows() == 3 and seen == ["/from-search"])
    site.shutdown()

    q.click(*close_box(4, 720)); time.sleep(1)
    q.point(20, BAR + 20); time.sleep(0.4); q.shot("hover")
    q.check("the menu opens under the pointer", max(q.at(200, BAR - 8)) < 70)
    q.point(700, 600); time.sleep(0.4); q.shot("left")
    q.check("and closes when it leaves", max(q.at(200, BAR - 8)) >= 70)
    q.point(20, BAR + 20); time.sleep(0.3); q.type("mygame\n"); time.sleep(1.5); q.shot("mygame")
    q.check("a program that was added to the disk is there", q.windows() == 3)
