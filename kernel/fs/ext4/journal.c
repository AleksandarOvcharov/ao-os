/* The journal: a change is written there first and only then to its place. Linux's format (jbd2), whose numbers are big-endian.
 * The journal is empty again after each change, so there is only ever one in it. */
#include "ext4_internal.h"
#include "disk.h"

#define MAGIC 0xC03B3998u
enum { DESCRIPTOR = 1, COMMIT, OLD_SUPER, SUPER, REVOKE };                      /* kinds of blocks */
enum { J_KIND = 4, J_NUMBER = 8, J_BLOCK_SIZE = 12, J_LENGTH = 16, J_FIRST = 20, J_NEXT = 24, J_START = 28, J_INCOMPAT = 40, J_UUID = 48,
       J_SUM_KIND = 80, J_FAST_BLOCKS = 84, J_CHECKSUM = 252 };
enum { REVOKES = 1, WIDE = 2, ASYNC = 4, SUMS2 = 8, SUMS3 = 16, FAST = 32 };    /* J_INCOMPAT */
enum { ESCAPED = 1, SAME_UUID = 2, LAST = 8 };                                  /* of a block listed in a descriptor */

/* The change that is being made */
#define MOST 60                                 /* as many as one descriptor of 1 KB lists */
static uint64_t numbers[MOST];
static uint8_t blocks[MOST][MAX_BLOCK] __attribute__((aligned(8)));
static int count;

static int find(uint64_t block) {
    for (int i = 0; i < count; i++) if (numbers[i] == block) return i;
    return -1;
}

const uint8_t* changed(uint64_t block) { int i = find(block); return i < 0 ? 0 : blocks[i]; }
int change_large(void) { return count > MOST / 2; }
void forget(void) { count = 0; }

uint8_t* change_new(uint64_t block) {
    int i = find(block);
    if (i < 0) {
        if (count == MOST) return 0;
        numbers[i = count++] = block;
    }
    memset(blocks[i], 0, vol->block_size);
    return blocks[i];
}

uint8_t* change(uint64_t block) {
    int i = find(block);
    if (i >= 0) return blocks[i];
    if (count == MOST || block_on_disk(block, 0, blocks[count], vol->block_size) != 0) return 0;
    numbers[count] = block;
    return blocks[count++];
}

static int journal_write(uint32_t n, const uint8_t* data, uint32_t from, uint32_t to) {
    uint64_t block;
    uint32_t run;
    return inode_map(&vol->journal, n, &block, &run) == 0 && block ? block_write(block, from, data + from, to - from) : -1;
}

/* What the journal says about itself: where the change in it begins (0: nothing in it) and its number. One sector. */
static int journal_state(uint32_t start, uint32_t number, uint32_t* seed) {
    uint8_t s[1024];
    uint64_t block;
    uint32_t run;
    if (inode_data(&vol->journal, 0, s, sizeof s) != 0 || inode_map(&vol->journal, 0, &block, &run) != 0 || !block) return -1;
    put_big32(s + J_INCOMPAT, (big32(s + J_INCOMPAT) & FAST) | SUMS3 | (vol->group_size >= 64 ? WIDE : 0));
    s[J_SUM_KIND] = 4;                          /* CRC32C */
    put_big32(s + J_START, start);
    put_big32(s + J_NEXT, number);
    put32(s + J_CHECKSUM, 0);
    put_big32(s + J_CHECKSUM, crc32c(~0u, s, sizeof s));
    if (seed) *seed = crc32c(~0u, s + J_UUID, 16);
    return block_write(block, 0, s, SECTOR_SIZE);
}

static void head(uint8_t* b, uint32_t kind, uint32_t number) {
    memset(b, 0, vol->block_size);
    put_big32(b, MAGIC);
    put_big32(b + J_KIND, kind);
    put_big32(b + J_NUMBER, number);
}

static int super_flag(int recovery) {
    uint8_t s[1024];
    if (super_read(s) != 0) return -1;
    put32(s + S_INCOMPAT, (get32(s + S_INCOMPAT) & ~NEEDS_RECOVERY) | (recovery ? NEEDS_RECOVERY : 0));
    return super_write(s);
}

