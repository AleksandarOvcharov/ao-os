"""The desktop and the programs with a window."""
import time
from aode.screen import BAR, BLUE, GREY, WHITE, button, cell, close_box, icon, menu, window, APPS

def desktop(q):
    q.wait_boot()
    q.type("aode\n"); time.sleep(2)
    q.point(700, 600); q.shot("start")
    q.check("wallpaper, taskbar and the terminal's window", q.wall(900, 300) and q.bar() and q.windows() == 1)
    q.click(*icon("paint")); q.shot("selected")
    q.check("one click selects", q.at(37, 12 + 130 + 51) == BLUE and q.windows() == 1)
    q.click(*icon("paint"), 2); time.sleep(1); q.shot("paint")
    q.check("a double click starts paint in a window", q.windows() == 2 and q.at(window(2)[0] + 100, window(2)[1] + 100) == (0x10, 0x18, 0x20))
    x, y = window(2)
    q.drag(x + 100, y + 100, x + 160, y + 100); q.shot("painted")
    q.check("paint paints", q.at(x + 100, y + 100) == WHITE)
    q.point(x + 100, y + 200); q.button(1); q.cmd("mouse_move 120 40", 0.3); q.button(0); time.sleep(0.4); q.shot("line")
    q.check("a fast move is a line, not dots", all(q.at(x + 100 + 3 * i, y + 200 + i) == WHITE for i in range(38)))     # the pointer is on its end
    q.click(*button(2)); q.point(900, 600); q.shot("minimized")
    q.check("its button on the bar minimizes it", q.windows() == 2 and q.wall(x + 640, y + 480))
    q.click(*button(2)); q.point(900, 600); q.shot("restored")
    q.check("and brings it back", q.at(x + 100, y + 100) == WHITE)
    q.click(*close_box(2, 640)); time.sleep(0.5); q.key("n"); time.sleep(1)
    q.check("its close button ends it", q.windows() == 1)

    tx, ty = window(1)
    q.drag(tx + 100, ty - 10, 100, 767); q.point(700, 300); q.shot("low")
    q.check("a window cannot be dragged under the bar", not q.wall(200, BAR - 10) and q.wall(200, BAR - 40))
    q.drag(200, BAR - 10, tx + 200, ty - 10)
    q.click(130, 420); q.type("mount ramfs /bin\n"); time.sleep(0.5)      # hides the programs
    q.click(*icon("paint"), 2); q.shot("not_found")
    q.check("the bar says that a program is missing", q.word("tip_text") == int.from_bytes(b"Not ", "little"))
    q.click(130, 420); q.type("umount /bin\n"); time.sleep(0.5)

    q.click(20, BAR + 12); q.point(60, BAR - 100); q.shot("menu")
    q.check("the start menu opens", max(q.at(200, BAR - 8)) < 70)
    q.click(60, menu(10)); time.sleep(1); q.shot("snake")
    q.check("and starts snake", q.windows() == 2 and q.at(window(3)[0] + 300, window(3)[1] + 31) == (0x55,) * 3)

    q.key("up"); time.sleep(5); q.shot("snake_over")                # it runs into the wall above
    x, y = window(3)
    red = lambda: any(q.at(x + 104 + i, y + 16) == (0xFF, 0x55, 0x55) for i in range(200))
    over = red(); q.key("ret"); time.sleep(0.5); q.shot("snake_again")
    q.check("the arrows steer it, and Enter plays again", over and not red() and q.windows() == 2)
    q.key("q"); time.sleep(0.5)
    q.key("ctrl-esc"); q.key("up"); q.key("esc"); q.key("ctrl-esc")
    for _ in range(7): q.key("down")
    q.key("ret"); time.sleep(1); q.shot("by_keyboard")
    q.check("Ctrl+Esc, the arrows and Enter start notepad", q.windows() == 2 and q.at(window(4)[0] + 100, window(4)[1] + 100) == WHITE)

