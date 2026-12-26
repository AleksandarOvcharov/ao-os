/* The answers of open-meteo.com, for weather.aob: just as much JSON as they need. tools/tests/apps/weather.c tests it.
 * Include utf8.h before. */
#ifndef WEATHER_H
#define WEATHER_H

#define DAYS 6

typedef struct {
    int now, wind, wet, code;                   /* tenths of a degree and of km/h, percent, the WMO's number for the weather */
    int days;
    struct { char date[11]; int code, high, low, rain; } day[DAYS];     /* rain: percent, -1 if it is not known */
} weather_t;

/* After "key": in s, or 0. */
static const char* json_find(const char* s, const char* key) {
    for (; s && *s; s++) {
        int n = 0;
        if (*s != '"') continue;
        while (key[n] && s[1 + n] == key[n]) n++;
        if (!key[n] && s[1 + n] == '"' && s[2 + n] == ':') return s + 3 + n;
    }
    return 0;
}

/* A number in tenths, rounded. 0 if there is none. */
static int json_tenths(const char* s, int* out) {
    int v = 0, digits = 0, minus = s && *s == '-';
    if (!s) return 0;
    for (s += minus; *s >= '0' && *s <= '9' && v < 1000000; s++, digits++) v = v * 10 + *s - '0';
    if (!digits) return 0;
    v *= 10;
    if (*s == '.' && s[1] >= '0' && s[1] <= '9') {
        v += s[1] - '0';
        if (s[2] >= '5' && s[2] <= '9') v++;
    }
    *out = minus ? -v : v;
    return 1;
}

/* Tenths to the nearest whole. */
static int whole(int tenths) { return tenths < 0 ? -((5 - tenths) / 10) : (tenths + 5) / 10; }

/* The n-th thing of a list of numbers or short texts, or 0. */
static const char* json_item(const char* s, int n) {
    if (!s || *s++ != '[') return 0;
    for (; n; s++) {
        if (!*s || *s == ']') return 0;
        if (*s == ',') n--;
    }
    return s;
}

/* \u041f, without the \u. */
static uint32_t json_code(const char** s) {
    uint32_t code = 0;
    for (int i = 0; i < 4 && **s; i++, ++*s) code = code * 16 + (uint32_t)((**s <= '9' ? **s - '0' : (**s | 32) - 'a' + 10) & 15);
    return code;
}

/* A text in out, which has max bytes. 0 if there is none. */
static int json_text(const char* s, char* out, int max) {
    int n = 0;
    if (!s || *s++ != '"') return 0;
    const char* end = s;
    while (*end) end++;
    while (s < end && *s != '"') {
        uint32_t code;
        char text[UTF8_MAX];
        s += utf8_next(s, (int)(end - s), &code);
        if (code == '\\' && *s == 'u') {
            s++;
            code = json_code(&s);
            if (code >= 0xD800 && code < 0xDC00 && s[0] == '\\' && s[1] == 'u') { s += 2; code = 0x10000 + ((code & 0x3FF) << 10) + (json_code(&s) & 0x3FF); }
        } else if (code == '\\' && *s) s += utf8_next(s, (int)(end - s), &code);
        int k = utf8_put(utf8_is_text(code) ? code : '?', text);
        if (n + k >= max) break;
        for (int i = 0; i < k; i++) out[n++] = text[i];
    }
    out[n] = '\0';
    return n > 0;
}

/* The place that was found. where: as it goes into the next question. 1 if there is one. */
static int weather_place(const char* json, char name[128], char where[64]) {
    static const char* const parts[] = { "latitude", "longitude" };
    const char* s = json_find(json, "results");
    int n = 0;
    if (!json_text(json_find(s, "name"), name, 80)) return 0;
    for (int i = 0; i < 2; i++) {
        const char* p = json_find(s, parts[i]);
        if (!p) return 0;
        for (const char* k = i ? "&longitude=" : "latitude="; *k; ) where[n++] = *k++;
        for (int k = 0; k < 12 && (*p == '-' || *p == '.' || (*p >= '0' && *p <= '9')); k++) where[n++] = *p++;
    }
    where[n] = '\0';
    char country[41];
    for (n = 0; name[n]; ) n++;
    if (json_text(json_find(s, "country"), country, sizeof country)) {
        name[n++] = ',';
        name[n++] = ' ';
        for (int i = 0; (name[n] = country[i]); i++) n++;
    }
    return 1;
}

/* 1 if it is weather. */
static int weather_read(const char* json, weather_t* w) {
    const char* now = json_find(json, "current");
    const char* daily = json_find(json, "daily");
    int v;
    if (!json_tenths(json_find(now, "temperature_2m"), &w->now) || !json_tenths(json_find(now, "weather_code"), &v)) return 0;
    w->code = v / 10;
    w->wind = json_tenths(json_find(now, "wind_speed_10m"), &v) ? v : 0;
    w->wet = json_tenths(json_find(now, "relative_humidity_2m"), &v) ? whole(v) : 0;
    for (w->days = 0; daily && w->days < DAYS; w->days++) {
        int i = w->days;
        if (!json_text(json_item(json_find(daily, "time"), i), w->day[i].date, 11)
            || !json_tenths(json_item(json_find(daily, "weather_code"), i), &v)
            || !json_tenths(json_item(json_find(daily, "temperature_2m_max"), i), &w->day[i].high)
            || !json_tenths(json_item(json_find(daily, "temperature_2m_min"), i), &w->day[i].low)) break;
        w->day[i].code = v / 10;
        w->day[i].rain = json_tenths(json_item(json_find(daily, "precipitation_probability_max"), i), &v) ? whole(v) : -1;
    }
    return 1;
}

enum { SUN, FEW_CLOUDS, CLOUDS, FOG, RAIN, SNOW, STORM };

static int weather_kind(int code) {
    if (code <= 1) return SUN;
    if (code == 2) return FEW_CLOUDS;
    if (code == 45 || code == 48) return FOG;
    if ((code >= 71 && code <= 77) || code == 85 || code == 86) return SNOW;
    if (code >= 95) return STORM;
    return code >= 51 ? RAIN : CLOUDS;
}

static const char* weather_name(int code) {
    switch (code) {
        case 0: return "Clear";
        case 1: return "Mostly clear";
        case 2: return "Some clouds";
        case 3: return "Cloudy";
        case 45: case 48: return "Fog";
        case 51: case 53: case 55: return "Drizzle";
        case 56: case 57: case 66: case 67: return "Freezing rain";
        case 61: return "Light rain";
        case 63: return "Rain";
        case 65: return "Heavy rain";
        case 71: return "Light snow";
        case 73: case 77: return "Snow";
        case 75: return "Heavy snow";
        case 80: case 81: case 82: return "Showers";
        case 85: case 86: return "Snow showers";
        case 95: case 96: case 99: return "Thunderstorm";
    }
    return "";
}

#endif
