/* install.aob: puts AO OS on a disk. It asks where, which file system, and whether that may be erased; the kernel
 * does the work (include/ao/install.h) while this shows how far it is. Without the desktop it has the whole screen. */
#include "aoui.h"
#include "stdio.h"
#include "ao/install.h"

#define W    640
#define H    440
#define SIDE 150                /* the steps on the left */
#define X    (SIDE + 24)
#define ROOM (W - X - 24)
#define TOP  64                 /* the first row */
#define ROW  42

#define SIDE_COLOR 0x1B2A5E
#define SIDE_FAINT 0x8E9CCB
#define FAINT UI_COLOR(0x667085, 0x98A1B5)

enum { DISK, FILES, READY, WORK, DONE, STEPS };
static const char* const steps[STEPS] = { "Disk", "File system", "Check", "Installing", "Restart" };

static const struct { const char *name, *what; } kinds[INSTALL_KINDS] = {
    { "FAT12", "For very small or old disks" },
    { "FAT16", "Other systems can read it. No users" },
    { "FAT32", "The same, for larger disks" },
    { "ext4",  "Files survive a power cut. Has users" },
};

static install_place_t places[INSTALL_MOST];
static int count, place, kind;
static int step, at;            /* at: the chosen row of this step */
static int desktop, understood;
static volatile int result, failed;
static int worker = -1;
static int left;                /* seconds until it restarts by itself */
static int ox, oy;              /* where the installer is on the whole screen */
static ui_button_t back = { 0, 0, 0, "Back" }, next = { 0, 0, 0, "" };

static void text(int x, int y, const char* s, uint32_t color) { ao_draw_text(ox + x, oy + y, s, color, UI_FACE); }

static void size_text(char* out, int max, uint32_t sectors) {
    uint32_t mb = sectors / 2048;
    if (mb < 10240) snprintf(out, (size_t)max, "%u MB", mb);
    else snprintf(out, (size_t)max, "%u GB", mb / 1024);
}

static int fits(int k) { return places[place].fits >> k & 1; }

/* As documentation/INSTALL.md says: FAT16 where it can be, and ext4 on what is too large for that. */
static int recommended(void) { return fits(INSTALL_FAT16) ? INSTALL_FAT16 : fits(INSTALL_EXT4) ? INSTALL_EXT4 : fits(INSTALL_FAT32) ? INSTALL_FAT32 : INSTALL_FAT12; }

/* ── What it looks like ─────────────────────────────────────────────────── */

/* One of the things to choose from; box: something to switch on. */
static void row(int i, const char* name, const char* what, int on, int box, int usable) {
    int y = TOP + i * (ROW + 6);
    ao_fill_rect(ox + X, oy + y, ROOM, ROW, i == at ? UI_SELECT : UI_SHADOW);
    ao_fill_rect(ox + X + 2, oy + y + 2, ROOM - 4, ROW - 4, UI_PAPER);
    ui_box(ox + X + 12, oy + y + 13, 16, 16, 1);
    if (on && box) ao_draw_text(ox + X + 16, oy + y + 13, "x", UI_TEXT, UI_PAPER);
    else if (on) ao_fill_rect(ox + X + 16, oy + y + 17, 8, 8, UI_SELECT);
    ui_text(ox + X + 40, oy + y + 5, name, (ROOM - 48) / 8, usable ? UI_TEXT : FAINT, UI_PAPER);
    ui_text(ox + X + 40, oy + y + 21, what, (ROOM - 48) / 8, FAINT, UI_PAPER);
}

static void draw_disks(void) {
    text(X, 20, "Where should AO OS be installed?", UI_TEXT);
    text(X, 38, "Nothing is written before the last question.", FAINT);
    for (int i = 0; i < count; i++) {
        const install_place_t* p = &places[i];
        char name[80], size[16];
        size_text(size, sizeof size, p->how == INSTALL_FREE_SPACE ? p->sectors : p->disk_sectors);
        snprintf(name, sizeof name, p->how == INSTALL_FREE_SPACE ? "Free space: %s, %s" : p->how == INSTALL_HERE ? "Where AO OS runs now: %s, %s" : "The %s, %s", p->name, size);
        row(i, name, p->how == INSTALL_FREE_SPACE ? "What else is on that disk stays" : p->how == INSTALL_HERE ? "Its files are erased" :
            "Everything on it is ERASED, Windows too", i == at, 0, 1);
    }
}

static void draw_kinds(void) {
    text(X, 20, "How should files be kept there?", UI_TEXT);
    text(X, 38, "If you are not sure, take the recommended one.", FAINT);
    for (int i = 0; i < INSTALL_KINDS; i++) {
        char name[40];
        snprintf(name, sizeof name, "%s%s", kinds[i].name, i == recommended() ? " (recommended)" : "");
        row(i, name, fits(i) ? kinds[i].what : places[place].too_large >> i & 1 ? "The place is too large for it" : "The place is too small for it", i == at, 0, fits(i));
    }
}

