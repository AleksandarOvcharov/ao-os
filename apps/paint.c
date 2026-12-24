/* paint.aob [picture.bmp]: draw with the mouse, open and save pictures. The left button paints, or fills an area.
 * Ctrl+N, Ctrl+O, Ctrl+S: new, open, save. Ctrl+Z: undo the last thing, or do it again. C: clear, F: fill or pen,
 * + and -: the size of the pen, Q or Esc: quit. */
#include "aoui.h"
#include "bmp.h"

#define TOP   68                        /* the buttons and the colors */
#define MAX_W 1920
#define MAX_H 1200
#define BACK  0x101820
#define ROWS  8                         /* rows of the picture sent to the window at once */

static const uint32_t colors[] = {
    0xFFFFFF, 0xFF5555, 0xFFAA00, 0xFFFF55, 0x55FF55, 0x55FFFF, 0x5555FF, 0xFF55FF, 0x000000,
    0xA8B0BC, 0x606874, 0x8B4A2B, 0xB01030, 0x107030, 0x1040A0, 0x602090, BACK,
};
#define NCOLORS (int)(sizeof colors / sizeof colors[0])
static const int sizes[] = { 1, 3, 5, 9, 17, 33 };

static uint8_t* pic;                    /* w * h times blue, green, red */
static uint8_t* before;                 /* the same before the last change, or 0: not enough memory */
static uint32_t held_bytes;             /* the heap */
static int w, h, chosen, filling, dirty, can_undo, thick = 2;
static char name[256];
static char size_label[] = "Size 5 ";
static ui_button_t buttons[8];
static int nbuttons;

static uint8_t* at(int x, int y) { return pic + ((size_t)y * (size_t)w + (size_t)x) * 3; }

/* A part of the picture into the window. */
static void show(int x0, int y0, int x1, int y1) {
    static uint32_t part[ROWS * MAX_W];
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > w) x1 = w;
    if (x1 > ui_w) x1 = ui_w;
    if (y1 > h) y1 = h;
    if (y1 > ui_h - TOP) y1 = ui_h - TOP;
    if (x0 >= x1) return;
    for (int y = y0; y < y1; y += ROWS) {
        int n = y1 - y < ROWS ? y1 - y : ROWS, k = 0;
        for (int r = 0; r < n; r++)
            for (const uint8_t* p = at(x0, y + r), * end = at(x1, y + r); p < end; p += 3) part[k++] = p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16;
        ao_blit(x0, TOP + y, x1 - x0, n, part);
    }
}

static int color_x(int i) { return 6 + i * 30; }

static void draw_bar(void) {
    ao_fill_rect(0, 0, ui_w, TOP, UI_FACE);
    size_label[5] = (char)(sizes[thick] > 9 ? '0' + sizes[thick] / 10 : '0' + sizes[thick]);
    size_label[6] = (char)(sizes[thick] > 9 ? '0' + sizes[thick] % 10 : ' ');
    buttons[5].label = filling ? "Fill" : "Pen";
    for (int i = 0; i < nbuttons; i++) ui_draw_button(&buttons[i]);
    for (int i = 0; i < NCOLORS; i++) {
        ao_fill_rect(color_x(i), 36, 28, 28, i == chosen ? UI_SELECT : UI_FACE);
        ao_fill_rect(color_x(i) + 2, 38, 24, 24, UI_SHADOW);
        ao_fill_rect(color_x(i) + 3, 39, 22, 22, colors[i]);
    }
}

static void draw(void) {
    draw_bar();
    if (ui_w > w) ao_fill_rect(w, TOP, ui_w - w, ui_h - TOP, UI_SHADOW);
    if (ui_h - TOP > h) ao_fill_rect(0, TOP + h, ui_w, ui_h - TOP - h, UI_SHADOW);
    show(0, 0, w, h);
}

static void keep(void) {
    if (before) ao_memcpy(before, pic, (size_t)w * (size_t)h * 3);
    can_undo = before != 0;
    dirty = 1;
}

static void undo(void) {
    if (!can_undo) return;
    for (size_t i = 0, n = (size_t)w * (size_t)h * 3; i < n; i++) { uint8_t old = before[i]; before[i] = pic[i]; pic[i] = old; }
    dirty = 1;
    show(0, 0, w, h);
}

static void clear(void) {
    for (uint8_t* p = pic, * end = at(0, h); p < end; p += 3) { p[0] = BACK & 255; p[1] = BACK >> 8 & 255; p[2] = BACK >> 16; }
}

/* Room for a picture of this size. 0, or -1 and everything is as it was. */
static int resize(int new_w, int new_h) {
    static uint8_t* start;
    uint32_t bytes = (uint32_t)(new_w * new_h * 3);
    if (!start) start = ao_sbrk(0);
    for (int copies = 2; copies > 0; copies--) {
        if (ao_sbrk((long)bytes * copies - (long)held_bytes) == (void*)-1) continue;
        held_bytes = bytes * (uint32_t)copies;
        pic = start;
        before = copies == 2 ? start + bytes : 0;
        w = new_w;
        h = new_h;
        can_undo = 0;
        return 0;
    }
    return -1;
}

