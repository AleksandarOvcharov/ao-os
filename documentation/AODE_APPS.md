# AODE: the desktop's programs

What the user sees of AODE (`kernel/aode/desktop.c`, `taskbar.c`, `icons.c`, `config.c`)
and the programs made for it. The plan of the whole desktop is in `AODE.md`.

## The desktop

- **Icons**: one click selects, a double click starts the program.
- **Start**: every program from `apps/`, and "Exit to shell". Programs without a window
  are typed into the terminal, which has to be at an empty prompt.
- **Window buttons**: a click brings the window to the front, or minimizes it if it is there already.
- **Clock**: the time of the CMOS clock, as the computer keeps it.

To give a program an icon, draw it in `icons.c` and add its name in `desktop.c`.

## Settings: `/aode.cfg`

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
| `files.aob` | opens folders, programs with a window, and other files in notepad; makes folders, deletes files | Enter: open, Backspace: up, N: new folder, D: delete, R: refresh |
| `notepad.aob [file]` | edits a text file of up to 256 KB | Ctrl+N, Ctrl+O, Ctrl+S |
| `settings.aob` | wallpaper color, start at boot; saved at once | Space: start at boot |

Limits: `files` cannot delete folders (there is no system call for it) and does not start
programs that work in the terminal. `notepad` does not wrap long lines, has no selection or
clipboard, and shows a tab as one space. It writes straight into the file, so a full disk can
leave the file cut short; the text stays in the window.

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
  It leaves out moves of the mouse: a program that needs them calls `ao_mouse_event` itself.
- `ui_message("Delete it?", "Yes|No")` returns the button's number, or -1 for Esc.
  `ui_ask("Name:", text, sizeof text)` asks for a line of text.
- `ui_list_t` is a list with a scroll bar; see `apps/files.c`.
- `ao_print` goes to the terminal, not to the window.

## Tests

- `make test-aode`: the settings file, icons and taskbar on the host. The picture is in
  `build/aode-host-test.ppm`.
- `make test-qemu-aode`: uses the desktop and the programs with the mouse and the keyboard in
  QEMU, five parts at the same time. Pictures are in `build/qemu-aode/`.

## Requests to agent 1

1. **Closing twice kills a program that said no.** `window_ask_close()` sets `closing` for good.
   If the user answers "Cancel" to notepad's question and closes the window again much later, it
   gets SIGKILL and the text is lost. Please forget `closing` after a while, for example when the
   program takes a key or a mouse event.
2. **"Exit to shell" gives programs one second**, too little to answer notepad's question: unsaved
   text is lost. It could refuse to exit while a window stays open after SIGTERM.
3. **`aode_set_boot()` can lose its change.** The desktop reads `/aode.cfg` every second into the
   same `aode_config`. Please hold `fs_lock()` from the load to the save.
4. **A system call to delete an empty folder** (`fs_rmdir` exists), for `files`.
5. **`[INFO] Process created` is printed over the shell's prompt** each time the desktop starts a program.
6. **`AO_KEY_PAGEUP` and `AO_KEY_PAGEDOWN` in `ao.h`** (0x84, 0x85). `aoui.h` has its own for now.
7. **`icon_draw()` in `aode_internal.h`.** `desktop.c` and `icons.c` each declare it now.
8. In `kernel/syscall/gfx.c` the include of `aode.h` and the first line of `sys_getkey()` are there twice.
