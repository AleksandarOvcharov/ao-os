# AODE: the desktop's programs

What the user sees of AODE (`kernel/aode/desktop.c`, `taskbar.c`, `icons.c`, `wallpaper.c`, `config.c`)
and the programs made for it. The plan of the whole desktop is in `AODE.md`.

## The desktop

- **Icons**: one click selects, a double click starts the program.
- **Start**: every program from `apps/`, and "Exit to shell". Programs without a window
  are typed into the terminal, which has to be at an empty prompt.
- **Window buttons**: a click brings the window to the front, or minimizes it if it is there already.
- **Maximizing**: the middle button or a double click on the title, the same to go back. Pulling the title
  goes back too. Let go of a window at the left or right edge of the screen and it takes that half, at the top
  everything. Windows with one fixed size (the terminal, snake) do not do this.
- **Start menu**: the programs, then Shut down, Restart and Exit to shell. What is typed also finds files and
  folders by name, on the whole disk; Enter opens the first one.
- **Windows key**: alone it opens the start menu; with D it shows the desktop, and again brings the windows back;
  with L only a large clock stays until a key or a button is pressed. That is not a lock: there is no password.
- **Right button** on the wallpaper: a menu with the terminal, files, the color, a picture of the screen and the clock.
- **Print Screen** saves the desktop as `/screen1.bmp`, or the next free number up to 99.
- **Closing**: the close button and Alt+F4 ask a program to end. Closing again ends it by force,
  unless it took a key or a click in between.
- **Exit to shell** closes every program first. If one stays, for example to ask about unsaved
  text, the desktop stays too. `reboot` and `shutdown` do the same first.
- **Clock**: the time of the CMOS clock, as the computer keeps it. A click opens a calendar: `<` and `>` change
  the month, its name goes back to today.

To give a program an icon, draw it in `tools/icons.py`, run that
(`python tools/icons.py`, needs Pillow and numpy) and add its name in `desktop.c`. The build uses
the made file `icons_data.c` and does not need Python for it.

## The bar

From the left: start ("AO OS"), search, a button for each open window, then language, battery, network,
sound, and the clock with the date. The start menu opens under the pointer and lists every
`.aob` in `/` of the disk, also those you downloaded or copied; it closes when the pointer leaves,
unless it was clicked. Typing while the start menu or the search is open finds
programs by name; Enter starts the chosen one, or searches the web if no program has that name.
Up and Down choose, Esc closes.

The signs at the right show only what the system knows, and a click tells it in words:

- Network: connected means that a DHCP server gave an address. Only cable: there is no Wi-Fi driver.
- Battery: whether the firmware's ACPI tables name one (`kernel/drivers/acpi/battery.c`). How full it
  is needs an AML interpreter, which AO OS does not have.
