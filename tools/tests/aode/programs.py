"""The programs with a window, each used as somebody would."""
import http.server, os, re, struct, threading, time, urllib.parse
from aode.screen import BAR, BLUE, GREY, WHITE, button, icon, window

# two bytes: jmp to itself
LOOP = struct.pack("<IHHIIII32s16x", 0x424F41, 2, 0, 0, 4096, 4096, 0, b"loop") + b"\xEB\xFE".ljust(4096, b"\0")

def tools(q):
    q.wait_boot()
    q.type("aode\n"); time.sleep(2)
    q.click(*icon("calculator"), 2); time.sleep(1)
    x, y = window(2)
    q.type("12.5*4\n")
    for i, k in enumerate("/8"): q.click(x + 6 + 63 * (3 if k == "/" else 1) + 20, y + 104 + 6 + 43 * 1 + 15)
    q.click(x + 100, y + 104 + 6 + 43 * 5 + 15); time.sleep(0.3); q.key("ctrl-c"); q.type("1/0\n"); time.sleep(0.3); q.shot("calculator")
    q.click(300, 490); q.type("echo "); q.key("ctrl-v"); q.type("\n"); time.sleep(0.5)
    q.check("keys and buttons work out 12.5*4/8, and it can be copied", "\n6.25" in q.screen())
    q.click(*icon("tasks"), 2); time.sleep(3.5); q.shot("tasks")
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
    q.click(*icon("paint"), 2); time.sleep(1)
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
    q.key("ctrl-o"); q.type("/user/screen1.bmp\n"); time.sleep(3); q.click(x + 640 - 29, y - 11); time.sleep(1); q.point(1000, 700); q.shot("screen")
    x, y = 4, 24
    q.check("Print Screen saves the screen", all(q.at(x + a, y + 68 + b) == tuple(screen[(b * 1024 + a) * 3:(b * 1024 + a) * 3 + 3]) for a in range(0, 900, 37) for b in range(0, 600, 31)))
    q.type("q"); time.sleep(0.7); q.click(700, 480); q.say("ls", "screen1.bmp (2359350 bytes)")

def games(q):
    """The clock and minesweeper."""
    LIT, CLOSED = (0x7E, 0xE7, 0x87), (0x7C, 0x9C, 0xE8)
    q.wait_boot()
    q.type("aode\n"); time.sleep(2)
    q.click(*icon("clock"), 2); time.sleep(1); x, y = window(2)
    face = lambda: [q.at(a, b) == LIT for a in range(x + 4, x + 436, 4) for b in range(y + 60, y + 160, 4)]
    q.shot("clock"); one = face(); time.sleep(1.5); q.shot("clock_later"); q.check("the clock runs", sum(one) > 60 and one != face())
    q.key("2"); q.settle("zero"); zero = face(); q.key("spc"); time.sleep(1.5); q.key("l"); q.key("spc"); q.settle("stopped"); one = face()
    time.sleep(0.6); q.shot("still"); q.check("the stopwatch runs and stops", one != zero and one == face())
    q.key("r"); q.check("and starts again", q.soon("reset", lambda: face() == zero))
    q.key("3"); [q.key("minus") for _ in range(4)]; q.settle("timer"); one = face(); q.key("spc"); q.check("the timer counts down", q.soon("timer_runs", lambda: one != face(), 8))
    q.type("q"); q.soon("clock_closed", lambda: q.windows() == 1); time.sleep(0.5)
    q.type("clock.aob 2\n"); x, y = window(3)
    q.check("a timer from the terminal runs out", q.soon("over", lambda: any(q.at(a, b) == (0xC0, 0x20, 0x20) for a in range(x + 150, x + 290) for b in range(y + 210, y + 236)), 15))
    time.sleep(1)
    sound = open(os.path.join(q.dir, "sound.wav"), "rb").read()[44:]
    q.check("and beeps", len(set(sound)) > 1)
    q.type("q"); time.sleep(0.7)
    q.click(*icon("mines"), 2); time.sleep(1); x, y = window(4)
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
    q.click(*icon("blocks"), 2); time.sleep(1); x, y = window(5)
    filled = lambda: [(a, b) for a in range(10) for b in range(20) if q.at(x + 12 + a * 22 + 10, y + 12 + b * 22 + 10) not in ((0x17, 0x1B, 0x28), (0x23, 0x2A, 0x3C))]      # empty, also when half drawn
    q.key("p"); time.sleep(0.3); q.shot("blocks"); one = filled(); time.sleep(1.2); q.shot("blocks_paused"); q.check("a piece is there, and a pause holds it", 4 <= len(one) == len(filled()) and one == filled())
    q.key("p"); time.sleep(1.2); q.shot("blocks_fall"); q.check("it falls by itself", min(b for a, b in filled()) > min(b for a, b in one))
    q.key("spc"); q.check("Space drops it", q.soon("blocks_lie", lambda: sum(b > 14 for a, b in filled()) >= 4, 2))
    [q.key("left") for _ in range(6)]; q.key("spc"); [q.key("right") for _ in range(6)]; q.key("spc")      # this may fill a row, which goes away
    over = lambda: any(q.at(a, b) == (0xC0, 0x20, 0x20) for a in range(x + 244, x + 330) for b in range(y + 312, y + 330))      # the words "Game over"
    for _ in range(40):                         # 17 pieces are enough, but a busy computer may lose a key
        q.key("spc"); q.shot("blocks_over")
        if over(): break
    q.settle("blocks_over"); high = filled(); q.key("spc"); q.settle("blocks_end"); q.check("a full well ends the game", over() and high == filled())

