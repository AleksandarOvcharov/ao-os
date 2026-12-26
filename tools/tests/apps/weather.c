/* Host test: reading the weather (apps/window/weather/weather.h). */
#include <stdio.h>
#include <string.h>
#include "utf8.h"
#include "window/weather/weather.h"

static int checks, failed;
#define CHECK(x) do { checks++; if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); failed++; } } while (0)

static char place[] = "{\"results\":[{\"id\":1,\"name\":\"\xD0\x92\xD0\xB0\xD1\x80\xD0\xBD\xD0\xB0\",\"latitude\":43.21912,\"longitude\":-27.91024,"
    "\"country_code\":\"BG\",\"country\":\"\\u0411\\u044A\\\"\"}],\"generationtime_ms\":0.1}";
static const char answer[] = "{\"latitude\":51.4,\"current_units\":{\"temperature_2m\":\"C\",\"weather_code\":\"wmo code\"},"
    "\"current\":{\"time\":\"2026-12-24T11:15\",\"temperature_2m\":-0.4,\"relative_humidity_2m\":82,\"weather_code\":73,\"wind_speed_10m\":13.75},"
    "\"daily_units\":{\"time\":\"iso8601\"},\"daily\":{\"time\":[\"2026-12-24\",\"2026-12-25\",\"2026-12-26\"],\"weather_code\":[3,61,95],"
    "\"temperature_2m_max\":[13.1,-14,9.9],\"temperature_2m_min\":[9.8,-15.5,null],\"precipitation_probability_max\":[2,null,78]}}";

int main(void) {
    char name[128], where[64], text[sizeof answer];
    weather_t w;
    CHECK(weather_place(place, name, where) && strcmp(name, "Варна, Бъ\"") == 0);
    CHECK(json_text("\"\\ud83d\\ude00\\ud83dx\\u0000\\\\\"", name, 128) && strcmp(name, "\xF0\x9F\x98\x80?x?\\") == 0);
    CHECK(json_text("\"абвг\"", name, 6) && strcmp(name, "аб") == 0);          /* no half of a letter */
    CHECK(strcmp(where, "latitude=43.21912&longitude=-27.91024") == 0);
    CHECK(!weather_place("{\"generationtime_ms\":0.1}", name, where) && !weather_place("", name, where));
    CHECK(weather_read(answer, &w) && w.now == -4 && w.wet == 82 && w.code == 73 && w.wind == 138);
    CHECK(w.days == 2 && !strcmp(w.day[1].date, "2026-12-25") && w.day[1].high == -140 && w.day[1].low == -155 && w.day[1].rain == -1 && w.day[0].rain == 2);
    CHECK(whole(-4) == 0 && whole(-5) == -1 && whole(-155) == -16 && whole(5) == 1 && whole(4) == 0 && whole(138) == 14);
    CHECK(!weather_read("{\"error\":true,\"reason\":\"no\"}", &w));
    for (size_t n = 0; n < sizeof answer; n++) {                /* it breaks off anywhere, or has a wrong byte */
        memcpy(text, answer, n);
        text[n] = '\0';
        weather_read(text, &w);
        CHECK(w.days >= 0 && w.days <= DAYS);
        memcpy(text, answer, sizeof answer);
        text[n] = (char)0xD0;
        text[sizeof answer - 1] = '\0';
        weather_read(text, &w);
    }
    for (size_t n = 0; n < sizeof place; n++) { memcpy(text, place, n); text[n] = '\0'; weather_place(text, name, where); }
    for (int code = 0; code < 100; code++) if (*weather_name(code)) CHECK(weather_kind(code) >= SUN && weather_kind(code) <= STORM);
    CHECK(weather_kind(0) == SUN && weather_kind(3) == CLOUDS && weather_kind(61) == RAIN && weather_kind(86) == SNOW && weather_kind(99) == STORM);
    if (failed) return 1;
    printf("PASS weather (%d checks)\n", checks);
    return 0;
}
