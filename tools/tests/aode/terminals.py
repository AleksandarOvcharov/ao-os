"""The command line and several terminals."""
import time
from aode.screen import BAR, button, cell, close_box, icon, menu, size, window

def typing(q):
    q.wait_boot()
    q.type("mkdir docs\n"); q.type("write docs/inner.txt deep\n"); q.type("write other.txt one\n"); q.type("write otter.txt two\n")
    def left(n):
        for _ in range(n): q.key("left")
    def line_ends(text):                            # soon: a busy computer is still at the keys before
        end = time.time() + 10
        while not (good := q.screen().rstrip().endswith(text)) and time.time() < end: time.sleep(0.1)
        return good
    q.type("clear\n"); q.type("ech bc"); left(3); q.type("o"); q.key("right"); q.type("a"); q.key("right"); q.key("backspace"); q.type("B\n")
    q.check("Left and Right move in the line", q.wait_for("\naBc", 5))
    q.type("echo two\n"); q.type("clear\n")
    for _ in range(3): q.key("up")
    q.check("Up goes back", line_ends("> echo aBc"))
    q.key("down"); q.check("and Down forward", line_ends("> echo two"))
    q.key("down"); q.key("down"); q.check("to an empty line", line_ends(">"))

    q.type("clear\n"); q.type("cho aXbc"); q.key("home"); q.type("e"); q.key("end"); q.type("d"); left(4); q.key("delete"); q.key("end"); q.key("delete"); q.type("\n")
    q.check("Home, End and Delete work in the line", q.wait_for("\nabcd", 5))

    q.type("edit e.txt\n"); time.sleep(0.5); q.type("one\ntwo\nthree")
    q.key("home"); q.type("- "); q.key("up"); q.key("up"); q.key("end"); q.key("shift-1"); q.key("down"); q.key("home"); q.key("delete"); q.key("esc"); time.sleep(1)
    q.say("cat e.txt", "\none!\nwo\n- three")
    q.type("edit long.txt\n"); time.sleep(0.5); q.type("a\n" * 60 + "last")
    for _ in range(3): q.key("pgup")
    q.type("top"); time.sleep(0.5); q.shot("edit"); q.key("pgdn"); q.key("pgdn"); q.key("end"); q.type("bottom"); q.key("esc"); time.sleep(1)
    q.say("cat long.txt", "lastbottom"); q.say("head long.txt 1", "atop")

    q.type("cat oth\t"); q.check("Tab completes a file", line_ends("> cat other.txt")); q.type("\n")
    q.check("which opens", q.wait_for("\none", 5))
    q.type("cat DO\t"); q.type("i\t"); q.check("and in a folder, in any case", line_ends("> cat docs/inner.txt")); q.type("\n")
    q.check("which opens too", q.wait_for("\ndeep", 5))
    q.type("pwd\n"); q.check("the folder is the same after it", q.wait_for("\n/user\n", 5))
    q.type("clear\n"); q.type("cat o\t"); q.check("Tab stops where names differ", line_ends("> cat ot"))
    q.type("\t"); q.check("and then shows them", q.wait_for("otter.txt", 5) and "other.txt" in q.screen() and line_ends("> cat ot"))
    q.type("t\t\n"); q.check("one more letter is enough", q.wait_for("\ntwo", 5))
    q.type("nslo\t"); q.check("it completes a command", line_ends("> nslookup"))
    for _ in range(9): q.key("backspace")
    q.type("echo hi | note\t"); q.check("and a program after a pipe", line_ends("| notepad.aob"))
    for _ in range(25): q.key("backspace")
    q.type("cd do\t\n"); q.check("a folder's name can be used with its /", q.wait_for("AO-OS:/user/docs", 5))
    q.type("cd\n"); q.type("aode\n"); time.sleep(2)

    q.type("clear\n"); q.type("echo " + "0123456789" * 8); left(75); q.type("-"); q.key("backspace"); q.type("+"); q.shot("wrapped")
    q.type("\n"); end = time.time() + 15        # a busy computer is still at the keys before
    def edited(text): return text.count("01234+56789" + "0123456789" * 7) == 2 and "clear" not in text
    while not edited(q.screen().replace("\n", "")) and time.time() < end: time.sleep(0.3)
    q.check("a line longer than the window can be edited", edited(q.screen().replace("\n", "")))

def two_terminals(q):
    """The desktop with a second terminal, and what goes to another one, to the first and to the second."""
    q.wait_boot()
    q.type("mkdir docs\n"); q.type("mkdir gone\n"); q.type("aode\n"); time.sleep(2)
    def new(): q.click(20, BAR + 12); q.click(60, menu(4)); time.sleep(0.5)
    new()
    return new, lambda: q.click(130, 420), lambda: q.click(874, 500)        # the last: what the first one does not cover