def settings(q):
    q.wait_boot()
    q.type("aode\n"); time.sleep(2)
    q.click(*icon("settings"), 2); time.sleep(1); q.shot("settings")
    x, y = window(2)
    q.check("settings opens", q.windows() == 2 and q.at(x + 5, y + 5) == GREY)
    before = q.at(900, 300)
    q.click(x + 16 + 44 + 10, y + 50); time.sleep(1.5); q.shot("navy")
    q.check("a chosen color is on the desktop within a second", q.at(900, 300) != before and q.at(900, 300)[2] > 2 * q.at(900, 300)[1])
    q.click(x + 60, y + 150); q.type("\b\b\b\b\b\b804020\n"); time.sleep(1.5); q.shot("other")
    q.check("so is a typed one", q.at(900, 300)[0] > q.at(900, 300)[2] + 20)
    q.click(x + 24, y + 192); time.sleep(0.5)
    q.click(*icon("notepad"), 2); time.sleep(1); q.type("dark"); q.click(x + 18, y + 220); time.sleep(1.8); q.shot("dark"); a, b = window(3)
    q.check("dark windows, also those that are open", q.at(x + 5, y + 5) == (0x23, 0x28, 0x38) and q.at(a + 300, b + 200) == (0x17, 0x1A, 0x24))
    q.click(x + 18, y + 220); time.sleep(1.8); q.shot("light"); q.check("and light again", q.at(x + 5, y + 5) == GREY and q.at(a + 300, b + 200) == WHITE)
    q.click(a + 300, b + 200); q.key("ctrl-q"); q.key("n"); time.sleep(0.7)
    q.click(*close_box(2, 296)); time.sleep(0.5)
    q.click(300, 400); q.say("cat /etc/aode.cfg", "boot=1"); q.check("the color is in the file", "color=804020" in q.screen())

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
    q.click(*icon("notepad"), 2); time.sleep(1)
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
    q.click(x + 400 - 29, y - 11); q.shot("maximized")
    q.check("it fills the desktop", q.at(1015, 600) == WHITE and q.at(300, BAR - 8) == WHITE and q.bar())
    q.click(300, 12, 2); q.shot("back")
    q.check("a double click on the title takes it back", q.wall(900, 600) and q.at(x + 200, y + 200) == WHITE)
    q.click(300, y - 11, 2); q.drag(500, 12, 600, 300); q.shot("pulled")
    q.check("so does pulling the title", q.wall(900, 600) and q.at(600, 420) == WHITE)
    q.key("ctrl-q"); time.sleep(0.5); q.key("y"); time.sleep(1)
    q.check("Yes saves and closes", q.windows() == 1)
    q.say("cat note.txt", "helloabc")

    q.click(*icon("notepad"), 2); time.sleep(1)
    q.key("ctrl-o"); q.type("/bin/wc.aob\n"); time.sleep(1); q.shot("binary")
    q.key("ret"); q.key("ctrl-o"); q.type("nothing\n"); time.sleep(0.5); q.shot("missing"); q.key("ret")
    q.type("x"); q.key("ctrl-q"); q.key("n"); time.sleep(1)
    q.check("No closes without saving", q.windows() == 1)

    q.click(*icon("notepad"), 2); time.sleep(1)
    x, y = window(4)
    q.type("one two\nthree\n")
    q.drag(x + 4, y + 70, x + 4 + 3 * 8, y + 70); q.shot("selected")
    q.check("a drag selects", q.at(x + 5, y + 63) == BLUE and q.at(x + 4 + 3 * 8 + 5, y + 63) == WHITE)
    q.key("ctrl-c"); q.key("ctrl-a"); q.key("right"); q.key("ctrl-v"); q.key("ctrl-v")      # one two/three/oneone
    for _ in range(3): q.key("shift-left")
    q.key("ctrl-x"); q.key("up"); q.key("ctrl-v"); q.key("shift-up"); q.type("-")           # one tw-ee/one
    q.key("home"); q.key("delete"); q.type("o"); q.key("end"); q.key("delete"); q.key("shift-end"); q.key("delete")      # one tw-ee
    q.key("ctrl-s"); q.type("lXp.txt")
    for _ in range(5): q.key("left")
    q.key("backspace"); q.type("i"); q.key("home"); q.type("c"); q.shot("name"); q.type("\n"); time.sleep(1); q.shot("pasted")
    q.key("ctrl-a"); q.key("ctrl-c"); q.key("ctrl-q"); time.sleep(1)
    q.say("cat clip.txt", "\none tw-ee\nAO-OS")

    q.type("write undo.txt three one two\n"); q.type("notepad.aob undo.txt\n"); time.sleep(1.5); x, y = window(5)
    q.key("delete"); q.key("delete"); q.key("end"); q.type("abc"); q.key("ctrl-a"); q.type("3")
    for _ in range(3): q.key("ctrl-z")
    q.key("ctrl-z"); q.key("ctrl-z")                                    # the last one has nothing to undo
    q.key("ctrl-f"); q.type("ONE\n"); q.key("ctrl-g")
    q.check("find goes to the next one, and from the end to the start", q.soon("found", lambda: q.at(x + 4 + 6 * 8 + 3, y + 63) == BLUE and q.at(x + 4 + 5 * 8 + 3, y + 63) == WHITE))
    q.type("1"); q.key("ctrl-s"); time.sleep(0.8); q.key("ctrl-q"); time.sleep(0.7)
    q.say("cat undo.txt", "\nthree 1 two")

    q.click(*icon("notepad"), 2); time.sleep(1); q.key("ctrl-v"); time.sleep(0.3); q.shot("other")
    q.check("what was copied outlives the program", q.title(1) == "Notepad" and q.windows() == 2)
    q.click(20, BAR + 12); q.click(60, menu(3)); time.sleep(2); q.shot("exit_asks")
    q.check("Exit to shell waits for unsaved text", q.windows() == 2 and q.wall(900, 600))
    q.key("esc"); time.sleep(1.5); q.type("y")
    q.check("and Esc keeps the desktop and the text", q.windows() == 2)
    q.click(20, BAR + 12); q.click(60, menu(3)); q.key("n"); time.sleep(1.5); q.shot("exit")
    q.check("No lets it exit", q.at(900, 600) == (0, 0, 0))