static int write_change(void) {
    static uint8_t b[MAX_BLOCK], end[MAX_BLOCK];
    uint8_t s[32], order[4];
    uint32_t bs = vol->block_size, seed;
    if (inode_data(&vol->journal, J_FIRST, s, 8) != 0) return -1;
    uint32_t first = big32(s), number = big32(s + 4);

    uint8_t* super = super_change();            /* always there, so that it is right in the journal too */
    if (!super) return -1;
    put32(super + S_INCOMPAT, get32(super + S_INCOMPAT) | NEEDS_RECOVERY);
    put32(super + S_WRITTEN, now());
    super_seal(super);

    if (super_flag(1) != 0 || journal_state(first, number, &seed) != 0) return -1;
    head(b, DESCRIPTOR, number);
    uint8_t* tag = b + 12;
    put_big32(order, number);
    for (int i = 0; i < count; i++) {
        uint32_t flags = (i ? SAME_UUID : 0) | (i == count - 1 ? LAST : 0);
        int escaped = big32(blocks[i]) == MAGIC;        /* it must not look like one of the journal's own */
        if (escaped) { put32(blocks[i], 0); flags |= ESCAPED; }
        put_big32(tag, (uint32_t)numbers[i]);
        put_big32(tag + 4, flags);
        put_big32(tag + 8, (uint32_t)(numbers[i] >> 32));
        put_big32(tag + 12, crc32c(crc32c(seed, order, 4), blocks[i], bs));
        int r = journal_write(first + 1 + (uint32_t)i, blocks[i], 0, bs);
        if (escaped) put_big32(blocks[i], MAGIC);
        if (r != 0) return -1;
        tag += i ? 16 : 32;                     /* the journal's own name after the first */
    }
    put_big32(b + bs - 4, crc32c(seed, b, bs));
    head(end, COMMIT, number);
    put_big32(end + 52, now());
    put_big32(end + 16, crc32c(seed, end, bs));
    /* Their first sectors come last and alone: half of such a block, with a wrong checksum, would look like a damaged journal. */
    uint32_t last = first + 1 + (uint32_t)count;
    if (journal_write(first, b, SECTOR_SIZE, bs) != 0 || journal_write(last, end, SECTOR_SIZE, bs) != 0 || disk_flush() != 0) return -1;
    if (journal_write(first, b, 0, SECTOR_SIZE) != 0 || journal_write(last, end, 0, SECTOR_SIZE) != 0 || disk_flush() != 0) return -1;

    /* From here on it has happened. */
    for (int i = 0; i < count; i++)
        for (uint32_t at = 0; at < bs; at += SECTOR_SIZE) {
            uint8_t old[SECTOR_SIZE];           /* most of a block is as it was */
            if (block_on_disk(numbers[i], at, old, sizeof old) != 0 ||
                (memcmp(old, blocks[i] + at, sizeof old) != 0 && block_write(numbers[i], at, blocks[i] + at, sizeof old) != 0)) return -1;
        }
    return disk_flush() == 0 && journal_state(0, number + 1, 0) == 0 && disk_flush() == 0 && super_flag(0) == 0 ? 0 : -1;
}

int commit(void) {
    int r = !vol->writable ? -1 : count ? write_change() : 0;
    count = 0;
    if (r != 0) vol->writable = 0;
    return r;
}

/* Finds the journal and looks if AO OS can write to it. */
int journal_open(uint32_t number) {
    uint8_t s[96];
    if (inode_read(number, &vol->journal) != 0 || inode_data(&vol->journal, 0, s, sizeof s) != 0) return -1;
    uint32_t length = big32(s + J_LENGTH), first = big32(s + J_FIRST), fast = big32(s + J_INCOMPAT) & FAST ? big32(s + J_FAST_BLOCKS) : 0;
    if (fast == 0 && big32(s + J_INCOMPAT) & FAST) fast = 256;
    return big32(s) == MAGIC && big32(s + J_KIND) == SUPER && big32(s + J_BLOCK_SIZE) == vol->block_size && !(big32(s + J_INCOMPAT) & ~63u) && first &&
           length <= vol->journal.size / vol->block_size && length > fast && first < length - fast && length - fast - first >= MOST + 2 ? 0 : -1;
}

/* ── After a power cut: what Linux or AO OS left in the journal ── */

typedef struct { uint64_t block; uint32_t number, used; } revoked_t;           /* older copies of this block are not to be written */
#define REVOKED (sizeof blocks / sizeof(revoked_t))
static revoked_t* revoked(uint64_t block) {     /* in the memory for changes: there is none now */
    revoked_t* all = (revoked_t*)(void*)blocks;
    size_t i = (size_t)(block * 0x9E3779B97F4A7C15ull >> 40) % REVOKED;
    for (size_t n = 0; n < REVOKED; n++, i = (i + 1) % REVOKED) if (!all[i].used || all[i].block == block) return &all[i];
    return 0;
}

enum { LOOK, CHECK, REPLAY };

