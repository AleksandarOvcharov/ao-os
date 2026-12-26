# AODE - Aleksandar Ovcharov Desktop Environment

Status: done. What was made safe, sorted and polished afterwards: `AODE_NEXT.md`.

AODE is an optional desktop for AO OS: windows, icons, a taskbar and the mouse.
AO OS still boots to the shell and stays complete without it.

## What the user gets

- `aode` in the shell starts the desktop. "Exit to shell" in its menu returns to the same shell session.
- `aode boot on` / `aode boot off` chooses whether it starts by itself after boot. Off by default.
- A desktop with icons, windows that move, resize, minimize and close, a taskbar with a menu and a clock.
- The shell itself in a window, still usable while the desktop runs.
- A flat look, light or dark: a wallpaper in one color of choice, a bar that lets some of it through, smooth 9x18 letters on the bar and in the terminal. No animation.
- It needs a graphics mode. In text mode `aode` says so and does nothing.

## Architecture

The window system is a kernel subsystem, `kernel/aode/`. Applications are ordinary
`.aob` programs in ring 3.

    programs (.aob)     fm, paint, snake, ...
         | int 0x80
    kernel/aode/        windows, input routing, desktop, taskbar
         |
    gfx.c  mouse.c  keyboard.c  process/  fs/

| Folder | Job |
|--------|-----|
| `core/` | `aode.c` start and main loop, `quit.c` leaving, `launch.c` starting programs, `config.c` `/etc/aode.cfg` |
| `draw/` | `canvas.c` drawing into memory, `compose.c` changed areas and the picture on the screen, `shot.c` pictures of the screen, `termfont.c` and `bigfont.c` letters (the first made by `tools/termfont.py`) |
| `wm/` | `window.c` windows and their surfaces, `stack.c` order and focus, `queue.c` keys and events that wait, `frame.c` borders and buttons, `input.c` who gets a key or a click |
| `desktop/` | `desktop.c`, `wallpaper.c`, `popup.c` the desktop and its menu, `icons.c` and `icons_data.c` icons (made by `tools/icons.py`), `taskbar.c` the bar, `menu.c` and `found.c` the start menu and its search, `tray.c` and `calendar.c` the bar's right end, `rest.c` the clock alone |
| `programs/` | `syscalls.c` a program's calls, `termwin.c` the terminals in windows, `termclip.c` copying from them and pasting |

`aode_internal.h` is shared by all of them, `wm/wm.h` by those that work with windows.

Public header: `include/aode.h`. The rest of the kernel asks only `aode_active()`
and calls a few hooks.

### Decisions

1. **Runs as a kernel process.** The shell is PID 0 and must keep running for its
   window to work, so the desktop gets its own process. The cost: a bug in the
   window system can bring the kernel down, which a ring 3 server would not.
2. **The kernel keeps each window's pixels.** Programs draw through system calls
   into their window's surface. Covering and uncovering a window needs no help
   from the program, and no memory is shared with ring 3.
3. **No full-screen back buffer.** Changed areas are put together in strips of 16
   rows and copied to the screen. This avoids flicker and saves 3 MB at 1024x768
   (8 MB at 1920x1080), which matters with 32 MB of RAM.
4. **The drawing calls stay the same.** While AODE runs, `ao_screen`,
   `ao_fill_rect`, `ao_draw_text`, `ao_blit`, `ao_getkey` and `ao_mouse_event`
   mean "my window". The first drawing call of a program that has no window
   opens a 640x480 one, so `paint.aob` and `snake.aob` should work unchanged.
5. **One window per program** in the first version.
6. **Closing a window sends SIGTERM.** A program may catch it to save its work.
   Closing again sends SIGKILL.
7. **The mouse pointer stays in `gfx.c`**, moved by the interrupt, so it does not
   lag when a program is busy.

New system calls:

- `ao_window(title, width, height)`: opens the window with a chosen size, or -1 outside AODE.
- `ao_window_size(&w, &h)`: the size now, after the user resized it.
- `ao_window_title(title)`: another title.
- `ao_clip_set(text, length)`, `ao_clip_get(buffer, max)`: the clipboard, `kernel/lib/clipboard.c`.

## What has to change first

These are gaps in the kernel today, found while planning:

| Gap | Why it matters | Change |
|-----|----------------|--------|
| Kernel processes were never used: only `aob.c` calls `process_create`, always for ring 3 | AODE is one | try it, fix what breaks |
| `pmm` hands out single pages and the heap is 1 MB | a 640x480 surface is 1.2 MB in one piece | `pmm_alloc_pages(n)` / `pmm_free_pages` |
| `/dir/file` does not work: FAT and ramfs look only in the current directory | an icon must start its program wherever the shell is | resolve paths in the VFS |
| The status bar draws every second | it would draw over the desktop | off while AODE runs |
| No Alt key | Alt+Tab, Alt+F4 | scancode table |
| One keyboard buffer, one foreground program | keys go to the focused window | route by focus; the terminal keeps today's rules |
| A panic prints to the terminal | it would be hidden in a window | a panic takes the whole screen back |
| Nothing says whether an `.aob` is a window or a text program | an icon must know where to start it | a bit in the unused `flags` of the AOB header |

## Phases

All eight are done. The programs and how to write one: `AODE_APPS.md`.

Each phase ends with something that runs, is checked in QEMU, and is its own commit(s).

1. **Ground work.** Page ranges, paths in the VFS, the kernel process, Alt.
   Done when: `/bin/x.aob` starts from any directory; the host and QEMU tests pass.
2. **Empty desktop.** `aode` shows a wallpaper and a taskbar with a clock; exit
   returns to the shell; a panic is still readable.
   Done when: 20 starts and exits leave the same amount of free memory.
3. **Windows.** Frames, focus, moving, stacking, close, minimize, resize.
   Done when: overlapping windows move without leaving traces.
4. **Terminal window.** The shell and today's text programs, in 80x25.
   Done when: `ls`, `edit`, a pipe and `fm.aob` work in it.
5. **Programs in windows.** The drawing calls go to windows, `ao_window`, SIGTERM on close.
   Done when: `paint.aob` and `snake.aob` run side by side with the terminal, and
   a program that is killed or crashes leaves no window or memory behind.
6. **Icons and menu.** Desktop icons, double click, the taskbar menu, Alt+Tab.
   Done when: every bundled program starts with the mouse alone.
7. **Desktop programs.** A file manager and a text editor with windows, and a
   settings window for wallpaper color and starting at boot.
8. **Finish.** `aode boot on`, the question in the installer, documentation, a QEMU test in CI.

Phases 1 to 5 are the core. After phase 6 it is a usable desktop.

## Limits of the first version

- The first terminal cannot be closed, only put away: its shell is the machine's, process 0.
- Commands that use the network take turns between terminals, and so do those that read or copy whole files (`cat`, `cp`...).
  `tcp-connect` has one connection for all of them.
- 16 windows at once, fewer if memory runs out; opening one then fails with a message.
- 256 processes and threads in total, the desktop included.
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
- **Drawing from two sides.** The shell, programs and interrupts change surfaces
  while the desktop reads them. The list of changed areas is updated with interrupts off.

## Terminals

A `terminal_t` (`include/terminal.h`) holds everything there is once for each terminal: its text and cursor, the keys that
wait for it, the program in front, and the shell's line and history. Every process has one (`process_t.term`), its
parent's, and `terminal_putchar`, `keyboard_getchar` and the like work on the caller's. The first one is the whole screen
outside the desktop.

The shell of another terminal is a kernel process of its own, and the owner of the window. When it ends, the window goes;
what still runs in the background there prints in the first terminal from then on. A kernel command that keeps something in
a static variable says so in the table in `kernel/shell/core/dispatch.c`, and then runs in one terminal at a time.

Every process also has its own current directory. The filesystem is in it while the process holds `fs_lock()`.
