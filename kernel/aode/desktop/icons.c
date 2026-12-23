/* The desktop's icons, one character per pixel:
 * ' ' see-through, 'X' black, '.' white, 'g' grey, 'd' dark grey, 'b' blue,
 * 'r' red, 'n' green, 'y' yellow, 'o' brown */
#include "../aode_internal.h"
#include "string.h"

#define SIZE 32

static uint32_t color_of(char c) {
    switch (c) {
        case 'X': return 0x000000;
        case '.': return 0xFFFFFF;
        case 'g': return C_FACE;
        case 'd': return C_SHADOW;
        case 'b': return 0x0000C0;
        case 'r': return 0xE00000;
        case 'n': return 0x00C000;
        case 'y': return 0xFFE060;
        case 'o': return 0xC08040;
        default:  return NO_COLOR;
    }
}

static const char* const files[SIZE] = {
    "                                ",
    "                                ",
    "                                ",
    "                                ",
    "                                ",
    "   XXXXXXXXXXXX                 ",
    "   XyyyyyyyyyyX                 ",
    "   XyyyyyyyyyyX                 ",
    " XXXyyyyyyyyyyXXXXXXXXXXXXXXXXX ",
    " X............................X ",
    " X.yyyyyyyyyyyyyyyyyyyyyyyyyyyX ",
    " X.yyyyyyyyyyyyyyyyyyyyyyyyyyyX ",
    " X.yyyyyyyyyyyyyyyyyyyyyyyyyyyX ",
    " X.yyyyyyyyyyyyyyyyyyyyyyyyyyyX ",
    " X.yyyyyyyyyyyyyyyyyyyyyyyyyyyX ",
    " X.yyyyyyyyyyyyyyyyyyyyyyyyyyyX ",
    " X.yyyyyyyyyyyyyyyyyyyyyyyyyyyX ",
    " X.yyyyyyyyyyyyyyyyyyyyyyyyyyyX ",
    " X.yyyyyyyyyyyyyyyyyyyyyyyyyyyX ",
    " X.yyyyyyyyyyyyyyyyyyyyyyyyyyyX ",
    " X.yyyyyyyyyyyyyyyyyyyyyyyyyyyX ",
    " X.yyyyyyyyyyyyyyyyyyyyyyyyyyyX ",
    " X.yyyyyyyyyyyyyyyyyyyyyyyyyyyX ",
    " X.yyyyyyyyyyyyyyyyyyyyyyyyyyyX ",
    " X.yyyyyyyyyyyyyyyyyyyyyyyyyyyX ",
    " X.yyyyyyyyyyyyyyyyyyyyyyyyyyyX ",
    " X.dddddddddddddddddddddddddddX ",
    " XXXXXXXXXXXXXXXXXXXXXXXXXXXXXX ",
    "                                ",
    "                                ",
    "                                ",
    "                                ",
};

static const char* const notepad[SIZE] = {
    "                                ",
    "        XX  XX  XX  XX  XX      ",
    "        gX  gX  gX  gX  gX      ",
    "     XXXgXXXgXXXgXXXgXXXgXX     ",
    "     XbbXXbbXXbbXXbbXXbbXXX     ",
    "     XbbbbbbbbbbbbbbbbbbbbX     ",
    "     XbbbbbbbbbbbbbbbbbbbbX     ",
    "     XbbbbbbbbbbbbbbbbbbbbX     ",
    "     X....................X     ",
    "     X....................X     ",
    "     X....................X     ",
    "     X..dddddddddddddddd..X     ",
    "     X....................X XX  ",
    "     X....................XXyX  ",
    "     X..dddddddddddddddd..XyX   ",
    "     X....................XyX   ",
    "     X...................XyX    ",
    "     X..dddddddddddddddd.yX     ",
    "     X..................yXX     ",
    "     X.................XyXX     ",
    "     X..ddddddddddddddXyX.X     ",
    "     X................yX..X     ",
    "     X...............yXX..X     ",
    "     X..ddddddddddddXyXd..X     ",
    "     X..............yX....X     ",
    "     X.............XXX....X     ",
    "     X..ddddddddd..XX.....X     ",
    "     X....................X     ",
    "     X....................X     ",
    "     XXXXXXXXXXXXXXXXXXXXXX     ",
    "                                ",
    "                                ",
};