def terminals(q):
    new, first, second = two_terminals(q); q.shot("two")
    x, y = window(2)
    q.check("the menu opens another terminal", q.windows() == 2 and q.title(1) == "Terminal 2" and max(q.at(x + 300, y + 200)) < 60)
    q.type("cd docs\n"); q.type("write a.txt one-two\n"); time.sleep(0.5)
    first(); q.say("pwd", "\n/user\n"); q.say("cat docs/a.txt", "\none-two")
    q.check("each has its own text", "write" not in q.screen())
    q.type("rm docs/a.txt\n"); second(); q.key("up"); q.key("ret"); time.sleep(0.5)
    first(); q.say("cat docs/a.txt", "\none-two"); q.check("and its own history", q.windows() == 2)

    second(); q.type("clear\n"); q.type("cat a.txt\n"); time.sleep(0.5)
    q.drag(*cell(2, 0, 1), *cell(2, 7, 1)); q.shot("selected"); q.key("ctrl-c")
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
    q.click(*close_box(2, 736)); time.sleep(1); q.shot("closed")
    q.check("closing one ends its program too", q.windows() == 1)

    first(); q.type("edit y.txt\n"); time.sleep(0.5); q.click(20, BAR + 12); q.click(60, menu(6)); time.sleep(1.5); q.shot("fm")
    q.check("a text program gets a new terminal when the first is busy", q.windows() == 2 and q.title(1) == "Terminal 2")
    q.key("ctrl-c"); time.sleep(0.5); q.type("reboot\n"); time.sleep(1.5)
    q.check("reboot there waits for the editor in the first", q.windows() == 2 and q.word("redirected") == 1)
    q.key("esc"); time.sleep(0.5)
    q.click(*button(2)); q.type("aode exit\n"); time.sleep(2); q.shot("left")
    q.check("and the desktop can be left from there", q.word("redirected") == 0)
    q.say("echo alone", "\nalone")
    q.type("aode\n"); time.sleep(2); new(); q.type("reboot\n"); time.sleep(3); q.shot("rebooted")
    q.check("reboot works from there", q.w != 1024)              # the boot menu is in text mode

def cyrillic(q):
    word, page = "\u0437\u0434\u0440\u0430\u0432\u0435\u0439", "\u0441\u0442\u0440\u0430\u043d\u0438\u0446\u0430"
    q.wait_boot()
    q.say("cat /odd.txt", "\n" + word + " \u201e\u4e2d\u201c")                  # the terminal keeps what its font does not have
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
    q.click(*icon("notepad"), 2); time.sleep(1)
    q.key("ctrl-o"); q.type("/utf8.txt\n"); time.sleep(0.5)
    q.click(815, BAR + 20); q.click(300, 200); q.key("pgup"); q.type("Bylgariq "); time.sleep(0.5); q.shot("notepad")
    q.key("ctrl-s"); time.sleep(1); q.key("ctrl-q"); time.sleep(1)
    q.check("the bar's button changes the letters, and Ctrl+Q works with them", q.windows() == 1 and q.word("bulgarian") == 1)
    q.key("alt-shift"); q.say("cat /utf8.txt", "\u0411\u044a\u043b\u0433\u0430\u0440\u0438\u044f")
    data = open(q.disk, "rb").read()
    q.check("a UTF-8 file stays UTF-8", "\u0411\u044a\u043b\u0433\u0430\u0440\u0438\u044f".encode() in data)
    q.check("a new file is UTF-8", page.encode() in data and page.encode("cp1251") not in data)
    q.check("a name is on the disk in Unicode", "\u041f\u0418\u0421\u041c\u041e".encode("utf-16-le")[:10] in data)

    def bg(text): q.key("alt-shift"); q.type(text); q.key("alt-shift")
    q.click(*icon("notepad"), 2); time.sleep(1)
    q.key("ctrl-o"); q.type("/old.txt\n"); time.sleep(0.5); q.key("pgup"); bg("nowo "); q.key("ctrl-s"); time.sleep(1); q.key("ctrl-q"); time.sleep(1)
    q.say("cat /old.txt", "\n\u043d\u043e\u0432\u043e " + word)
    q.type("edit /old.txt\n"); time.sleep(1); q.key("home"); bg("da "); q.key("esc"); time.sleep(1)
    q.check("a file from before UTF-8 stays as it was", ("\u0434\u0430 \u043d\u043e\u0432\u043e " + word).encode("cp1251") in open(q.disk, "rb").read())

    q.say("ls", "\u041f\u0418\u0421\u041c\u041e.txt")
    q.type("mv "); bg("PISMO"); q.type(".txt "); bg("drugo"); q.type(".txt\n"); time.sleep(1)
    q.say("ls", "\u0434\u0440\u0443\u0433\u043e.txt"); q.check("a Cyrillic name can be changed", "\u041f\u0418\u0421\u041c\u041e" not in q.screen())
    q.type("mkdir "); bg("papka"); q.type("\ncp "); bg("drugo"); q.type(".txt "); bg("papka/kopie"); q.type("\n"); time.sleep(1)
    q.type("aode exit\n"); time.sleep(2); q.type("reboot\n"); time.sleep(3); q.wait_boot()
    q.say("ls", "\u0434\u0440\u0443\u0433\u043e.txt")
    q.type("clear\ncd "); bg("PAPKA"); q.type("\ncat "); bg("kop\t"); q.type("\n")
    q.check("and it is all there after a restart", q.wait_for("\none", 5) and "cat \u043a\u043e\u043f\u0438\u0435" in q.screen())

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
