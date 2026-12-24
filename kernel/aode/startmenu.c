/* The start menu and its search: the programs, files and folders on the disk whose name has what was typed */
#include "bar.h"
#include "fs.h"
#include "keyboard.h"
#include "letters.h"
#include "string.h"

#define MENU_X 4
#define MENU_W 250
#define ITEM_H 26
#define EDGE   6
#define MAX_PROGRAMS 100
#define MAX_NAME 28                     /* with ".aob" */
#define MAX_QUERY 40

enum { WEB = -1, TURN_OFF = -2, RESTART = -3, EXIT = -4 };      /* items that are not a program */
static const char* const texts[] = { "Search the web", "Shut down", "Restart", "Exit to shell" };

static char programs[MAX_PROGRAMS][MAX_NAME + 1];       /* "snake.aob", sorted */
static int program_count;

/* What else the disk has, as "/folder/name": folders first find what is in them, so they are here too */
#define MAX_FILES_FOUND 250
#define MAX_PATH  64
#define MAX_SHOWN 8
#define A_FILE    1000                  /* an item from here on is a number in files[] */
static struct { char path[MAX_PATH]; int folder; } files[MAX_FILES_FOUND];
static int file_count, files_read;      /* read: since the menu was opened */
static int bar_y, is_open, hot;         /* hot: the chosen item, or -1 */
static int items[MAX_PROGRAMS + MAX_SHOWN + 3], count;      /* numbers in programs[], or one of those above */
static int pinned;                      /* opened by a click or used by a key: it stays when the pointer leaves */
static int was_over;                    /* the pointer was over the start button */
static char query[MAX_QUERY + 1];

static int menu_h(void) { return count * ITEM_H + 2 * EDGE; }
static int menu_y(void) { return bar_y - 4 - menu_h(); }

static int begins(const char* s, const char* part) {
    while (*part && (*s | 32) == (*part | 32)) { s++; part++; }
    return !*part;
}

static int has(const char* s, const char* part) {
    while (*s && !begins(s, part)) s++;
    return *s || !*part;
}

/* Programs with an icon first: the others work in the terminal, and there may not be room for all. */
static int before(const char* a, const char* b) {
    char name[2][MAX_NAME + 1];
    strcpy(name[0], a);
    strcpy(name[1], b);
    for (int i = 0; i < 2; i++) name[i][strlen(name[i]) - 4] = '\0';
    int first = icon_known(name[0]);
    return first != icon_known(name[1]) ? first : strcmp(a, b) < 0;
}

/* Reads which programs the disk has now: what was downloaded or copied is there too. */
static void read_programs(void) {
    fs_file_info_t* files;
    int n;
    if (!fs_try_lock()) return;                 /* the disk is busy: those of the last time, then */
    if (fs_list(&files, &n) == 0) {
        program_count = 0;
        for (int i = 0; i < n && program_count < MAX_PROGRAMS; i++) {
            int len = (int)strlen(files[i].name), at = program_count;
            if (files[i].is_directory || len < 5 || len > MAX_NAME || !begins(files[i].name + len - 4, ".aob")) continue;
            for (; at > 0 && before(files[i].name, programs[at - 1]); at--) strcpy(programs[at], programs[at - 1]);
            strcpy(programs[at], files[i].name);
            program_count++;
        }
    }
    fs_unlock();
}

static const char* last_name(const char* path) {
    const char* name = path;
    for (; *path; path++) if (*path == '/') name = path + 1;
    return name;
}

static void read_folder(const char* folder) {
    fs_file_info_t* list;
    int n;
    size_t len = strlen(folder);
    if (fs_chdir(len ? folder : "/") != 0 || fs_list(&list, &n) != 0) return;
    for (int i = 0; i < n && file_count < MAX_FILES_FOUND; i++) {
        size_t own = strlen(list[i].name);
        if (!list[i].used && !list[i].is_directory) continue;
        if (list[i].name[0] == '.' || len + own + 2 > MAX_PATH) continue;
        if (!list[i].is_directory && own > 4 && begins(list[i].name + own - 4, ".aob")) continue;
        strcpy(files[file_count].path, folder);
        strcat(files[file_count].path, "/");
        strcat(files[file_count].path, list[i].name);
        files[file_count++].folder = list[i].is_directory;
    }
}