static int new_picture(void) {
    int new_w = ui_w < 64 ? 64 : ui_w > MAX_W ? MAX_W : ui_w, new_h = ui_h - TOP < 64 ? 64 : ui_h - TOP > MAX_H ? MAX_H : ui_h - TOP;
    if (resize(new_w, new_h) != 0) return -1;
    clear();
    name[0] = '\0';
    dirty = 0;
    return 0;
}

/* ── Files ──────────────────────────────────────────────────────────────── */

static uint8_t buffer[65536];

/* Reads until the buffer has n bytes or the file ends. */
static int read_all(int fd, uint8_t* out, int n) {
    int got = 0, r;
    while (got < n && (r = ao_read(fd, (char*)out + got, (uint32_t)(n - got))) > 0) got += r;
    return got;
}

static void open_picture(const char* file) {
    static bmp_t b;
    int fd = ao_open(file);
    if (fd < 0) { ui_message("There is no such file.", "OK"); return; }
    int n = read_all(fd, buffer, BMP_START);
    if (bmp_read(&b, buffer, n, MAX_W, MAX_H) != 0) ui_message("This is not a picture that paint can read.\nIt opens .bmp files.", "OK");
    else if (resize(b.w, b.h) != 0) ui_message("The picture is too big for the memory.", "OK");
    else {
        clear();
        ao_seek(fd, (long)b.data, 0);
        int fits = (int)(sizeof buffer / b.row), missing = 0;
        for (int y = 0; y < h && !missing; y += fits) {
            int rows = h - y < fits ? h - y : fits, got = read_all(fd, buffer, rows * (int)b.row) / (int)b.row;
            for (int i = 0; i < got; i++) bmp_unpack(&b, buffer + (uint32_t)i * b.row, at(0, b.from_top ? y + i : h - 1 - y - i));
            missing = got < rows;
        }
        if (file != name) ao_strcpy(name, file);
        dirty = 0;
        if (missing) ui_message("The end of the picture is missing.", "OK");
    }
    ao_close(fd);
}

static int write_picture(const char* file) {
    uint32_t row = (uint32_t)(w * 3 + 3) / 4 * 4;
    int fits = (int)(sizeof buffer / row), ok = 1;
    bmp_write_head(buffer, w, h);
    if (ao_write_file(file, buffer, BMP_HEAD) != 0) return -1;
    int fd = ao_open_mode(file, AO_O_APPEND);
    if (fd < 0) return -1;
    for (int y = h; y > 0 && ok; ) {
        int n = 0;
        while (n < fits && y > 0) {
            uint8_t* out = buffer + (uint32_t)n++ * row;
            ao_memcpy(out, at(0, --y), (size_t)w * 3);
            for (uint32_t i = (uint32_t)w * 3; i < row; i++) out[i] = 0;
        }
        ok = ao_fwrite(fd, (const char*)buffer, (uint32_t)n * row) == n * (int)row;
    }
    ao_close(fd);
    return ok ? 0 : -1;
}

/* 1 if it is saved. */
static int save(void) {
    char file[256];
    ao_strcpy(file, name);
    if (!ui_ask("Save the picture as:", file, sizeof file - 4)) return 0;
    size_t n = ao_strlen(file);
    if (n < 5 || file[n - 4] != '.') ao_strcpy(file + n, ".bmp");
    int there = ao_strcmp(file, name) != 0 ? ao_open(file) : -1;
    if (there >= 0) {
        ao_close(there);
        if (ui_message("There is a file with this name.\nReplace it?", "Yes|No") != 0) return 0;
    }
    if (write_picture(file) != 0) { ui_message("It could not be saved.\nThe disk may be full.", "OK"); return 0; }
    ao_strcpy(name, file);
    dirty = 0;
    return 1;
}

static int may_lose(void) {
    if (!dirty) return 1;
    int answer = ui_message("Save the picture first?", "Yes|No|Cancel");
    return answer == 1 || (answer == 0 && save());
}

static void ask_open(void) {
    char file[256] = "";
    if (may_lose() && ui_ask("Open the picture:", file, sizeof file)) open_picture(file);
}

/* ── Drawing ────────────────────────────────────────────────────────────── */

static void put(uint8_t* p, uint32_t c) { p[0] = (uint8_t)c; p[1] = (uint8_t)(c >> 8); p[2] = (uint8_t)(c >> 16); }

static void dot(int x, int y) {
    int s = sizes[thick], r = s / 2;
    for (int dy = -r; dy <= r; dy++)
        for (int dx = -r; dx <= r; dx++)
            if ((s < 9 || dx * dx + dy * dy <= r * r + r / 2) && x + dx >= 0 && x + dx < w && y + dy >= 0 && y + dy < h) put(at(x + dx, y + dy), colors[chosen]);
}

