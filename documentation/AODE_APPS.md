# AODE: the desktop's programs

How to use the desktop and its programs, and how to write a program with a window. How the desktop works inside is in
[AODE.md](AODE.md).

## The desktop

- **Icons**: one click selects, a double click starts the program.
- **Start**, the Windows key or Ctrl+Esc: the programs with a window, `fm` (typed into a terminal that waits for a
  command, or a new one), the terminal, "New terminal", "Exit to shell", "Restart" and "Shut down". The arrows, Enter and
  Esc work in it. It also opens while the pointer is over the button.
- **Search**: a click on the field or typing while the menu is open. It finds programs, in either keyboard language, and
  files and folders on the disk by name; what is neither goes to the browser, as an address or as words to look for.
- **The right button** on the desktop opens a small menu.
- **The right end of the bar**: the letters of the keyboard (a click changes them), battery, network, sound (a click opens a line that sets the volume), and the clock.
  A click on a sign says it in words, one on the clock opens a calendar.
- If a program does not start, the same place says why.
- **Window buttons** on the bar: a click brings the window to the front, or minimizes it if it is there already.
- **Moving**: some of the title always stays on the screen, above the bar. A window let go at the left or right edge takes
  that half of the screen, at the top all of it, as does a double click on the title or the middle button; pulling the title
  or another double click gives the old size back.
- **Win+D** shows the desktop and brings the windows back. **Win+L** leaves only the clock until a key or a click; it does
  not lock anything.
- **Print Screen** saves a picture of the screen as `/user/screen1.bmp`, `screen2.bmp` and so on.
- **Closing**: the close button and Alt+F4 ask a program to end. Closing again ends it by force,
  unless it took a key or a click in between.
- **Exit to shell** closes every program first. If one stays, for example to ask about unsaved
  text, the desktop stays too. `reboot`, `shutdown`, "Restart" and
  "Shut down" do the same first, and the last two do nothing while
  something runs in the terminal.

To give a program an icon, add it to `tools/icons.py`, which writes `icons_data.c`, and its name to `desktop.c` (both in
`apps/desktop/aode/desktop/`).

## Settings: `/etc/aode.cfg`

    boot=1
    color=2458E8
    dark=0

`boot`: 1 starts the desktop at boot, 0 does not. `color`: the wallpaper, RRGGBB in
hexadecimal. Other lines are ignored; what is missing has its default (0, 2458E8, 0). `dark`: 1 gives
windows dark colors. The desktop reads the file every second, so a change is seen at once. The installer asks about
`boot` and writes the file.

## Programs

They also work without the desktop, on the whole screen. Ctrl+Q closes them.

| Program | What it does | Keys |
|---------|--------------|------|
| `blocks.aob` | falling blocks | arrows, Space: drop, P: pause, N or Enter: again |
| `browser.aob [address or words]` | looks for words with frogfind.com, shows web pages as text with links and forms, and stays logged in until it is closed; without `http://` in front the address is HTTPS | Tab or Right: the next link or field, Left: the one before, Enter: open it or send the form, Space: tick, or the next in a list, Backspace: back, Ctrl+L: the address, Ctrl+C: copy it, Ctrl+R: load again, Esc: stop |
| `calculator.aob` | whole and decimal numbers, brackets | type a sum and Enter, Ctrl+C: copy the result |
| `clock.aob [seconds]` | clock, stopwatch, and a timer that beeps | 1, 2, 3: which one, Space: start and stop, R: reset, + and -: the timer |
| `files.aob [folder]` | opens folders, programs with a window, pictures in paint, `.csv` in sheet and other files in notepad; makes, renames, copies, moves and deletes files and whole folders | Enter: open, Backspace: up, N: new folder, E: rename, Ctrl+C, Ctrl+X, Ctrl+V: copy, cut, paste, D: delete, R: refresh |
| `install.aob` | installs AO OS, see [INSTALL.md](INSTALL.md) | arrows, Space: mark a box, Enter: go on, Esc: back |
| `mines.aob` | minesweeper in three sizes | 1, 2, 3: the size, right button: a flag |
| `notepad.aob [file]` | edits a text file of up to 256 KB | Ctrl+N, Ctrl+O, Ctrl+S; Shift with the arrows, Home and End, or the mouse: select, Ctrl+A: all, Ctrl+C, Ctrl+X, Ctrl+V, Ctrl+Z: undo, Ctrl+F: find, Ctrl+G: the next one |
| `paint.aob [file]` | draws, fills, opens and saves `.bmp` files | F: fill, C: clear, Ctrl+Z: undo, Ctrl+O, Ctrl+S |
| `planner.aob` | a month, and what is written for each day; kept in `/user/planner.txt` | type and Enter, arrows: the day, Delete |
| `settings.aob` | wallpaper color, dark windows, start at boot; saved at once | Space: start at boot |
| `sheet.aob [file]` | a table with formulas (`=sum(b1:b9)*2`), saved as `.csv` | type into a cell, Enter, Tab, arrows, Ctrl+S |
| `snake.aob` | the game | arrows, Enter: again |
| `tasks.aob` | the programs that run, with their processor time and memory; ends one | Delete: end the chosen one |
| `todo.aob` | things to do, kept in `/user/todo.txt` | type and Enter, Space: done, Delete |
| `weather.aob [city]` | the weather now and for six days, from open-meteo.com; asks only for a city that was typed or remembered | type a city and Enter, Ctrl+R: again |

