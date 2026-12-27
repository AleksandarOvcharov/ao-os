# AODE - Aleksandar Ovcharov Desktop Environment

AODE is an optional desktop for AO OS: windows, icons, a taskbar and the mouse.
AO OS still boots to the shell and stays complete without it. This document is about how it works inside; how to
use it, and how to write programs for it, is in [AODE_APPS.md](AODE_APPS.md).

## What the user gets

- `aode` in the shell starts the desktop. "Exit to shell" in its menu returns to the same shell session.
- `aode boot on` / `aode boot off` chooses whether it starts by itself after boot. Off by default.
- A desktop with icons, windows that move, resize, minimize and close, a taskbar with a menu and a clock.
- The shell itself in a window, still usable while the desktop runs.
- A flat look, light or dark: a wallpaper in one color of choice, a bar that lets some of it through, smooth 9x18 letters on the bar and in the terminal. No animation.
- It needs a graphics mode. In text mode `aode` says so and does nothing.

## Architecture

The desktop is a program in ring 3, `/bin/aode.aob`. The kernel keeps only what has to outlive it.

    programs (.aob)     files, paint, snake, ...          aode.aob  the desktop: pictures, frames, bar, clicks
         | their own window                                  | SYS_DESKTOP, the whole screen, all keys
    ------------------------------------- int 0x80 -------------------------------------
    kernel/window/      pixels of the windows, keys that wait, terminals, start and end of the desktop
         |
    gfx.c  mouse.c  keyboard.c  process/  fs/

The desktop, `apps/desktop/aode/`:

| Folder | Job |
|--------|-----|
| (itself) | `main.c` start and main loop, `sys.c` what it asks of the kernel |
| `core/` | `launch.c` starting programs, `quit.c` leaving, `bootmenu.c` the boot menu, which this program also is |
| `draw/` | `compose.c` changed areas and the picture on the screen, `shot.c` pictures of the screen, `letters.c`, `termfont.c` and `bigfont.c` letters (the fonts are made by `tools/termfont.py`) |
| `wm/` | `window.c` places and sizes, `stack.c` order and focus, `frame.c` borders and buttons, `inside.c` what is in a window, `input.c` who gets a key or a click, `terminals.c` copying, pasting and commands in terminals |
| `desktop/` | `desktop.c`, `wallpaper.c`, `popup.c` the desktop and its menu, `icons.c` and `icons_data.c` icons (made by `tools/icons.py`), `taskbar.c` the bar, `menu.c` and `found.c` the start menu and its search, `tray.c` and `calendar.c` the bar's right end, `rest.c` the clock alone |

`aode_internal.h` is shared by all of them, `wm/wm.h` by those that work with windows. `sys.h` is replaced in the host tests.

The kernel's part, `kernel/window/`:

| File | Job |
|------|-----|
| `bootmenu.c` | starts the boot menu, and keeps the chosen resolution |
| `desktop.c` | starts the desktop, waits for its end, and starts it again after a crash |
| `calls.c` | `SYS_DESKTOP`, what only the desktop may ask; described in `include/ao/desktop.h` |
| `window.c`, `queue.c` | each window's pixels, what changed in them, and the keys and events that wait for its program |
| `program.c`, `canvas.c`, `textfont.c` | what a program asks for its own window. The desktop is built with the last two as well |
| `terminal.c` | the terminals in windows |
| `config.c` | `/etc/aode.cfg` |

Public header: `include/aode.h`. The rest of the kernel asks only `aode_active()`
and calls a few hooks.

100 times a second the desktop takes the keys and mouse events, asks which windows there are and what changed in them
(`DESK_WINDOWS`), draws that, and tells the kernel where a window has moved to. A window it does not know is new, and one
that is missing in the answer is gone. So a desktop that starts again needs nothing from the one before.

### Decisions

