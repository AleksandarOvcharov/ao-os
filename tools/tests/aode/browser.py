"""The browser, and the site it is shown."""
import http.server, threading, time
from aode.screen import icon, window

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
        "/1251": "<title>\u0421\u0442\u0430\u0440\u0430</title><form action=/find><input name=q value='\u0436'><input type=hidden name=t value='\u0444'></form>".encode("cp1251"),
        "/utf8": "<title>\u041d\u043e\u0432\u0430</title><form action=/find><input name=q value='\u0436'><input type=hidden name=t value='\u0444'></form>".encode(),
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
    q.click(*icon("browser"), 2); time.sleep(1); q.shot("empty")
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
    for page, name, sent in ("/1251", "\u0421\u0442\u0430\u0440\u0430", "%E6%F9&t=%F4"), ("/utf8", "\u041d\u043e\u0432\u0430", "%D0%B6%D1%89&t=%D1%84"):
        q.key("ctrl-l"); q.type("http://" + home + page + "\n"); q.check("a Cyrillic page: " + page, titled(name)); del Site.asked[:]
        q.key("tab"); q.key("alt-shift"); q.key("bracket_right"); q.key("alt-shift"); q.shot(page[1:]); q.key("ret")
        q.check("its form is sent in its own letters", titled("404") and Site.asked == [("/find?q=" + sent, home)] or print(Site.asked))
    q.key("ctrl-l"); q.type("http://" + home + "/login\n"); titled("Log in"); del Site.asked[:]
    q.key("tab"); q.type("me"); q.key("tab"); q.type("pw\n"); q.check("logging in works", titled("Welcome"))
    q.check("with the cookies the server gave", Site.asked == [("/login", None), (b"u=me&p=pw", "http://" + home), ("/login", "theme=dark; sid=a1b2")] or print(Site.asked))
    q.key("ctrl-r"); time.sleep(1); q.check("and lasts", titled("Welcome") and len(Site.asked) == 4)
    follow(1); q.check("until one logs out", titled("Log in") and Site.asked[-1] == ("/login", "theme=dark"))
    q.key("ctrl-l"); q.type("http://10.0.2.2:1/\n"); q.check("a server that is not there", titled("Not found", 40))
    q.key("ctrl-q"); time.sleep(1); q.check("Ctrl+Q ends it", q.windows() == 1)
    site.shutdown()
