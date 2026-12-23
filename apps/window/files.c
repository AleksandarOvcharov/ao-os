/* files.aob: the desktop's file manager. Double click or Enter: open. Backspace: the folder above.
 * N: new folder. D: delete (asks first). R: read the folder again. */
#include "aoui.h"
#include "aob.h"

#define MAX_FILES 512
#define TOP 58                      /* the buttons and the folder's name */

static ao_dirent_t files[MAX_FILES];
static char cwd[256];
static ui_button_t buttons[5];
static int nbuttons;

static void row(int i, char* out) {
    char size[12];
    int name_w = (ui_w - 16 - UI_BAR) / 8 - 12, n = 0;
    if (name_w > 200) name_w = 200;
    for (const char* p = files[i].name; *p && n < name_w; p++) out[n++] = *p;
    while (n < name_w) out[n++] = ' ';
    if (files[i].is_dir) ao_strcpy(size, "<folder>");
    else ao_itoa((int)files[i].size, size);
    for (int k = (int)ao_strlen(size); k < 10; k++) out[n++] = ' ';
    ao_strcpy(out + n, size);
}

static ui_list_t list = { .text = row };

static void draw(void) {
    list.x = 6;
    list.y = TOP;
    list.w = ui_w - 12;
    list.h = ui_h - TOP - 6;
    ao_fill_rect(0, 0, ui_w, TOP, UI_FACE);
    ao_fill_rect(0, TOP, 6, ui_h - TOP, UI_FACE);
    ao_fill_rect(ui_w - 6, TOP, 6, ui_h - TOP, UI_FACE);
    ao_fill_rect(0, ui_h - 6, ui_w, 6, UI_FACE);
    for (int i = 0; i < nbuttons; i++) ui_draw_button(&buttons[i]);
    ui_text(8, 36, cwd, (ui_w - 16) / 8, UI_TEXT, UI_FACE);
    ui_draw_list(&list);
}

/* Folders first, then by name. */
static int before(const ao_dirent_t* a, const ao_dirent_t* b) {
    if (a->is_dir != b->is_dir) return a->is_dir > b->is_dir;
    return ao_strcmp(a->name, b->name) < 0;
}

static void load(void) {
    int n;
    list.count = 0;
    while (list.count < MAX_FILES
        && (n = ao_readdir_n((uint32_t)list.count, files + list.count, MAX_FILES - list.count < 64 ? MAX_FILES - list.count : 64)) > 0)
        list.count += n;
    for (int i = 1; i < list.count; i++) {
        ao_dirent_t f = files[i];
        int j = i;
        for (; j > 0 && before(&f, &files[j - 1]); j--) files[j] = files[j - 1];
        files[j] = f;
    }
    if (ao_getcwd(cwd, sizeof cwd) < 0) ao_strcpy(cwd, "?");
    ui_list_clamp(&list);
}

static void go(const char* folder) {
    if (ao_chdir(folder) != 0) { ui_message("This folder cannot be opened.", "OK"); return; }
    list.at = list.top = list.clicked = 0;
    load();
}

/* Programs that ended are cleared away at once, so they do not hold a place among the processes. */
static void on_child(int sig) { (void)sig; while (ao_waitpid(-1, 0, 1) > 0) {} }

/* cmd and the chosen file's whole path, in quotes: it may have spaces. */
static void start(const char* cmd) {
    char line[256];
    size_t n = ao_strlen(cmd), dir = ao_strlen(cwd), name = ao_strlen(files[list.at].name);
    if (n + dir + name + 4 > sizeof line) { ui_message("The path is too long.", "OK"); return; }
    ao_strcpy(line, cmd);
    line[n++] = '"';
    ao_strcpy(line + n, cwd);
    n += dir;
    if (line[n - 1] != '/') line[n++] = '/';
    ao_strcpy(line + n, files[list.at].name);
    ao_strcpy(line + n + name, "\"");
    int pid = ao_spawn(line);
    if (pid < 0) ui_message("The program could not be started.", "OK");
    else if (!ui_windowed) ao_waitpid(pid, 0, 0);       /* it has the screen until it ends */
}

static int is_program(const char* name) {
    size_t n = ao_strlen(name);
    return n > 4 && (ao_strcmp(name + n - 4, ".aob") == 0 || ao_strcmp(name + n - 4, ".AOB") == 0);
}

static void open_chosen(void) {
    const char* name = files[list.at].name;
    if (files[list.at].is_dir) { go(name); return; }
    if (!is_program(name)) { start("/bin/notepad.aob "); return; }

    aob_header_t h;
    int fd = ao_open(name), n = ao_read(fd, (char*)&h, sizeof h);
    ao_close(fd);
    if (n != (int)sizeof h || h.magic != AOB_MAGIC) ui_message("This is not a program.", "OK");
    else if (!(h.flags & AOB_FLAG_WINDOW)) ui_message("This program works in the terminal:\ntype its name there.", "OK");
    else start("");
}

static void delete_chosen(void) {
    char text[128] = "Delete ";
    if (!list.count) return;
    ao_strcpy(text + 7, files[list.at].name);
    ao_strcpy(text + ao_strlen(text), "?");
    if (ui_message(text, "Yes|No") != 0) return;
    if (files[list.at].is_dir) {
        if (ao_rmdir(files[list.at].name) != 0) ui_message("The folder could not be deleted.\nIt must be empty.", "OK");
    } else if (ao_unlink(files[list.at].name) != 0) ui_message("It could not be deleted.", "OK");
    load();
}

static void new_folder(void) {
    char name[32] = "";
    if (!ui_ask("Name of the new folder:", name, sizeof name)) return;
    if (ao_mkdir(name) != 0) ui_message("The folder could not be made.", "OK");
    load();
}

AO_NEEDS(AO_READ | AO_WRITE | AO_START | AO_NET);      /* the last one for the browser, which it can start */

void _start(void) {
    static char labels[] = "Up|New folder|Delete|Refresh";
    if (ui_open("Files", 480, 360, draw) != 0) ao_exit(1);
    ao_signal(SIGCHLD, on_child);
    nbuttons = ui_row(buttons, 5, 6, 6, labels);
    load();

    for (;;) {
        draw();
        ui_event_t e;
        ui_wait(&e);
        if (e.type == UI_CLOSE) break;
        int key = e.type == UI_KEY ? e.key | 0x20 : 0, button = -1;
        for (int i = 0; i < nbuttons; i++) if (ui_clicked(&e, &buttons[i])) button = i;
        if (button == 0 || (e.type == UI_KEY && e.key == '\b')) go("..");
        else if (button == 1 || cp1251_latin(key) == 'n') new_folder();
        else if (button == 2 || cp1251_latin(key) == 'd') delete_chosen();
        else if (button == 3 || cp1251_latin(key) == 'r') load();
        else if (ui_list_event(&list, &e)) open_chosen();
    }
    ao_exit(0);
}