1. **The desktop is a program, the windows are the kernel's.** A bug in the desktop ends only the desktop. The kernel
   starts it again, and the programs with their unsaved work are still there; only the places of the windows are forgotten.
   One that ends within 10 seconds is not started again: the programs are ended and the terminal gets the screen.
   The terminals stay in the kernel, as the shell does.
2. **The kernel keeps each window's pixels.** Programs draw through system calls
   into their window's surface. Covering and uncovering a window needs no help
   from the program, and no memory is shared with ring 3.
3. **No full-screen back buffer.** Changed areas are put together in strips of 16
   rows and copied to the screen. This avoids flicker and saves 3 MB at 1024x768
   (8 MB at 1920x1080), which matters with 32 MB of RAM.
4. **The drawing calls stay the same.** While AODE runs, `ao_screen`,
   `ao_fill_rect`, `ao_draw_text`, `ao_blit`, `ao_getkey` and `ao_mouse_event`
   mean "my window". The first drawing call of a program that has no window
   opens a 640x480 one, so programs work with and without the desktop.
5. **One window per program.**
6. **Closing a window sends SIGTERM.** A program may catch it to save its work.
   Closing again sends SIGKILL.
7. **The mouse pointer stays in `gfx.c`**, moved by the interrupt, so it does not
   lag when a program is busy.

Calls that only make sense with a window:

- `ao_window(title, width, height)`: opens the window with a chosen size, or -1 outside AODE.
- `ao_window_size(&w, &h)`: the size now, after the user resized it.
- `ao_window_title(title)`: another title.
- `ao_clip_set(text, length)`, `ao_clip_get(buffer, max)`: the clipboard, `kernel/lib/clipboard.c`.

## Limits

- The first terminal cannot be closed, only put away: its shell is the machine's, process 0.
- Commands that use the network take turns between terminals, and so do those that read or copy whole files (`cat`, `cp`...).
  `tcp-connect` has one connection for all of them.
- 16 windows at once, fewer if memory runs out; opening one then fails with a message.
- 256 processes and threads in total; the desktop takes two, itself and the one that waits for its end.
- Latin and Cyrillic letters only: other characters are kept, but not seen.
- The search knows the first 250 files and folders of the disk, and paths of up to 63 letters.
- The battery sign says only whether there is one; only HD Audio makes sound.
- No drag and drop. Pictures are `.bmp` only. The clipboard holds text only. In the terminal the mouse selects while the shell
  or the editor is in front, not while a program is: its mouse events are the program's.
- A program that is busy without sleeping holds the processor for 50 ms at a
  time. The desktop does not wait for that: it runs as soon as it wakes.

## Risks

- **Memory.** 17 MB of 32 MB are free after boot at 1024x768. Large windows are the main cost.
- **Speed on real hardware.** Checked only in QEMU so far.
- **Pauses.** A program's drawing turns interrupts off, for 64 rows at a time: under 0.6 ms at
  1920x1080 in QEMU. All at once it was 2.7 ms for a filled window, and 15 ms for resizing one.
- **Drawing from two sides.** The shell, programs and interrupts change windows between two pictures of the desktop,
  so a picture may show half of a change for 10 ms. What changed is noted with interrupts off, and never lost.
- **All rights.** The desktop may do what its user may, and so may the programs it starts, less what each of them gives up.

## Terminals

A `terminal_t` (`include/terminal.h`) holds everything there is once for each terminal: its text and cursor, the keys that
wait for it, the program in front, and the shell's line and history. Every process has one (`process_t.term`), its
parent's, and `terminal_putchar`, `keyboard_getchar` and the like work on the caller's. The first one is the whole screen
outside the desktop.

The shell of another terminal is a kernel process of its own, and the owner of the window. When it ends, the window goes;
what still runs in the background there prints in the first terminal from then on. A kernel command that keeps something in
a static variable says so in the table in `kernel/shell/core/dispatch.c`, and then runs in one terminal at a time.

Every process also has its own current directory. The filesystem is in it while the process holds `fs_lock()`.