static const char* const paint[SIZE] = {
    "                                ",
    "                             yX ",
    "                            yXX ",
    "               X            yX  ",
    "          XXXXXoXXXXX      yXX  ",
    "        XXoooooooooooXX   yXX   ",
    "       XXooooyyyooooooXX yXX    ",
    "      XoooooyyyyyooobbboXyX     ",
    "     XooooooyyyyyoobbbbbyXX     ",
    "    XoooooooyyyyyoobbbbXXXX     ",
    "   XXooooooooyyyooobbbbXXoXX    ",
    "   XooorrroooooooooobbXXXooX    ",
    "  XooorrrrrooooooooooXXXooooX   ",
    "  XooorrrrroooooooooXXXoooooX   ",
    "  XooorrrrroooooooooXXooooooX   ",
    "  XoooorrroooooooooXXXooooooX   ",
    "  XooooooooooooooooXXoooooooX   ",
    " XoooooooooooooooooooooooooooX  ",
    "  XoonnnooooooooooooooooooooX   ",
    "  XonnnnnoooooooooooooooooooX   ",
    "  XonnnnnoooooooooooooooooooX   ",
    "  XonnnnnooooooooooXXXooooooX   ",
    "  XoonnnooooooooooX   XoooooX   ",
    "   XoooooooooooooX     XoooX    ",
    "   XXoooooo...oooX     XooXX    ",
    "    Xooooo.....ooX     XooX     ",
    "     Xoooo.....oooX   XooX      ",
    "      Xooo.....ooooXXXooX       ",
    "       XXoo...ooooooooXX        ",
    "        XXoooooooooooXX         ",
    "          XXXXXoXXXXX           ",
    "               X                ",
};

static const char* const snake[SIZE] = {
    "                                ",
    " XXXXXXXXXXXXXXXXXXXXXXXXXXXXXX ",
    " XXXXXXXXXXXXXXXXXXXXXXXXXXXXXX ",
    " XXXXXXXXXXXXXXXXXXXXXXXXXXXXXX ",
    " XXXXXXXXXXXXXXXXXXXXXXXXXXXXXX ",
    " XXXXXXXXXXXXXXXXXXXXXXXXXXXXXX ",
    " XXXXXXXXXXXXXXXXXXXXXXXXXrrrXX ",
    " XXXXXXXXXXXXXXXXXXXXXXXXXrrrXX ",
    " XXXXXXXnnnnnnnnnnnnnnnXXXrrrXX ",
    " XXXXXXXnnnnnnnnnnnnnXnrrXXXXXX ",
    " XXXXXXXnnnnnnnnnnnnnnnXXXXXXXX ",
    " XXXXXXXnnnnnnnnnnnnnnnXXXXXXXX ",
    " XXXXXXXnnnnXXXXXXXXXXXXXXXXXXX ",
    " XXXXXXXnnnnXXXXXXXXXXXXXXXXXXX ",
    " XXXXXXXnnnnXXXXXXXXXXXXXXXXXXX ",
    " XXXXXXXnnnnXXXXXXXXXXXXXXXXXXX ",
    " XXXXXXXnnnnnnnnnnnnnnnnnnXXXXX ",
    " XXXXXXXnnnnnnnnnnnnnnnnnnXXXXX ",
    " XXXXXXXnnnnnnnnnnnnnnnnnnXXXXX ",
    " XXXXXXXnnnnnnnnnnnnnnnnnnXXXXX ",
    " XXXXXXXXXXXXXXXXXXXXXnnnnXXXXX ",
    " XXXXXXXXXXXXXXXXXXXXXnnnnXXXXX ",
    " XXXXXXXXXXXXXXXXXXXXXnnnnXXXXX ",
    " XXXXXXXXXXXXXXXXXXXXXnnnnXXXXX ",
    " XXXXnnnnnnnnnnnnnnnnnnnnnXXXXX ",
    " XXXXnnnnnnnnnnnnnnnnnnnnnXXXXX ",
    " XXXXnnnnnnnnnnnnnnnnnnnnnXXXXX ",
    " XXXXnnnnnnnnnnnnnnnnnnnnnXXXXX ",
    " XXXXXXXXXXXXXXXXXXXXXXXXXXXXXX ",
    " XXXXXXXXXXXXXXXXXXXXXXXXXXXXXX ",
    " XXXXXXXXXXXXXXXXXXXXXXXXXXXXXX ",
    "                                ",
};