**Terminals.** "New terminal" opens another one, with its own shell, history and folder; there is room for 16 windows in
all. The first one's close button only puts it away. That of another one ends the program there, and then its shell; while
`edit` is open there it waits, and a key keeps it open.

Limits: `files` does not start programs that work in the terminal. `notepad` does not wrap long lines, undoes the last 256 changes, but not an undo,
and shows a tab as one space. Without the desktop Shift does not select.
New files are UTF-8; an old one in Windows-1251 stays as it was. If the disk is too full to save, the file keeps
its old text and the new text stays in the window: a save needs room for both at once.

## Writing a program with a window

Put a `.c` file in `apps/window/` and include `aoui.h`. A program of several files is a folder there
with a `main.c`, like `apps/window/browser/`. The folder makes `aobcompile -w` set `AOB_FLAG_WINDOW`;
programs in `apps/terminal/` do not have the flag, and the desktop runs them in the terminal.
If it needs files, the network or other programs, say so with `AO_NEEDS` ([rights](PROGRAMMING.md#rights)); this one needs nothing.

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
- Text is UTF-8 (`include/utf8.h`, which `ao.h` brings along). A key is the number of its character; 0x80 to 0x9F are special keys such as
  `AO_KEY_UP`. `utf8_is_text(key)` is true for what can be typed, `utf8_put` writes a character, `utf8_next` reads one, and
  `key_latin(key)` gives the Latin letter on a key, for letters that are commands.
- `ui_list_t` is a list with a scroll bar; see `apps/window/files/main.c`.
- `UI_FACE`, `UI_TEXT` and the like follow the dark setting; `UI_COLOR(light, dark)` does it for a color of your own.
- `ui_every = 100` makes `ui_wait` give a `UI_TICK` every 100 hundredths of a second. `ui_moves = 1` gives all moves of the mouse.
- `ao_sound(frames, count)` plays 48000 frames of two 16-bit numbers a second, together with what other programs play; `ao_sound_wait` waits until
  all was heard and `ao_volume` sets how loud it is (`include/ao/sound.h`). `ao_beep` uses the same when there is HD Audio.
- `ao_time`, `ao_beep(hz, hundredths)`, `ao_rename`, `ao_disk`, `ao_processes`, `ao_end_process` and `ao_dark` are in `include/ao/`.
- `ao_print` goes to the terminal, not to the window.

## Tests

- `make test-aode`: the settings file, icons, taskbar and menu, the list of windows and the kernel's part of them, on the host. The picture is in
  `build/aode-host-test.ppm`.
- `make test-apps`: what the programs work out: sums, tables, pictures, days, games, the weather's answers.
- `make test-qemu-aode`: uses the desktop and the programs with the mouse and the keyboard in
  QEMU, as many parts at the same time as there are processors but one. Pictures are in `build/qemu-aode/`.