/* All files and folders; files[] is also the list of folders still to be looked into. */
static void read_files(void) {
    char back[FS_MAX_FILENAME];
    if (!fs_try_lock()) return;
    fs_cwd_into(back, sizeof back);
    file_count = 0;
    read_folder("");
    for (int i = 0; i < file_count; i++) if (files[i].folder) read_folder(files[i].path);
    fs_chdir(back);
    fs_unlock();
    files_read = 1;
}

static void short_name(char out[MAX_NAME + 1], int item) {
    strcpy(out, programs[item]);
    out[strlen(out) - 4] = '\0';                /* without ".aob" */
}

/* The program that opens a file or folder. */
static const char* opener(int i) {
    size_t n = strlen(files[i].path);
    return files[i].folder ? "files" : n > 4 && begins(files[i].path + n - 4, ".bmp") ? "paint" : n > 4 && begins(files[i].path + n - 4, ".csv") ? "sheet" : "notepad";
}

static void damage(void) {              /* from the old or new top of the menu to the end of the search field */
    aode_damage(MENU_X, menu_y(), MENU_W, menu_h());
    aode_damage(0, bar_y, SEARCH_X + SEARCH_W, TASKBAR_HEIGHT);
}

static void find(void) {
    char typed[MAX_QUERY + 1];                  /* a program is found in either keyboard language */
    int n = 0;
    for (; query[n]; n++) typed[n] = layout_latin(query[n]);
    typed[n] = '\0';
    if (is_open) damage();
    count = 0;
    for (int first = 1; first >= 0; first--)    /* those that begin with it are first */
        for (int i = 0; i < program_count && (count + 4) * ITEM_H + 2 * EDGE + 4 <= bar_y; i++) {
            char name[MAX_NAME + 1];
            short_name(name, i);
            if (has(name, typed) && begins(name, typed) == first) items[count++] = i;
        }
    if (query[0] && !files_read) read_files();
    for (int first = 1, shown = 0; query[0] && first >= 0; first--)
        for (int i = 0; i < file_count && shown < MAX_SHOWN && (count + 4) * ITEM_H + 2 * EDGE + 4 <= bar_y; i++) {
            const char* name = last_name(files[i].path);
            if ((!has(name, query) && !has(name, typed)) || (begins(name, query) || begins(name, typed)) != first) continue;
            items[count++] = A_FILE + i;
            shown++;
        }
    for (int item = TURN_OFF; item >= EXIT; item--) if (has(texts[-item - 1], typed)) items[count++] = item;
    if (!count) items[count++] = WEB;
    hot = query[0] ? 0 : -1;
    damage();
}

void menu_init(int y) { bar_y = y; is_open = was_over = 0; query[0] = '\0'; }
int menu_is_open(void) { return is_open; }
const char* menu_query(void) { return query; }

void menu_close(void) {
    if (!is_open) return;
    damage();
    is_open = 0;
    query[0] = '\0';
}

static void open(int stays) {
    read_programs();
    files_read = 0;
    find();
    is_open = 1;
    pinned = stays;
}

void menu_toggle(void) {
    if (!is_open) open(1);
    else if (pinned) menu_close();
    else pinned = 1;                            /* the pointer had opened it: now it stays */
}

/* The pointer over the start button opens the menu, and it closes when the pointer leaves both. */
static void hover(int x, int y) {
    int over = x < START_W && y >= bar_y;
    if (over && !was_over && !is_open) open(0);
    was_over = over;
    if (is_open && !pinned && !over && (x >= MENU_X + MENU_W || y < menu_y() || (y >= bar_y && x >= SEARCH_X + SEARCH_W))) menu_close();
}