def files(q):
    q.wait_boot()
    q.type("write note.txt first\n"); q.type("aode\n"); time.sleep(2)
    q.click(*icon("files"), 2); time.sleep(1)
    x, y = window(2)
    q.key("n"); q.type("my docs\n"); time.sleep(0.5); q.shot("files")
    q.click(x + 60, y + 58 + 10, 2); time.sleep(0.5); q.shot("in_docs")
    q.key("backspace"); time.sleep(0.5)
    row = (["my docs"] + ["note.txt"]).index("note.txt")
    q.click(x + 60, y + 58 + 10 + row * 18, 2); time.sleep(1.5); q.shot("opened")
    q.check("a text file opens in notepad", q.windows() == 3)
    q.type("abc"); q.key("ctrl-s"); time.sleep(0.5); q.key("ctrl-q"); time.sleep(1)
    q.check("which leaves files open", q.windows() == 2)
    q.key("e"); time.sleep(0.3); [q.key("backspace") for _ in range(8)]; q.type("a b.txt"); q.shot("rename"); q.key("ret"); time.sleep(0.5)
    q.key("ctrl-c"); q.key("ctrl-v"); time.sleep(0.5); q.shot("copy"); [q.key("backspace") for _ in range(7)]; q.type("two.txt\n"); time.sleep(0.8)
    q.key("ctrl-x"); q.key("pgup"); q.key("ret"); time.sleep(0.5); q.key("ctrl-v"); time.sleep(0.8); q.shot("moved")
    q.click(130, 420); q.say("cat my docs/two.txt", "abcfirst"); q.say("ls", "a b.txt")
    q.check("rename, copy and move", "two.txt" not in q.screen() and "note.txt" not in q.screen())
    q.click(*button(2)); q.key("d"); q.key("y"); time.sleep(0.5); q.key("backspace"); time.sleep(0.5)
    q.key("pgdn"); q.key("up"); [q.key("up") for _ in range(9)]; q.key("down"); time.sleep(0.3); q.shot("chosen")
    q.key("e"); time.sleep(0.3); [q.key("backspace") for _ in range(7)]; q.type("note.txt\n"); time.sleep(0.5)
    q.key("d"); time.sleep(0.3); q.shot("delete"); q.key("esc"); time.sleep(0.3)
    q.click(130, 420); q.say("cat note.txt", "abcfirst")
    q.click(*button(2)); q.key("d"); q.key("y"); time.sleep(1); q.shot("deleted")
    q.click(130, 420); q.say("ls", "my docs")
    q.check("Delete deletes", "note.txt" not in q.screen())
    q.click(*button(2)); q.key("backspace"); time.sleep(0.3); q.shot("root"); q.key("ret"); time.sleep(0.5)     # bin is the first
    for _ in range(3): q.key("pgdn")
    q.key("up"); q.key("ret"); time.sleep(0.5); q.shot("text_program"); q.key("ret")      # wc, before weather
    q.check("a program for the terminal is not started", q.windows() == 2)
    q.key("pgdn"); q.key("pgdn")                        # the last ones: 16 lines are seen
    row = APPS.index("paint.aob") - (len(APPS) - 16)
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
    q.click(*icon("notepad"), 2); time.sleep(1); q.type("x"); time.sleep(0.5)
    q.check("the desktop still reacts", q.windows() == 2)

    q.click(130, 420); q.type("clear\nreboot\n"); time.sleep(2.5); q.key("esc"); time.sleep(1.5); q.shot("reboot")
    q.check("reboot waits for unsaved text", q.wall(900, 600) and q.windows() == 2)
    q.check("and says so", "A program is still open." in q.screen())
    q.key("ctrl-q"); q.key("n"); time.sleep(1.5); q.shot("closed")
    q.check("the text can still be given up", q.windows() == 1)

    q.click(*icon("notepad"), 2); time.sleep(1); q.type("x"); q.click(20, BAR + 12); q.click(60, menu(2)); time.sleep(1.5); q.key("esc"); time.sleep(1); q.shot("restart_asks")
    q.check("Restart in the menu waits for it too", q.wall(900, 600) and q.windows() == 2)
    q.key("ctrl-q"); q.key("n"); time.sleep(1.5)
    q.click(130, 420); q.type("edit a.txt\n"); time.sleep(1); q.click(20, BAR + 12); q.click(60, menu(2)); time.sleep(1.5); q.shot("editor")
    q.check("and for the editor in the terminal", q.wall(900, 600) and q.word("tip_text") == int.from_bytes(b"The ", "little"))
    q.click(130, 420); q.key("esc"); time.sleep(1); q.shot("editor_left")
    q.type("clear\nreboot\n"); time.sleep(2); q.shot("rebooted")
    q.check("then it reboots", not q.wall(900, 600))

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
    q.say("cat a.txt", "\none-two")
    q.drag(*cell(1, 0, 1), *cell(1, 7, 1)); q.shot("terminal"); x, y = cell(1, 0, 1)
    q.check("a drag in the terminal selects", max(q.at(x + 7 * 9 + 5, y - 8)) < 60 and max(q.at(x, y - 8)) > 60)
    q.key("ctrl-c"); q.type("clear\n"); q.type("echo "); q.key("ctrl-v"); q.type("-three\n"); time.sleep(0.5)
    q.check("and it is copied and pasted", "\none-two-three" in q.screen())

    q.say("cat a.txt", "\none-two")
    q.drag(*cell(1, 13, 0), *cell(1, 7, 1)); q.key("ctrl-c"); q.type("clear\n")
    q.key("ctrl-v"); q.wait_for("> cat a.txt", 10); time.sleep(0.5)
    q.check("a pasted command waits for Enter", q.screen().rstrip().endswith("> cat a.txt"))
    q.type("\n"); time.sleep(0.5)
    q.check("which runs it", "\none-two" in q.screen())
    q.type("edit b.txt\n"); time.sleep(0.5); q.key("ctrl-v"); time.sleep(1); q.key("esc"); time.sleep(1)
    q.say("cat b.txt", "\ncat a.txt\none-two")

    q.click(*icon("notepad"), 2); time.sleep(1)
    q.type("0123456789\n")
    for _ in range(6): q.key("ctrl-a"); q.key("ctrl-c"); q.key("right"); q.key("ctrl-v")
    q.key("ctrl-a"); q.key("ctrl-c"); q.key("ctrl-q"); q.key("n")
    for _ in range(40):                                         # a busy computer takes longer to close it
        if q.windows() == 1: break
        time.sleep(0.25)
    time.sleep(1); q.type("edit c.txt\n"); time.sleep(0.5); q.key("ctrl-v"); time.sleep(1); q.settle("pasted"); q.key("esc"); time.sleep(1)
    q.say("wc c.txt", "704")                                    # 64 lines: more than the keys that can wait

    q.say("echo b.txt", "\nb.txt")
    q.drag(*cell(1, 0, 1), *cell(1, 5, 1)); q.key("ctrl-c")
    q.click(*icon("notepad"), 2); time.sleep(1); q.key("ctrl-o"); q.key("ctrl-v"); q.key("ret"); time.sleep(0.5); q.shot("field")
    q.check("a text field takes it too", q.title(1) == "b.txt - Notepad")
