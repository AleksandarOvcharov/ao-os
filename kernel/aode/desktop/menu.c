/* The start menu and its search: the programs, files and folders on the disk whose name has what was typed */
#include "bar.h"
#include "found.h"
#include "fs.h"
#include "keyboard.h"
#include "utf8.h"
#include "system.h"
#include "string.h"

#define MENU_X 4
#define MENU_W 250
#define ITEM_H 26
#define EDGE   6
#define MAX_QUERY 80                    /* bytes */

/* Items that are not a program */
enum { WEB = -1, TERMINAL = -2, NEW_TERMINAL = -3, EXIT = -4, RESTART = -5, TURN_OFF = -6 };
static const char* const texts[] = { "Search the web", "Terminal", "New terminal", "Exit to shell", "Restart", "Shut down" };
#define OTHERS 5                        /* of them that are there without a search too */

#define MAX_SHOWN 8                     /* files */
#define A_FILE    1000                  /* an item from here on is a number in files[] */

static int bar_y, is_open, hot;         /* hot: the chosen item, or -1 */
static int files_read;                  /* since the menu was opened */
static int items[MAX_PROGRAMS + MAX_SHOWN + OTHERS], count;      /* numbers in programs[], or one of those above */
static int pinned;                      /* opened by a click or used by a key: it stays when the pointer leaves */
static int was_over;                    /* the pointer was over the start button */
static char query[MAX_QUERY + 1];

static int menu_h(void) { return count * ITEM_H + 2 * EDGE; }
static int menu_y(void) { return bar_y - 4 - menu_h(); }

/* The rest print something and end: without a search they are not shown. */
static int for_menu(const char* name) { return icon_known(name) || strcmp(name, "fm") == 0; }

static void damage(void) {              /* from the old or new top of the menu to the end of the search field */
    aode_damage(MENU_X, menu_y(), MENU_W, menu_h());
    aode_damage(0, bar_y, SEARCH_X + SEARCH_W, TASKBAR_HEIGHT);
}

static void find(void) {
    char typed[MAX_QUERY + 1];                  /* a program is found in either keyboard language */
    int n = 0;
    uint32_t u;
    for (const char* q = query; *q; ) { q += utf8_next(q, UTF8_MAX, &u); n += utf8_put((uint32_t)key_latin((int)u), typed + n); }
    typed[n] = '\0';
    if (is_open) damage();
    count = 0;
    for (int first = 1; first >= 0; first--)    /* those that begin with it are first */
        for (int i = 0; i < program_count && (count + OTHERS + 1) * ITEM_H + 2 * EDGE + 4 <= bar_y; i++) {
            char name[MAX_NAME + 1];
            short_name(name, i);
            if (has(name, typed) && begins(name, typed) == first && (query[0] || for_menu(name))) items[count++] = i;
        }
    if (query[0] && !files_read) files_read = read_files();
    for (int first = 1, shown = 0; query[0] && first >= 0; first--)
        for (int i = 0; i < file_count && shown < MAX_SHOWN && (count + OTHERS + 1) * ITEM_H + 2 * EDGE + 4 <= bar_y; i++) {
            const char* name = last_name(files[i].path);
            if ((!has(name, query) && !has(name, typed)) || (begins(name, query) || begins(name, typed)) != first) continue;
            items[count++] = A_FILE + i;
            shown++;
        }
    for (int item = TERMINAL; item >= TURN_OFF; item--) if (has(texts[-item - 1], typed)) items[count++] = item;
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

void menu_show(int on) {
    if (!on) menu_close();
    else if (!is_open) open(1);
    else pinned = 1;
}

/* A click on the start button: the menu that the pointer had opened stays now, one that stayed closes. */
void menu_press_start(void) { menu_show(!is_open || !pinned); }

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
            const char* by = opener(items[i] - A_FILE);
            if (!by || !icon_draw(c, MENU_X + 12, y + 1, by, 24)) icon_draw(c, MENU_X + 12, y + 1, by ? "terminal" : "program", 24);
            strcpy(name, last_name(files[items[i] - A_FILE].path));
            name[utf8_bytes(name, (int)strlen(name), (MENU_W - 52) / 9)] = '\0';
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
    const char* q = query;
    size_t n;
    if (item == EXIT) aode_quit();
    else if (item == RESTART || item == TURN_OFF) aode_quit_then(item == RESTART ? system_reboot : system_shutdown);
    else if (item == TERMINAL) termwin_show();
    else if (item == NEW_TERMINAL) termwin_new();
    else if (item == WEB) {
        strcpy(line, FS_BIN "browser.aob \"");
        for (n = strlen(line); *q; q++) if (*q != '"') line[n++] = *q;     /* one word, whatever is in it */
        strcpy(line + n, "\"");
        aode_launch(line);
    } else if (item >= A_FILE) {
        const char* by = opener(item - A_FILE);
        line[0] = '\0';
        if (by) { strcpy(line, FS_BIN); strcat(line, by); strcat(line, ".aob "); }
        strcat(line, "\"");                     /* the path may have spaces */
        strcat(line, files[item - A_FILE].path);
        strcat(line, "\"");
        aode_launch(line);
    } else {
        strcpy(line, FS_BIN);
        strcat(line, programs[item]);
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

int menu_key(int key) {
    if (!is_open) return 0;
    pinned = 1;
    int n = (int)strlen(query);
    if (key >= KEY_UP + KEY_SHIFT && key <= KEY_DELETE + KEY_SHIFT) key -= KEY_SHIFT;
    if (key == 27) menu_close();
    else if (key == '\n' || key == '\r') choose(hot < 0 ? 0 : hot);
    else if (key == KEY_UP || key == KEY_DOWN) {
        hot = key == KEY_DOWN ? (hot + 1) % count : hot <= 0 ? count - 1 : hot - 1;
        damage();
    } else if (key == '\b' && n) { query[n - utf8_before(query, n)] = '\0'; find(); }
    else if (utf8_is_text((uint32_t)key) && n + UTF8_MAX <= MAX_QUERY) { query[n + utf8_put((uint32_t)key, query + n)] = '\0'; find(); }
    return 1;
}