void menu_draw(canvas_t* c) {
    if (!is_open) return;
    canvas_tint(c, MENU_X, menu_y(), MENU_W, menu_h(), C_BAR, 244);
    for (int i = 0; i < count; i++) {
        int y = menu_y() + EDGE + i * ITEM_H;
        char name[MAX_PATH];
        if (i == hot) canvas_fill(c, MENU_X + EDGE, y, MENU_W - 2 * EDGE, ITEM_H, C_BAR_LIT);
        if (items[i] < 0) {
            if (i && items[i] != WEB && items[i - 1] >= 0) canvas_fill(c, MENU_X + EDGE, y, MENU_W - 2 * EDGE, 1, C_BAR_LIT);
            if (items[i] == WEB) icon_draw(c, MENU_X + 12, y + 1, "browser", 24);
            strcpy(name, texts[-items[i] - 1]);
        } else if (items[i] >= A_FILE) {
            icon_draw(c, MENU_X + 12, y + 1, opener(items[i] - A_FILE), 24);
            strcpy(name, last_name(files[items[i] - A_FILE].path));
            name[(MENU_W - 52) / 9] = '\0';
        } else {
            short_name(name, items[i]);
            if (!icon_draw(c, MENU_X + 12, y + 1, name, 24)) icon_draw(c, MENU_X + 12, y + 1, "terminal", 24);
        }
        canvas_letters(c, MENU_X + 46, y + 4, name, C_BAR_TEXT);
    }
}

static void choose(int i) {
    char line[MAX_PATH + 40];
    int item = items[i];
    if (item == EXIT) aode_quit();
    else if (item == RESTART || item == TURN_OFF) aode_power(item == TURN_OFF);
    else if (item == WEB) {
        strcpy(line, "/browser.aob ");
        strcat(line, query);
        aode_launch(line);
    } else if (item >= A_FILE) {
        strcpy(line, "/");
        strcat(line, opener(item - A_FILE));
        strcat(line, ".aob ");
        strcat(line, files[item - A_FILE].path);
        aode_launch(line);
    } else {
        line[0] = '/';
        strcpy(line + 1, programs[item]);
        aode_launch(line);
    }
    menu_close();
}

static int item_at(int x, int y) {
    int i = y - menu_y() - EDGE;
    return x < MENU_X || x >= MENU_X + MENU_W || i < 0 || i >= count * ITEM_H ? -1 : i / ITEM_H;
}

int menu_mouse(const mouse_event_t* e) {
    if (e->type == MOVED) hover(e->x, e->y);
    if (!is_open || e->y >= bar_y) return 0;
    int i = item_at(e->x, e->y), inside = e->x >= MENU_X && e->x < MENU_X + MENU_W && e->y >= menu_y();
    if (e->type == MOVED && i >= 0 && i != hot) { hot = i; damage(); }
    if (e->type == PRESSED && !inside) { menu_close(); return 0; }      /* and the click does its work there */
    if (e->type == PRESSED && e->button == 1 && i >= 0) choose(i);
    return inside;
}

int menu_key(uint8_t key) {
    if (!is_open) return 0;
    pinned = 1;
    size_t n = strlen(query);
    key = keyboard_plain(key);
    if (key == 27) menu_close();
    else if (key == '\n' || key == '\r') choose(hot < 0 ? 0 : hot);
    else if (key == KEY_UP || key == KEY_DOWN) {
        hot = key == KEY_DOWN ? (hot + 1) % count : hot <= 0 ? count - 1 : hot - 1;
        damage();
    } else if (key == '\b' && n) { query[n - 1] = '\0'; find(); }
    else if (letter_key(key) && n < MAX_QUERY) { query[n] = (char)key; query[n + 1] = '\0'; find(); }
    return 1;
}