static void draw_ready(void) {
    const install_place_t* p = &places[place];
    char line[96], size[16];
    text(X, 20, "Is this right?", UI_TEXT);
    size_text(size, sizeof size, p->sectors);
    snprintf(line, sizeof line, p->how == INSTALL_FREE_SPACE ? "On free space of the %s, %s" : p->how == INSTALL_HERE ? "Over the AO OS that runs now: %s, %s" : "On all of the %s, %s", p->name, size);
    text(X, 38, line, FAINT);
    row(0, "Start the desktop at boot", "Can be changed later in the settings", desktop, 1, 1);
    row(1, p->how == INSTALL_FREE_SPACE ? "Change this disk's partition table" : "Erase what is there", p->how == INSTALL_FREE_SPACE ? "I have a copy of what matters on it" :
        p->how == INSTALL_HERE ? "All files of this AO OS will be gone" : "All files and systems on it will be gone", understood, 1, 1);
    snprintf(line, sizeof line, "File system: %s", kinds[kind].name);
    text(X, TOP + 2 * (ROW + 6) + 10, line, UI_TEXT);
    if (!understood) text(X, TOP + 2 * (ROW + 6) + 34, "Mark the second box to go on.", UI_BAD);
}

/* Only what changes: it is drawn five times a second. */
static void draw_progress(void) {
    static const char* const names[] = { "Boot loader and kernel", "File system", "Programs", "Settings" };
    install_state_t s = { 0, 0 };
    char line[16];
    syscall(SYS_INSTALL, INSTALL_STATE, (uintptr_t)&s, 0);
    for (int i = 0; i < 4; i++) {
        int now = i + INSTALL_BOOT, done = s.stage > now;
        ui_text(ox + X, oy + TOP + 64 + i * 24, done ? "+" : s.stage == now ? ">" : " ", 2, done ? UI_GOOD : UI_SELECT, UI_FACE);
        text(X + 20, TOP + 64 + i * 24, names[i], s.stage >= now ? UI_TEXT : FAINT);
    }
    ui_box(ox + X, oy + TOP + 12, ROOM - 48, 20, 1);
    ao_fill_rect(ox + X + 2, oy + TOP + 14, (ROOM - 52) * s.percent / 100, 16, UI_SELECT);
    snprintf(line, sizeof line, "%3d%%", s.percent);
    text(X + ROOM - 36, TOP + 14, line, UI_TEXT);
}

static void draw_done(void) {
    char line[64];
    text(X, 20, "AO OS is installed.", UI_GOOD);
    if (places[place].how != INSTALL_HERE) text(X, 52, "Take out the stick or disk you started from.", UI_TEXT);
    if (places[place].how == INSTALL_FREE_SPACE) {
        text(X, 76, "If another system starts, choose AO OS or", UI_TEXT);
        text(X, 92, "\"UEFI\" of this disk in the boot menu.", UI_TEXT);
    }
    snprintf(line, sizeof line, "The computer restarts by itself in %d s.  ", left);
    text(X, 124, line, FAINT);
}

static void draw_failed(void) {
    text(X, 20, "AO OS was not installed.", UI_BAD);
    text(X, 52, result == INSTALL_READ_ERROR ? "The disk could not be read." : result == INSTALL_WRITE_ERROR ? "The disk could not be written to, or is full." :
         "The disk is not there any more, or has changed.", UI_TEXT);
    if (result != INSTALL_REFUSED) text(X, 76, "What is on that place now is not complete.", UI_TEXT);
    text(X, 108, "You can try again, or choose another disk.", FAINT);
}

static int can_go(void) { return step == FILES ? fits(at) : step == READY ? understood : 1; }

static void draw_buttons(void) {
    next.label = failed ? "Try again" : step == READY ? "Install" : step == DONE ? "Restart now" : "Next";
    next.w = ui_label_w(next.label) + 16;
    next.x = ox + W - 24 - next.w;
    back.label = step == DISK ? "Cancel" : "Back";
    back.w = ui_label_w(back.label) + 16;
    back.x = next.x - back.w - 8;
    back.y = next.y = oy + H - UI_BUTTON_H - 20;
    if (step == WORK && !failed) return;
    if (step < WORK) ui_draw_button(&back);
    int on = can_go();
    ao_fill_rect(next.x, next.y, next.w, UI_BUTTON_H, on ? UI_SELECT : UI_SHADOW);
    ao_draw_text(next.x + (next.w - ui_places(next.label) * 8) / 2, next.y + 4, next.label, on ? UI_SELECT_TEXT : UI_FACE, on ? UI_SELECT : UI_SHADOW);
}

