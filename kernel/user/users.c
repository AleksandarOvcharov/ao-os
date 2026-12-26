/* /etc/users: a line "name:number:" for each, and after it in hex 16 random bytes and what PBKDF2-HMAC-SHA256 makes of them
 * and the password, or as many dashes for one who cannot log in. Only the system can read it. */
#include "user.h"
#include "crypto.h"
#include "entropy.h"
#include "fs.h"
#include "process.h"
#include "string.h"
#include "cp1251.h"

#define FILE_NAME "/etc/users"
#define ROUNDS    50000
#define FIRST     1000u                 /* as on Linux */
#define SALT      16
#define HASH      32
#define SECRET    (2 * (SALT + HASH))

static char text[4096];                 /* inside open_users() */
static int length;

/* The file, which only user 0 may see, for whoever asks. Until close_users(). */
static uint32_t open_users(void) {
    fs_lock();
    process_t* p = process_get_current();
    uint32_t user = p->user;
    p->user = 0;
    length = fs_read_at(FILE_NAME, 0, text, sizeof text - 1);
    text[length > 0 ? length : 0] = '\0';
    return user;
}

static int save(void) {
    fs_access_t closed = { 0, 0600 };
    if (length < 0 && fs_create(FILE_NAME, "", 0) != 0) return -1;
    return fs_set_access(FILE_NAME, &closed) == 0 && fs_create(FILE_NAME, text, (uint32_t)strlen(text)) == 0 ? 0 : -1;
}

static void close_users(uint32_t user) {
    memset(text, 0, sizeof text);
    process_get_current()->user = user;
    fs_unlock();
}

/* The line at p: its parts, and where the next one is. 0 at the end, or where something is wrong. */
static char* parse(char* p, char name[USER_NAME], uint32_t* user, char** secret) {
    int n = 0;
    while (*p && *p != ':' && n < USER_NAME - 1) name[n++] = *p++;
    name[n] = '\0';
    if (!n || *p++ != ':' || *p < '0' || *p > '9') return 0;
    for (*user = 0; *p >= '0' && *p <= '9'; p++) *user = *user * 10 + (uint32_t)(*p - '0');
    if (*p++ != ':') return 0;
    *secret = p;
    for (n = 0; n < SECRET; n++) if (!p[n] || p[n] == '\n') return 0;
    return p[SECRET] == '\n' ? p + SECRET + 1 : 0;
}

static char* find(const char* name, uint32_t* user) {
    char there[USER_NAME], *secret;
    for (char* p = text; (p = parse(p, there, user, &secret)); ) if (strcmp(there, name) == 0) return secret;
    return 0;
}

static void derive(const char* password, const uint8_t salt[SALT], uint8_t out[HASH]) {
    uint8_t first[SALT + 4] = { 0 }, u[HASH];
    memcpy(first, salt, SALT);
    first[SALT + 3] = 1;
    hmac_sha256((const uint8_t*)password, strlen(password), first, sizeof first, u);
    memcpy(out, u, HASH);
    for (int i = 1; i < ROUNDS; i++) {
        hmac_sha256((const uint8_t*)password, strlen(password), u, HASH, u);
        for (int k = 0; k < HASH; k++) out[k] ^= u[k];
    }
}

static int digit(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; }

int users_exist(void) {
    fs_access_t a;
    uint32_t me = open_users();
    int yes = strncmp(fs_get_type(), "ext4", 4) == 0 && length != 0 && fs_get_access(FILE_NAME, &a) == 0;      /* also if it cannot be read */
    close_users(me);
    return yes;
}