/* Goes through the changes from number on. LOOK: *end becomes the one after the last that is whole. */
static int go_through(int what, const uint8_t* s, uint32_t seed, uint32_t* end) {
    static uint8_t b[MAX_BLOCK], data[MAX_BLOCK];
    uint32_t bs = vol->block_size, features = big32(s + J_INCOMPAT), first = big32(s + J_FIRST), length = big32(s + J_LENGTH);
    uint32_t at = big32(s + J_START), number = big32(s + J_NEXT), sums = features & (SUMS2 | SUMS3);
    uint32_t tag_size = features & SUMS3 ? 16 : (features & WIDE ? 12 : 8) + (features & SUMS2 ? 2 : 0), tail = sums ? 4 : 0;
    #define NEXT() do { if (++at == length) at = first; if (!left--) return what == LOOK ? 0 : -1; } while (0)
    for (uint32_t left = length; what == LOOK || number != *end; ) {
        if (inode_data(&vol->journal, (uint64_t)at * bs, b, bs) != 0) return -1;
        uint32_t kind = big32(b + J_KIND);
        if (what == LOOK) *end = number;
        if (big32(b) != MAGIC || big32(b + J_NUMBER) != number) return what == LOOK ? 0 : -1;
        if (sums) {
            uint8_t* sum = kind == COMMIT ? b + 16 : b + bs - 4;
            uint32_t want = big32(sum);
            put32(sum, 0);
            if (crc32c(seed, b, bs) != want) return what == LOOK ? 0 : -1;
        }
        NEXT();
        if (kind == COMMIT) number++;
        else if (kind == REVOKE) {
            uint32_t used = big32(b + 12), each = features & WIDE ? 8 : 4;
            if (used > bs - tail) return -1;
            for (uint32_t k = 16; what == CHECK && k + each <= used; k += each) {
                uint64_t block = each == 8 ? (uint64_t)big32(b + k) << 32 | big32(b + k + 4) : big32(b + k);
                revoked_t* r = revoked(block);
                if (!r) return -1;
                *r = (revoked_t){ block, number, 1 };                          /* the last one counts */
            }
        } else if (kind == DESCRIPTOR) {
            uint32_t flags = 0;
            for (uint32_t k = 12; !(flags & LAST) && k + tag_size <= bs - tail; k += tag_size + (flags & SAME_UUID ? 0 : 16)) {
                uint64_t block = big32(b + k);
                flags = features & SUMS3 ? big32(b + k + 4) : (uint32_t)b[k + 6] << 8 | b[k + 7];
                if (features & WIDE) block |= (uint64_t)big32(b + k + 8) << 32;
                uint32_t from = at;
                NEXT();
                if (what == LOOK) continue;
                if (inode_data(&vol->journal, (uint64_t)from * bs, data, bs) != 0) return -1;
                if (what == CHECK) {
                    uint8_t order[4];
                    put_big32(order, number);
                    uint32_t sum = crc32c(crc32c(seed, order, 4), data, bs);
                    if (block >= vol->blocks || (features & SUMS3 && sum != big32(b + k + 12)) ||
                        (sums == SUMS2 && (sum & 0xFFFF) != ((uint32_t)b[k + 4] << 8 | b[k + 5]))) return -1;
                    continue;
                }
                const revoked_t* r = revoked(block);
                if (r && r->used && (int32_t)(r->number - number) >= 0) continue;
                if (flags & ESCAPED) put_big32(data, MAGIC);
                if (block_write(block, 0, data, bs) != 0) return -1;
            }
        } else return what == LOOK ? 0 : -1;
    }
    return 0;
}

/* Finishes what is in the journal and empties it. Nothing is written if something in it is not right. */
int journal_recover(uint32_t number) {
    uint8_t s[1024];
    count = 0;
    if (journal_open(number) != 0 || inode_data(&vol->journal, 0, s, sizeof s) != 0) return -1;
    uint32_t next = big32(s + J_NEXT), seed = crc32c(~0u, s + J_UUID, 16);
    if (big32(s + J_INCOMPAT) & FAST) return -1;        /* shortcut: Linux's fast commits are not read; when they become its default */
    if (big32(s + J_START)) {
        if (big32(s + J_START) >= big32(s + J_LENGTH)) return -1;
        memset(blocks, 0, sizeof blocks);
        if (go_through(LOOK, s, seed, &next) != 0 || go_through(CHECK, s, seed, &next) != 0 || go_through(REPLAY, s, seed, &next) != 0) return -1;
        next++;
    }
    return disk_flush() == 0 && journal_state(0, next, 0) == 0 && disk_flush() == 0 && super_flag(0) == 0 && disk_flush() == 0 ? 0 : -1;
}
