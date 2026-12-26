/* The chip with the outputs. It is a net of small parts (nodes): converters make sound out of numbers, pins are
 * the plugs and speakers, and between them are mixers and switches. Each says what it is and what it listens to.
 * shortcut: nothing that a certain chip needs besides the standard; add that when a computer stays silent. */
#include "hda.h"

#define GET(what)       (0xF0000u | (what))
#define PARTS           0x04                    /* what GET can ask */
#define GROUP           0x05
#define KIND            0x09
#define PIN             0x0C
#define IN_VOLUME       0x0D
#define LISTENS         0x0E
#define OUT_VOLUME      0x12

#define GET_LIST(from)  (0xF0200u | (from))
#define GET_PLUGGED     0xF0900u
#define GET_PURPOSE     0xF1C00u
#define SET_SOURCE(n)   (0x70100u | (n))
#define GET_POWER       0xF0500u
#define SET_POWER_ON    0x70500u
#define SET_STREAM      (0x70600u | HDA_STREAM << 4)
#define SET_PIN(how)    (0x70700u | (how))
#define SET_AMPLIFIER   0x70C02u
#define SET_FORMAT      (0x20000u | HDA_FORMAT)
#define SET_VOLUME      0x30000u
#define   OF_OUTPUT     0xB000u                 /* left and right */
#define   OF_INPUT(n)   (0x7000u | (n) << 8)
#define   SILENT        0x80u

enum { CONVERTER = 0, MIXER = 2, SELECTOR = 3, PLUG = 4 };
#define KIND_OF(k)      ((k) >> 20 & 15)
#define HAS_IN(k)       ((k) & 2)
#define HAS_OUT(k)      ((k) & 4)
#define OWN_VOLUME(k)   ((k) & 8)               /* else as the whole group says */
#define HAS_LIST(k)     ((k) & 0x100)
#define DIGITAL(k)      ((k) & 0x200)
#define HAS_POWER(k)    ((k) & 0x400)

enum { LINE, SPEAKER, HEADPHONES };             /* what a pin is for */
#define PIN_ON          0x40u
#define PIN_HEADPHONES  0x80u

#define SOURCES 32
#define DEPTH   6                               /* parts between an output and its converter */
#define PINS    8
#define PARTS_SEEN 300                          /* for one output: a strange chip must not keep the computer from starting */

static int chip, group;
static struct { int node, purpose, senses; uint32_t on; } pins[PINS];
static int npins, plugged, seen;

static uint32_t ask(int node, uint32_t verb) { return hda_command(chip, node, verb); }

/* What a node listens to: how many, at most SOURCES. */
static int sources(int node, uint8_t* out) {
    uint32_t length = ask(node, GET(LISTENS));
    if (length == 0xFFFFFFFF) return 0;
    int wide = length >> 7 & 1, each = wide ? 16 : 8, n = 0, last = 0;
    for (int i = 0; i < (int)(length & 0x7F); i++) {
        uint32_t entry = ask(node, GET_LIST((uint32_t)(i & ~(32 / each - 1)))) >> (i % (32 / each) * each);
        int to = (int)(entry & (wide ? 0x7FFF : 0x7F)), first = to;
        if (entry >> (each - 1) & 1 && i) first = last + 1;             /* all from the one before up to here */
        for (int s = first; s <= to && n < SOURCES; s++) out[n++] = (uint8_t)s;
        last = to;
    }
    return n;
}

/* The volume at which nothing is changed. */
static uint32_t neutral(int node, uint32_t kind, uint32_t which) { return ask(OWN_VOLUME(kind) ? node : group, GET(which)) & 0x7F; }

/* Opens a way from a converter to this node, and through it. 0, or -1 if there is none. */
static int open_way(int node, int depth) {
    uint8_t from[SOURCES];
    if (++seen > PARTS_SEEN) return -1;
    uint32_t kind = ask(node, GET(KIND));
    if (kind == 0xFFFFFFFF || DIGITAL(kind)) return -1;
    if (HAS_POWER(kind)) ask(node, SET_POWER_ON);
    if (KIND_OF(kind) == CONVERTER) {
        ask(node, SET_FORMAT);
        ask(node, SET_STREAM);
    } else {
        int n = depth && HAS_LIST(kind) && (KIND_OF(kind) == MIXER || KIND_OF(kind) == SELECTOR || depth == DEPTH) ? sources(node, from) : 0, at = 0;
        while (at < n && open_way(from[at], depth - 1) != 0) at++;
        if (at == n) return -1;
        if (KIND_OF(kind) != MIXER && n > 1) ask(node, SET_SOURCE((uint32_t)at));
        for (int i = 0; HAS_IN(kind) && i < n && i < 16; i++)
            ask(node, SET_VOLUME | OF_INPUT((uint32_t)i) | (i == at ? neutral(node, kind, IN_VOLUME) : SILENT));
    }
    if (HAS_OUT(kind)) ask(node, SET_VOLUME | OF_OUTPUT | neutral(node, kind, OUT_VOLUME));
    return 0;
}

static void add_pin(int node) {
    uint32_t can = ask(node, GET(PIN)), purpose = ask(node, GET_PURPOSE), what = purpose >> 20 & 15;
    if (npins == PINS || !(can & 1u << 4) || purpose >> 30 == 1 || what > HEADPHONES) return;      /* no output, or connected to nothing */
    seen = 0;
    if (open_way(node, DEPTH) != 0) return;
    uint32_t on = PIN_ON | (what == HEADPHONES && can & 1u << 3 ? PIN_HEADPHONES : 0);
    ask(node, SET_PIN(on));
    if (can & 1u << 16) ask(node, SET_AMPLIFIER);
    pins[npins].node = node;
    pins[npins].purpose = (int)what;
    pins[npins].senses = can >> 2 & 1 && !(purpose >> 8 & 1);           /* some are said to sense nothing */
    pins[npins++].on = on;
}

int codec_start(int codec) {
    chip = codec;
    npins = plugged = 0;
    uint32_t groups = ask(0, GET(PARTS));
    if (groups == 0xFFFFFFFF) return -1;
    for (group = (int)(groups >> 16 & 0xFF); (int)(groups & 0xFF) > 0; group++, groups--) {
        if ((ask(group, GET(GROUP)) & 0xFF) != 1) continue;             /* a modem */
        ask(group, SET_POWER_ON);
        for (int i = 0; i < 500 && (ask(group, GET_POWER) >> 4 & 15) - 1 < 14; i++) ;    /* some take 20 ms; no answer: 15 */
        uint32_t nodes = ask(group, GET(PARTS));
        for (int node = (int)(nodes >> 16 & 0xFF), left = (int)(nodes & 0xFF); left > 0 && node < 128; node++, left--) {
            uint32_t kind = ask(node, GET(KIND));
            if (KIND_OF(kind) == PLUG && !DIGITAL(kind)) add_pin(node);
        }
        if (npins) break;
    }
    codec_check();
    return npins ? 0 : -1;
}

void codec_check(void) {
    int now = 0;
    for (int i = 0; i < npins; i++) {
        uint32_t sense = pins[i].purpose == HEADPHONES && pins[i].senses ? ask(pins[i].node, GET_PLUGGED) : 0;
        if (sense != 0xFFFFFFFF && sense >> 31) now = 1;
    }
    if (now == plugged) return;
    plugged = now;
    for (int i = 0; i < npins; i++) if (pins[i].purpose == SPEAKER) ask(pins[i].node, SET_PIN(now ? 0 : pins[i].on));
}