int user_check(const char* name, const char* password, uint32_t* user) {
    uint8_t want[SALT + HASH], have[HASH];
    uint32_t me = open_users();
    const char* secret = find(name, user);
    int ok = secret != 0;
    for (int i = 0; ok && i < SALT + HASH; i++) {
        int high = digit(secret[2 * i]), low = digit(secret[2 * i + 1]);
        ok = high >= 0 && low >= 0;
        want[i] = (uint8_t)(high << 4 | low);
    }
    close_users(me);
    if (!ok) return -1;
    derive(password, want, have);
    ok = crypto_equal(have, want + SALT, HASH);
    char old[128];                                      /* a password from before text was UTF-8 */
    int len = (int)strlen(password), n = ok || len >= (int)sizeof old ? -1 : cp1251_from_utf8(password, len, old);
    if (n >= 0 && n < len) {
        old[n] = '\0';
        derive(old, want, have);
        ok = crypto_equal(have, want + SALT, HASH);
        memset(old, 0, sizeof old);
    }
    return ok ? 0 : -1;
}

/* secret 0: none. */
static int set(const char* name, const uint8_t* bytes, uint32_t* user) {
    char there[USER_NAME], *secret, number[12];
    uint32_t next = FIRST, one;
    char* end = text;
    for (char* p = text; (p = parse(p, there, &one, &secret)); end = p) if (one >= next) next = one + 1;
    if (*end) return -1;                                /* a damaged file is not written over */
    secret = find(name, user);
    if (!secret) {
        if (!bytes || (uint32_t)(end - text) + USER_NAME + sizeof number + SECRET + 4 > sizeof text) return -1;
        *user = strcmp(name, "root") == 0 ? 0 : next;
        int n = (int)sizeof number;
        number[--n] = '\0';
        for (one = *user; n == (int)sizeof number - 1 || one; one /= 10) number[--n] = (char)('0' + one % 10);
        strcpy(end, name);
        strcat(end, ":");
        strcat(end, number + n);
        strcat(end, ":");
        secret = end + strlen(end);
        secret[SECRET] = '\n';
        secret[SECRET + 1] = '\0';
    }
    for (int i = 0; i < SECRET; i++) secret[i] = bytes ? "0123456789abcdef"[bytes[i / 2] >> (i % 2 ? 0 : 4) & 15] : '-';
    return save();
}

int user_set(const char* name, const char* password, uint32_t* user) {
    uint8_t secret[SALT + HASH];
    if (!user_name_ok(name)) return -1;
    if (random_bytes(secret, SALT) != 0) {              /* it only has to differ from others */
        uint64_t t[2] = { arch_cycles(), (uint64_t)(uintptr_t)password };
        memcpy(secret, t, SALT);
    }
    derive(password, secret, secret + SALT);
    uint32_t me = open_users();
    int r = set(name, secret, user);
    close_users(me);
    return r;
}

int user_disable(const char* name) {
    uint32_t user, me = open_users();
    int r = set(name, 0, &user);
    close_users(me);
    return r;
}

int user_at(int n, char name[USER_NAME], uint32_t* user, int* enabled) {
    char *p = text, *secret = 0;
    uint32_t me = open_users();
    while (p && n-- >= 0) p = parse(p, name, user, &secret);
    if (p) *enabled = *secret != '-';
    close_users(me);
    return p ? 0 : -1;
}

int user_number(const char* name, uint32_t* user) {
    uint32_t me = open_users();
    int r = find(name, user) ? 0 : -1;
    close_users(me);
    if (r != 0 && strcmp(name, "root") == 0) { *user = 0; r = 0; }
    return r;
}

/* It is also the name of a folder. */
int user_name_ok(const char* name) {
    size_t n = strlen(name);
    if (!n || n >= USER_NAME) return 0;
    for (size_t i = 0; i < n; i++)
        if (!(name[i] >= 'a' && name[i] <= 'z') && (!i || !((name[i] >= '0' && name[i] <= '9') || name[i] == '-' || name[i] == '_'))) return 0;
    return 1;
}

void user_name(uint32_t user, char name[USER_NAME]) {
    uint32_t one;
    int enabled;
    for (int i = 0; user_at(i, name, &one, &enabled) == 0; i++) if (one == user) return;
    if (!user) { strcpy(name, "root"); return; }
    int n = 0;
    char back[12];
    for (one = user; one; one /= 10) back[n++] = (char)('0' + one % 10);
    for (int i = 0; i < n; i++) name[i] = back[n - 1 - i];
    name[n] = '\0';
}
