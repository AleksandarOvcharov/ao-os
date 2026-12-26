/* tasks.aob: what is running, how much of the processor and the memory it uses. Delete or the button ends a program. */
#include "aoui.h"

#define MAX 256         /* as many as there can be */
#define TOP 92

static ao_process_t now[MAX], before[MAX];
static int count, count_before;
static ao_usage_t usage, usage_before;
static char label[] = "End program";
static ui_button_t button = { 0, 0, 0, label };

/* Of one process since the last look, in percent. */
static int share(const ao_process_t* p) {
    uint64_t all = usage.now - usage_before.now;
    for (int i = 0; i < count_before; i++)
        if (before[i].pid == p->pid && all) return (int)(((p->cpu - before[i].cpu) * 100 + all / 2) / all);
    return 0;
}

static int add(char* out, int n, const char* s, int width, int to_right) {
    int bytes = utf8_bytes(s, (int)ao_strlen(s), width), len = utf8_count(s, bytes);
    for (int i = len; to_right && i < width; i++) out[n++] = ' ';
    for (int i = 0; i < bytes; i++) out[n++] = s[i];
    for (int i = len; !to_right && i < width; i++) out[n++] = ' ';
    return n;
}

static void row(int i, char* out) {
    char number[16];
    int wide = (ui_w - 16 - UI_BAR) / 8 - 30, n;
    if (wide > 60) wide = 60;
    if (wide < 8) wide = 8;
    n = add(out, 0, now[i].name, wide, 0);
    ao_itoa((int)now[i].pid, number);
    n = add(out, n, number, 6, 1);
    ao_itoa(share(&now[i]), number);
    ao_strcpy(number + ao_strlen(number), " %");
    n = add(out, n, number, 9, 1);
    ao_itoa((int)now[i].memory_kb, number);
    ao_strcpy(number + ao_strlen(number), " KB");
    n = add(out, n, now[i].system ? "system" : number, 13, 1);
    out[n] = '\0';
}

static ui_list_t list = { .text = row };

static void look(void) {
    uint32_t chosen = list.at < count ? now[list.at].pid : 0;
    for (int i = 0; i < count; i++) before[i] = now[i];
    count_before = count;
    usage_before = usage;
    count = ao_processes(now, MAX, &usage);
    if (count < 0) count = 0;
    list.count = count;
    for (int i = 0; i < count; i++) if (now[i].pid == chosen) list.at = i;
    ui_list_clamp(&list);
}

/* A name, a bar that is filled up to percent, and text after it. */
static void meter(int y, const char* name, int percent, const char* text) {
    int x = 96, w = ui_w - x - 8 * 19;
    if (percent > 100) percent = 100;
    ui_text(8, y, name, 10, UI_TEXT, UI_FACE);
    if (w > 10) {
        ui_box(x, y, w, 16, 1);
        ao_fill_rect(x + 1, y + 1, (w - 2) * percent / 100, 14, UI_SELECT);
    }
    ui_text(ui_w - 8 * 18, y, text, 17, UI_TEXT, UI_FACE);
}

static void draw(void) {
    char text[40];
    int busy = 0, total = (int)(usage.memory_kb / 1024), used = (int)((usage.memory_kb - usage.free_kb) / 1024);
    for (int i = 0; i < count; i++) busy += share(&now[i]);
    ao_fill_rect(0, 0, ui_w, TOP, UI_FACE);
    ao_fill_rect(0, ui_h - 42, ui_w, 42, UI_FACE);
    ao_fill_rect(0, TOP, 6, ui_h - TOP, UI_FACE);
    ao_fill_rect(ui_w - 6, TOP, 6, ui_h - TOP, UI_FACE);
    ao_itoa(busy > 100 ? 100 : busy, text);
    ao_strcpy(text + ao_strlen(text), " %");
    meter(10, "Processor", busy, text);
    ao_itoa(used, text);
    ao_strcpy(text + ao_strlen(text), " of ");
    ao_itoa(total, text + ao_strlen(text));
    ao_strcpy(text + ao_strlen(text), " MB");
    meter(36, "Memory", total ? used * 100 / total : 0, text);

    list.x = 6;
    list.y = TOP;
    list.w = ui_w - 12;
    list.h = ui_h - TOP - 42;
    char head[128];
    int wide = (ui_w - 16 - UI_BAR) / 8 - 30, n;
    if (wide > 60) wide = 60;
    if (wide < 8) wide = 8;
    n = add(head, 0, "Name", wide, 0);
    n = add(head, n, "PID", 6, 1);
    n = add(head, n, "Processor", 11, 1);
    n = add(head, n, "Memory", 11, 1);
    head[n] = '\0';
    ui_text(12, TOP - 20, head, (ui_w - 20) / 8, UI_TEXT, UI_FACE);
    ui_draw_list(&list);
    button.w = ui_label_w(label);
    button.x = ui_w - button.w - 8;
    button.y = ui_h - 33;
    ui_draw_button(&button);
}

static void end_chosen(void) {
    char text[96] = "End ";
    if (!count) return;
    ao_process_t p = now[list.at];
    if (p.system) { ui_message("This is a part of the system.", "OK"); return; }
    ao_strcpy(text + 4, p.name);
    ao_strcpy(text + ao_strlen(text), "?\nWhat is not saved is lost.");
    if (ui_message(text, "End|Cancel") != 0) return;
    if (ao_end_process((int)p.pid) != 0) ui_message("It has already ended.", "OK");
    ao_sleep_ticks(10);
    look();
}

AO_NEEDS(AO_START);

void _start(void) {
    if (ui_open("Tasks", 440, 380, draw) != 0) ao_exit(1);
    ui_every = 100;                             /* once a second */
    look();
    ao_sleep_ticks(20);                         /* the shares need two looks */
    look();
    for (;;) {
        draw();
        ui_event_t e;
        ui_wait(&e);
        if (e.type == UI_CLOSE) break;
        if (e.type == UI_TICK) look();
        else if (ui_clicked(&e, &button) || (e.type == UI_KEY && e.key == AO_KEY_DELETE)) end_chosen();
        else ui_list_event(&list, &e);
    }
    ao_exit(0);
}