def lists(q):
    q.wait_boot()
    q.type("aode\n"); time.sleep(2)
    q.click(*icon("todo"), 2); time.sleep(1); x, y = window(2); q.shot("todo")
    q.check("to-do opens", q.windows() == 2)
    q.type("buy milk\ncall mum\nfix it\n"); time.sleep(0.3); q.key("up"); q.key("spc"); q.click(x + 22, y + 46 + 9); time.sleep(0.4); q.shot("todo_done")
    q.key("down"); q.key("down"); q.key("delete"); time.sleep(0.4); q.key("ctrl-q"); q.soon("closed", lambda: q.windows() == 1); time.sleep(0.5)
    q.say("cat todo.txt", "[x] buy milk"); text = q.screen(); q.check("ticked off, deleted and kept", "[x] call mum" in text and "fix it" not in text)
    q.type("clear\n"); q.click(*icon("planner"), 2); time.sleep(1); q.shot("planner")
    q.check("the planner opens", q.windows() == 2)
    q.type("18:00 dinner\n09:00 dentist\n"); time.sleep(0.4); q.shot("planner_day"); q.key("pgdn"); q.key("right"); q.type("later\n"); time.sleep(0.4); q.shot("planner_next")
    q.key("home"); q.type("gone\n"); q.key("delete"); time.sleep(0.4); q.key("ctrl-q"); q.soon("closed", lambda: q.windows() == 1); time.sleep(0.5)
    q.say("cat planner.txt", "later"); lines = [l[11:] for l in q.screen().splitlines() if re.match(r"\d{4}-\d\d-\d\d ", l)]
    q.check("what was written is kept, in order", lines == ["09:00 dentist", "18:00 dinner", "later"])

def sheet(q):
    q.wait_boot()
    q.type("aode\n"); time.sleep(2)
    q.click(*icon("sheet"), 2); time.sleep(1); x, y = window(2); q.shot("sheet")
    q.check("sheet opens", q.windows() == 2)
    q.type("bread\t2.40\nmilk\t3\n"); q.settle("typed")
    q.key("home"); q.type("total\t=sum(b1:"); q.settle("formula"); q.click(x + 28 + 88 + 40, y + 62 + 20 + 30); q.type(")*2\n"); q.settle("sum")
    q.key("right"); q.type("=b3/0\n"); q.key("up"); q.settle("error"); q.key("delete")
    q.key("up"); q.key("ctrl-c"); q.key("right"); q.key("ctrl-v"); q.settle("copied")
    q.type("(" * 3); q.key("esc"); q.type("=" + "(" * 55 + "1\n"); q.settle("deep"); q.key("up"); q.key("delete"); q.settle("deleted")
    q.check("a formula that is too deep is an error, no more", q.windows() == 2)
    q.key("ctrl-s"); q.key("ret"); q.settle("saved"); q.key("ctrl-q"); time.sleep(1)
    q.say("cat table.csv", "total"); q.shot("file"); text = q.screen()
    q.check("the table is in the file", "\nbread,2.40\nmilk,3\n" in text and "total,=sum(b1:B2)*2" in text)
    q.type("clear\n"); q.key("meta_l"); q.type("table\n"); time.sleep(1.5); q.shot("again")
    q.check("the search opens it again", q.windows() == 2)
    q.key("ctrl-q"); time.sleep(0.6)
    q.type("sheet.aob /bin/snake.aob\n"); time.sleep(1.5); q.shot("no_table"); q.key("ret"); q.key("ctrl-q"); time.sleep(0.6)
    q.check("what is no table is refused", q.windows() == 1)

def weather(q):
    asked = []
    class Service(http.server.BaseHTTPRequestHandler):
        def log_message(self, *a): pass
        def do_GET(self):
            self.path = urllib.parse.unquote(self.path); asked.append(self.path)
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
    q.click(*icon("weather"), 2); time.sleep(1); x, y = window(2); q.shot("empty")
    q.check("weather opens and asks nobody by itself", q.windows() == 2 and not asked)
    q.key("ctrl-q"); time.sleep(0.7)
    q.type("weather.aob new york http://10.0.2.2:%d\n" % site.server_port); time.sleep(3); q.shot("weather"); x, y = window(3)
    q.check("it asks for the city and then its weather", len(asked) == 2 and "name=new york" in asked[0] and "latitude=59.9&longitude=-10.7&" in asked[1])
    q.check("and shows it", q.at(x + 10 + 26 + 20, y + 46 + 8 + 128 + 30 + 28) == (0xFF, 0xDC, 0x60))
    q.type("nowhere\n"); time.sleep(2); q.shot("nowhere")
    q.check("an unknown city changes nothing", len(asked) == 3 and q.at(x + 10 + 26 + 20, y + 46 + 8 + 128 + 30 + 28) == (0xFF, 0xDC, 0x60))
    q.key("ctrl-q"); time.sleep(0.7)
    q.say("cat weather.txt", "new york")
    site.shutdown()

def busy(q):
    """A program that never waits must leave the others their turn."""
    q.wait_boot()
    q.type("aode\n"); time.sleep(2)
    q.type("/loop.aob\n"); time.sleep(0.5)
    q.click(*icon("calculator"), 2); time.sleep(1.5); q.click(*icon("tasks"), 2); time.sleep(4); q.shot("busy")
    q.check("programs start and draw while another one is busy", q.windows() == 3)
    x, y = window(3)
    q.check("tasks shows that one of two processors is busy", q.at(x + 96 + 60, y + 18) == BLUE)
    q.key("pgup"); [q.key("down") for _ in range(3)]; q.key("delete"); time.sleep(0.7); q.shot("end"); q.key("ret"); time.sleep(3); q.shot("ended")
    q.check("and ends the program", q.at(x + 96 + 60, y + 18) == WHITE)
    q.key("ctrl-q"); time.sleep(0.7); q.click(700, 480); q.say("echo free", "\nfree")