/* From the last place to this one: a fast mouse gives only a few places. */
static void line(int x0, int y0, int x, int y) {
    int dx = x - x0, dy = y - y0, r = sizes[thick] / 2;
    int far = dx < 0 ? -dx : dx, down = dy < 0 ? -dy : dy, steps = far > down ? far : down;
    for (int i = 0; i <= steps; i++) dot(steps ? x0 + dx * i / steps : x0, steps ? y0 + dy * i / steps : y0);
    show((x0 < x ? x0 : x) - r, (y0 < y ? y0 : y) - r, (x0 > x ? x0 : x) + r + 1, (y0 > y ? y0 : y) + r + 1);
}

/* The area of one color around (x, y), a row at a time. */
static void fill(int x, int y) {
    static int todo[20000];
    uint8_t* p = at(x, y);
    uint32_t old = p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16, now = colors[chosen];
    int n = 0;
    if (old == now) return;
#define SAME(x, y) (at(x, y)[0] == (uint8_t)old && at(x, y)[1] == (uint8_t)(old >> 8) && at(x, y)[2] == (uint8_t)(old >> 16))
    todo[n++] = y * w + x;
    while (n) {
        int here = todo[--n];
        x = here % w;
        y = here / w;
        if (!SAME(x, y)) continue;
        while (x > 0 && SAME(x - 1, y)) x--;
        for (int up = 0, down = 0; x < w && SAME(x, y); x++) {
            put(at(x, y), now);
            int a = y > 0 && SAME(x, y - 1), b = y < h - 1 && SAME(x, y + 1);
            if (a && !up && n < 20000) todo[n++] = (y - 1) * w + x;
            if (b && !down && n < 20000) todo[n++] = (y + 1) * w + x;
            up = a;
            down = b;
        }
    }
#undef SAME
    show(0, 0, w, h);
}

static void set_size(int i) {
    if (i < 0) i = 0;
    if (i >= (int)(sizeof sizes / sizeof sizes[0])) i = (int)(sizeof sizes / sizeof sizes[0]) - 1;
    thick = i;
}

void _start(void) {
    static char labels[] = "New|Open|Save|Undo|Clear|Fill|Size 17";
    if (ui_open("Paint", 640, 480, draw) != 0) ao_exit(1);
    nbuttons = ui_row(buttons, 8, 6, 6, labels);
    buttons[6].label = size_label;
    if (new_picture() != 0) { ui_message("Not enough memory.", "OK"); ao_exit(1); }

    char file[256] = "";                    /* a name with spaces comes in pieces */
    for (int i = 1, n = 0; i < ao_argc(); i++) {
        if (i > 1) file[n++] = ' ';
        ao_strcpy(file + n, ao_argv(i));
        n += (int)ao_strlen(ao_argv(i));
    }
    if (file[0]) open_picture(file);

    draw();
    for (int lastx = 0, lasty = 0;;) {
        ui_event_t e;
        ui_wait(&e);
        int key = e.type == UI_KEY ? e.key : 0, button = -1, all = 1;
        for (int i = 0; i < nbuttons; i++) if (ui_clicked(&e, &buttons[i])) button = i;
        if (e.type == UI_CLOSE || key == 27 || (key | 32) == 'q') { if (may_lose()) break; }
        else if (button == 0 || key == UI_CTRL('n')) { if (may_lose()) new_picture(); }
        else if (button == 1 || key == UI_CTRL('o')) ask_open();
        else if (button == 2 || key == UI_CTRL('s')) save();
        else if (button == 3 || key == UI_CTRL('z')) { undo(); all = 0; }
        else if (button == 4 || (key | 32) == 'c') { keep(); clear(); }
        else if (button == 5 || (key | 32) == 'f') { filling = !filling; draw_bar(); all = 0; }
        else if (button == 6) { set_size((thick + 1) % (int)(sizeof sizes / sizeof sizes[0])); draw_bar(); all = 0; }
        else if (key == '+' || key == '=' || key == '-') { set_size(thick + (key == '-' ? -1 : 1)); draw_bar(); all = 0; }
        else if (ui_hit(&e, 0, TOP, ui_w, ui_h - TOP)) {
            int x = e.mouse.x, y = e.mouse.y - TOP;
            all = 0;
            if (!filling) { keep(); ui_moves = 1; line(x, y, x, y); }
            else if (x < w && y < h) { keep(); fill(x, y); }
            lastx = x;
            lasty = y;
        } else if (ui_moves && e.type == UI_MOUSE) {
            all = 0;
            if (e.mouse.type != AO_MOUSE_WHEEL) line(lastx, lasty, e.mouse.x, e.mouse.y - TOP);
            lastx = e.mouse.x;
            lasty = e.mouse.y - TOP;
            if (e.mouse.type == AO_MOUSE_RELEASED) ui_moves = 0;
        } else {
            for (int i = 0; i < NCOLORS; i++) if (ui_hit(&e, color_x(i), 36, 28, 28)) { chosen = i; draw_bar(); }
            all = e.type == UI_RESIZE;
        }
        if (all) draw();
    }
    ao_exit(0);
}