static void draw(void) {
    ox = (ui_w - W) / 2;
    oy = (ui_h - H) / 2;
    if (ox < 0) ox = 0;
    if (oy < 0) oy = 0;
    if (ui_w > W || ui_h > H) {                 /* around it: all at once would flicker */
        ao_fill_rect(0, 0, ui_w, oy, 0x101830);
        ao_fill_rect(0, oy + H, ui_w, ui_h - oy - H, 0x101830);
        ao_fill_rect(0, oy, ox, H, 0x101830);
        ao_fill_rect(ox + W, oy, ui_w - ox - W, H, 0x101830);
    }
    ao_fill_rect(ox, oy, SIDE, H, SIDE_COLOR);
    ao_draw_text(ox + 20, oy + 20, "Install AO OS", UI_SELECT_TEXT, SIDE_COLOR);
    for (int i = 0; i < STEPS; i++) {
        int y = oy + 68 + i * 30;
        if (i == step) ao_fill_rect(ox, y - 7, SIDE, 30, UI_SELECT);
        ao_draw_text(ox + 20, y, steps[i], i <= step ? UI_SELECT_TEXT : SIDE_FAINT, i == step ? UI_SELECT : SIDE_COLOR);
    }
    ao_fill_rect(ox + SIDE, oy, W - SIDE, H, UI_FACE);
    if (failed) draw_failed();
    else if (step == DISK) draw_disks();
    else if (step == FILES) draw_kinds();
    else if (step == READY) draw_ready();
    else if (step == DONE) draw_done();
    else {
        text(X, 20, "Installing AO OS", UI_TEXT);
        text(X, 38, "Do not switch the computer off.", UI_BAD);
        draw_progress();
    }
    draw_buttons();
}

/* ── What it does ───────────────────────────────────────────────────────── */

static int work(void* none) {
    (void)none;
    result = syscall(SYS_INSTALL, INSTALL_RUN, (uintptr_t)&places[place], (uint64_t)(kind | (desktop ? INSTALL_DESKTOP : 0)));
    failed = 1;                                 /* or it would not have come back */
    return 0;
}

static void look(void) {
    if (worker >= 0) ao_thread_join(worker, 0);
    worker = -1;
    count = syscall(SYS_INSTALL, INSTALL_PLACES, (uintptr_t)places, 0);
    if (count <= 0) {
        ui_message(count < 0 ? "Only root can install AO OS.\nLog in as root, and type: install" : "AO OS did not start from a disk that it can write to.", "Close");
        ao_exit(1);
    }
    step = failed = place = at = understood = 0;
}

static void forward(void) {
    if (!can_go()) return;
    if (failed) { look(); return; }
    if (step == DISK) { place = at; at = recommended(); }
    else if (step == FILES) { kind = at; at = 0; understood = 0; }
    else if (step == READY) {
        at = -1;
        if ((worker = ao_thread_start(work, 0)) < 0) { failed = 1; result = INSTALL_REFUSED; }
        ui_every = 20;
    } else if (step == DONE) { syscall(SYS_INSTALL, INSTALL_RESTART, 0, 0); return; }
    step++;
}

static void backward(void) {
    if (step == DISK) ao_exit(0);
    step--;
    at = step == DISK ? place : kind;
}

/* A row was clicked, or space was pressed on it. */
static void take(int i) {
    at = i;
    if (step == READY && i == 0) desktop = !desktop;
    if (step == READY && i == 1) understood = !understood;
}

/* While it works, and after it. */
static void tick(void) {
    static int since;
    install_state_t s;
    if (failed) { ui_every = 0; draw(); return; }
    if (syscall(SYS_INSTALL, INSTALL_STATE, (uintptr_t)&s, 0) != 0) return;
    if (step == WORK && s.stage != INSTALL_DONE) { draw_progress(); return; }
    if (step == WORK) { step = DONE; since = ao_uptime(); left = 30; draw(); return; }
    left = 30 - (ao_uptime() - since) / 100;
    if (left < 0) left = 0;
    draw_done();
}

AO_NEEDS(AO_DISK);

void _start(void) {
    if (ui_open("Install AO OS", W, H, draw) != 0) ao_exit(1);
    ao_fill_rect(0, 0, ui_w, ui_h, UI_FACE);
    desktop = ui_windowed;
    look();
    for (draw(); ; ) {
        ui_event_t e;
        ui_wait(&e);
        if (e.type == UI_TICK) { tick(); continue; }
        int rows = step == DISK ? count : step == FILES ? INSTALL_KINDS : step == READY ? 2 : 0, asks = step < WORK || failed;
        if (asks && e.type == UI_CLOSE) ao_exit(0);
        if (step == DONE && e.type == UI_CLOSE) forward();
        for (int i = 0; i < rows; i++) if (ui_hit(&e, ox + X, oy + TOP + i * (ROW + 6), ROOM, ROW)) take(i);
        if (step != WORK || failed) {
            if (ui_clicked(&e, &next) || (e.type == UI_KEY && e.key == '\n')) forward();
            else if (step < WORK && (ui_clicked(&e, &back) || (e.type == UI_KEY && (e.key == 27 || e.key == '\b')))) backward();
        }
        if (e.type == UI_KEY && rows) {
            if (e.key == AO_KEY_DOWN && at < rows - 1) at++;
            if (e.key == AO_KEY_UP && at > 0) at--;
            if (e.key == ' ') take(at);
        }
        draw();
    }
}