- Sound: always off, there is no sound driver.
- Language: ENG or БГР. A click or Alt+Shift changes the keyboard to Bulgarian phonetic, with each letter
  on the Latin one that sounds like it (я is Q, в is W, ъ is Y, ж is V, ч is `, ш and щ are [ and ], ю is \).
  The terminal stays English, because its commands are; so programs that use letters as keys (paint, files)
  need ENG, or their buttons and Esc.

## Settings: `/aode.cfg`

    boot=1
    color=2458E8
    dark=0

`boot`: 1 starts the desktop at boot, 0 does not. `color`: the wallpaper, RRGGBB in
hexadecimal: its blend is made from it and a second color that comes from it. `dark`: 1 for dark windows. Other lines are ignored; what is missing has its default (0, 2458E8, 0). The
desktop reads the file every second, so a change is seen at once. The installer asks about
`boot` and writes the file.

## Programs

They also work without the desktop, on the whole screen. Ctrl+Q closes them.

| Program | What it does | Keys |
|---------|--------------|------|
| `files.aob` | opens folders, programs with a window, and other files in notepad; makes folders, renames, copies, moves and deletes | Enter: open, Backspace: up, N: new folder, E: rename, Ctrl+C, Ctrl+X, Ctrl+V: copy, cut, paste, D or Delete: delete, R: refresh |
| `notepad.aob [file]` | edits a text file of up to 256 KB | Ctrl+N, Ctrl+O, Ctrl+S, Shift and arrows or the mouse: select, Ctrl+A: all, Ctrl+C, Ctrl+X, Ctrl+V, Ctrl+Z: undo, Ctrl+F: find, Ctrl+G: next |
| `paint.aob [picture.bmp]` | draws, fills areas, opens and saves pictures | Ctrl+N, Ctrl+O, Ctrl+S, Ctrl+Z: undo or redo, F: fill or pen, + and -: size of the pen, C: clear, Q or Esc: quit |
| `blocks.aob` | a game: pieces fall, full rows go away | arrows: move, turn and lower, Space: drop, P: pause, N: new |
| `todo.aob` | things to do, in `/todo.txt` | type and Enter: add; with nothing typed Enter or Space: tick off, Delete: remove |
| `planner.aob` | a month with notes for each day, in `/planner.txt` | arrows: day, Page Up and Page Down: month, Home: today, type and Enter: add, Delete: remove the chosen note |
| `sheet.aob [file.csv]` | a table of 26 columns and 99 rows with formulas: `+ - * / %`, `SUM AVG MIN MAX COUNT`, `$A$1` | type: write, Enter: change or go down, Tab: right, Ctrl+C, X, V: copy, cut, paste, Ctrl+D: copy the cell above, Ctrl+S: save |
| `weather.aob [city]` | the weather now and for six days, from open-meteo.com; the city is sent there | type a city and Enter, Ctrl+R: ask again |
| `clock.aob [seconds]` | the time, a stopwatch, a timer that beeps | 1, 2, 3 or Tab: which one, Space: start and stop, L: lap, R: reset, + and -: minutes |
| `mines.aob` | minesweeper; a click on a number with enough flags around it opens the rest | the right button or F: flag, arrows and Space, N: new, 1, 2, 3: size |
| `browser.aob [address]` | shows web pages as text, with links and forms | Ctrl+L: address, Tab and Enter: next link and open it, Backspace: back, Ctrl+R: again, Ctrl+S: save, Esc: stop |
| `settings.aob` | wallpaper color, start at boot, dark windows; saved at once | Space: start at boot, D: dark windows |
| `calculator.aob` | works out what is typed or pressed, with `( )` and `%` (200+10% is 220) | Enter: result, Esc: clear, Ctrl+C, Ctrl+V |
| `tasks.aob` | the running programs, their share of the processor and memory, once a second; ends one | Delete: end the program |

The clipboard holds one text of up to 64 KB for all programs; every text field and the terminal take
Ctrl+V. Copy in `files` puts the path of the file or folder there, so it can be pasted into another files window, or as
text into any program. In the terminal Ctrl+V types the first line, and Enter is left to you; Ctrl+C there still stops a program.

Limits: `files` goes 16 folders deep when it copies or deletes, and does not start programs that work in the terminal. `notepad` does not wrap long lines, undoes the last 256 changes,
and shows a tab as one space. `calculator` has numbers of up to 15 digits before the point.
`paint` reads `.bmp` files without compression, up to 1920x1200, and undoes one step if there is memory for it. If the disk is too full to save, the file keeps
its old text and the new text stays in the window: a save needs room for both at once.
Files are UTF-8. If one is not, or has characters that cannot be shown, `notepad` keeps its bytes as
they are. Names of files have only Latin letters.

## The browser

`browser.aob` reads http, https (the certificate is checked) and files (`/page.html`). What is
typed without a dot is looked up with FrogFind, a search page for simple browsers.
It follows redirects, understands UTF-8 and windows-1251, and saves what it cannot show.

Not there: pictures, styles, JavaScript, cookies (so no signing in), forms that use POST,
compressed pages, and letters other than Latin and Cyrillic.
Only the first 1 MB of a page is shown. Some sites refuse simple browsers or are empty without JavaScript.

`apps/html.h` turns a page into rows of text and has no system calls, so `make test-browser`
runs it on the host, also with pages of rubbish. It needs a network card that AO OS knows:
`make run` gives QEMU one.

## Writing a program with a window

Put a `.c` file in `apps/`, include `aoui.h`, and add its name to `WINDOW_APPS` in the
`Makefile`. That makes `aobcompile -w` set `AOB_FLAG_WINDOW`; without the flag the desktop
runs the program in the terminal.

```c
#include "aoui.h"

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
  It leaves out moves of the mouse, unless `ui_moves` is 1. With `ui_every` set to 100 it also gives
  `UI_TICK` once a second.
- `ui_message("Delete it?", "Yes|No")` returns the button's number, or -1 for Esc.
  `ui_ask("Name:", text, sizeof text)` asks for a line of text.
- `ui_field_key(text, sizeof text, key)` is what a key does in a text field, Ctrl+C and Ctrl+V included.
- `ui_list_t` is a list with a scroll bar; see `apps/files.c`.
- `ao_print` goes to the terminal, not to the window.

## Tests

- `make test-aode`: the settings file, icons and taskbar on the host. The picture is in
  `build/aode-host-test.ppm`.
- `make test-qemu-aode`: uses the desktop and the programs with the mouse and the keyboard in
  QEMU, as many parts at the same time as there are processors. Pictures are in `build/qemu-aode/`.