static const char* const settings[SIZE] = {
    "                                ",
    "                                ",
    "                                ",
    " XXXXXXXXXXXXXXXXXXXXXXXXXXXXXX ",
    " X............................X ",
    " X.gggggggggggggggggggggggggggX ",
    " X.gggggggggggggggggggggggggggX ",
    " X.ggggdXggggggdXggggggdXgggggX ",
    " X.ggggdXggggggdXggggggdXgggggX ",
    " X.ggggdXggggXXXXXXXgggdXgggggX ",
    " X.ggggdXggggX.....XgggdXgggggX ",
    " X.ggggdXggggX.....XgggdXgggggX ",
    " X.ggggdXggggXXXXXXXgggdXgggggX ",
    " X.ggggdXggggggdXggggggdXgggggX ",
    " X.ggggdXggggggdXggggXXXXXXXggX ",
    " X.ggggdXggggggdXggggX.....XggX ",
    " X.ggggdXggggggdXggggX.....XggX ",
    " X.ggggdXggggggdXggggXXXXXXXggX ",
    " X.ggXXXXXXXgggdXggggggdXgggggX ",
    " X.ggX.....XgggdXggggggdXgggggX ",
    " X.ggX.....XgggdXggggggdXgggggX ",
    " X.ggXXXXXXXgggdXggggggdXgggggX ",
    " X.ggggdXggggggdXggggggdXgggggX ",
    " X.ggggdXggggggdXggggggdXgggggX ",
    " X.ggggdXggggggdXggggggdXgggggX ",
    " X.gggggggggggggggggggggggggggX ",
    " X.gggggggggggggggggggggggggggX ",
    " XddddddddddddddddddddddddddddX ",
    " XXXXXXXXXXXXXXXXXXXXXXXXXXXXXX ",
    "                                ",
    "                                ",
    "                                ",
};

static const char* const browser[SIZE] = {
    "                                ",
    "              XXXX              ",
    "          XXXXXXXXXXXX          ",
    "        XXXb........bXXX        ",
    "       XXbbb..b..b..bbbXX       ",
    "      XXbbb..bb..bb..bbbXX      ",
    "     XXbbbb.bbb..bbb.bbbbXX     ",
    "    XXbbbbb.bbb..bbb.bbbbbXX    ",
    "   XX......................XX   ",
    "   Xbbbbbb.bbbb..bbbb.bbbbbbX   ",
    "  XXbbbbbb.bbbb..bbbb.bbbbbbXX  ",
    "  Xbbbbbbb.bbbb..bbbb.bbbbbbbX  ",
    "  Xbbbbbbb.bbbb..bbbb.bbbbbbbX  ",
    "  Xbbbbbbb.bbbb..bbbb.bbbbbbbX  ",
    " XXbbbbbbb.bbbb..bbbb.bbbbbbbXX ",
    " XX..........................XX ",
    " XX..........................XX ",
    " XXbbbbbbb.bbbb..bbbb.bbbbbbbXX ",
    "  Xbbbbbbb.bbbb..bbbb.bbbbbbbX  ",
    "  Xbbbbbbb.bbbb..bbbb.bbbbbbbX  ",
    "  Xbbbbbbb.bbbb..bbbb.bbbbbbbX  ",
    "  XXbbbbbb.bbbb..bbbb.bbbbbbXX  ",
    "   Xbbbbbb.bbbb..bbbb.bbbbbbX   ",
    "   XX......................XX   ",
    "    XXbbbbb.bbb..bbb.bbbbbXX    ",
    "     XXbbbb.bbb..bbb.bbbbXX     ",
    "      XXbbb..bb..bb..bbbXX      ",
    "       XXbbb..b..b..bbbXX       ",
    "        XXXb........bXXX        ",
    "          XXXXXXXXXXXX          ",
    "              XXXX              ",
    "                                ",
};

static const struct { const char* name; const char* const* rows; } icons[] = {
    { "files", files },
    { "notepad", notepad },
    { "browser", browser },
    { "paint", paint },
    { "snake", snake },
    { "settings", settings },
};

void icon_draw(canvas_t* c, int x, int y, const char* name) {
    if (y >= c->y + c->h || y + SIZE <= c->y) return;
    const char* const* rows = 0;
    for (unsigned i = 0; i < sizeof icons / sizeof icons[0]; i++) if (strcmp(icons[i].name, name) == 0) rows = icons[i].rows;
    if (!rows) return;
    for (int j = 0; j < SIZE; j++)
        for (int i = 0, n; i < SIZE; i += n) {                  /* a run of one color at a time */
            for (n = 1; i + n < SIZE && rows[j][i + n] == rows[j][i]; ) n++;
            uint32_t rgb = color_of(rows[j][i]);
            if (rgb != NO_COLOR) canvas_fill(c, x + i, y + j, n, 1, rgb);
        }
}
