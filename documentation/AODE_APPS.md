# AODE: the desktop's programs

What the user sees of AODE (`kernel/aode/desktop/`)
and the programs made for it. The plan of the whole desktop is in `AODE.md`.

## The desktop

- **Icons**: one click selects, a double click starts the program.
- **Start**, or Ctrl+Esc: the programs with a window, `fm` (typed into a terminal that waits for a
  command, or a new one), the terminal, "New terminal", and "Exit to shell", "Restart" and "Shut down". The arrows, Enter and
  Esc work in it. The programs that only print something are for the terminal: type their names there.
- If a program does not start, the bar says why for three seconds.
- **Window buttons**: a click brings the window to the front, or minimizes it if it is there already.
- **Moving**: some of the title always stays on the screen, above the bar.
- **Closing**: the close button and Alt+F4 ask a program to end. Closing again ends it by force,
  unless it took a key or a click in between.
- **Exit to shell** closes every program first. If one stays, for example to ask about unsaved
  text, the desktop stays too. `reboot`, `shutdown`, "Restart" and
  "Shut down" do the same first, and the last two do nothing while
  something runs in the terminal.
- **Clock**: the time of the CMOS clock, as the computer keeps it.

To give a program an icon, draw it in `icons.c` and add its name in `desktop.c` (both in `kernel/aode/desktop/`).

## Settings: `/etc/aode.cfg`

    boot=1
    color=008080

`boot`: 1 starts the desktop at boot, 0 does not. `color`: the wallpaper, RRGGBB in
hexadecimal. Other lines are ignored; what is missing has its default (0, 008080). The
desktop reads the file every second, so a change is seen at once. The installer asks about
`boot` and writes the file.

## Programs

All three also work without the desktop, on the whole screen. Ctrl+Q closes them.

| Program | What it does | Keys |
|---------|--------------|------|
| `browser.aob [address]` | shows web pages as text with links and forms, and stays logged in until it is closed; without `http://` in front the address is HTTPS | Tab or Right: the next link or field, Left: the one before, Enter: open it or send the form, Space: tick, or the next in a list, Backspace: back, Ctrl+L: the address, Ctrl+R: load again, Esc: stop |
| `files.aob` | opens folders, programs with a window, and other files in notepad; makes folders, deletes files | Enter: open, Backspace: up, N: new folder, D: delete, R: refresh |
| `notepad.aob [file]` | edits a text file of up to 256 KB | Ctrl+N, Ctrl+O, Ctrl+S; Shift with the arrows, Home and End, or the mouse: select, Ctrl+A: all, Ctrl+C, Ctrl+X, Ctrl+V |
| `settings.aob` | wallpaper color, start at boot; saved at once | Space: start at boot |

**Terminals.** "New terminal" opens another one, with its own shell, history and folder; there is room for eight windows in
all. The first one's close button only puts it away. That of another one ends the program there, and then its shell; while
`edit` is open there it waits, and a key keeps it open.

Limits: `files` deletes only empty folders and does not start programs that work in the terminal. `notepad` does not wrap long lines, has no undo,
and shows a tab as one space. Without the desktop Shift does not select.
New files have one byte per letter (Windows-1251); a UTF-8 file stays UTF-8. One with characters that the page does not
have is shown byte by byte, so that saving it loses nothing. If the disk is too full to save, the file keeps
its old text and the new text stays in the window: a save needs room for both at once.

## Writing a program with a window

Put a `.c` file in `apps/window/` and include `aoui.h`. A program of several files is a folder there
with a `main.c`, like `apps/window/browser/`. The folder makes `aobcompile -w` set `AOB_FLAG_WINDOW`;
programs in `apps/terminal/` do not have the flag, and the desktop runs them in the terminal.
If it needs files, the network or other programs, say so with `AO_NEEDS` (`AOB.md`); this one needs nothing.

```c
#include "aoui.h"

AO_NEEDS(0);

static int clicks;
static ui_button_t button = { 16, 40, 100, "Click" };

static void draw(void) {
    char n[12];
    ao_itoa(clicks, n);
    ao_fill_rect(0, 0, ui_w, ui_h, UI_FACE);
    ao_draw_text(16, 16, n, UI_TEXT, UI_FACE);
    ui_draw_button(&button);
}

void _start(void) {
    if (ui_open("Counter", 200, 100, draw) != 0) ao_exit(1);
    for (;;) {
        draw();
        ui_event_t e;
        ui_wait(&e);
        if (e.type == UI_CLOSE) break;
        if (ui_clicked(&e, &button)) clicks++;
    }
    ao_exit(0);
}
```

- `draw` draws everything for a window of `ui_w` by `ui_h`: it is called again after a resize
  and after a message box.
- `ui_wait` sleeps until a key, a mouse button, the wheel, a new size or a request to close.
  It leaves out moves of the mouse: a program that needs them calls `ao_mouse_event` itself.
- `ui_message("Delete it?", "Yes|No")` returns the button's number, or -1 for Esc.
  `ui_ask("Name:", text, sizeof text)` asks for a line of text.
- `ao_clip_set(text, length)` and `ao_clip_get(buffer, max)` are the clipboard. `ui_drags = 1` makes `ui_wait` give
  the mouse's moves with the left button down, for selecting.
- `ao_window_title(text)` changes the title, `ao_write_file(name, data, length)` saves a whole file and
  keeps the old one if the new one does not fit, and `ao_spawn("\"/my docs/x.aob\" \"a b\"")` takes
  names with spaces in quotes.
- Text has one byte per character, in code page 1251 (`include/cp1251.h`). `cp1251_is_text(key)` is true for what can be
  typed, `cp1251_latin(key)` gives the Latin letter on a key, for letters that are commands, and `utf8_to_cp1251` and
  `cp1251_to_utf8` convert.
- `ui_list_t` is a list with a scroll bar; see `apps/window/files.c`.
- `ao_print` goes to the terminal, not to the window.

## Tests

- `make test-aode`: the settings file, icons, taskbar and menu, and the list of windows, on the host. The picture is in
  `build/aode-host-test.ppm`.
- `make test-qemu-aode`: uses the desktop and the programs with the mouse and the keyboard in
  QEMU, seven parts at the same time. Pictures are in `build/qemu-aode/`.
