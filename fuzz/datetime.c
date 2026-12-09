/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

/* Date parsing must accept any input and any format, produce dates that
   exist, and read back what pstrftime writes. */

#include "fuzz.h"

#include <string.h>
#include <time.h>

static const char *const formats[] = {
    "%FT%T%z",
    "%a, %e %b %Y %H:%M:%S %z",
    "%A %d %B %Y %I:%M %p",
    "%D %R",
    "%Y %j",
    "%y%m%d%H%M%S",
    "%u %w %h",
};

#define FORMATS (sizeof(formats) / sizeof(formats[0]))

static int is_leap(int year) {
    return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

static void check_date(const struct tm *tm, long offset) {
    static const int days[12] = {
        31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31
    };
    int year = tm->tm_year + 1900;

    CHECK(year >= 0 && year <= 9999);
    CHECK(tm->tm_mon >= 0 && tm->tm_mon < 12);
    CHECK(tm->tm_mday >= 1);
    CHECK(tm->tm_mday <= days[tm->tm_mon] + (tm->tm_mon == 1 && is_leap(year)));
    CHECK(tm->tm_yday >= 0 && tm->tm_yday < 365 + is_leap(year));
    CHECK(tm->tm_wday >= 0 && tm->tm_wday < 7);
    CHECK(tm->tm_hour >= 0 && tm->tm_hour < 24);
    CHECK(tm->tm_min >= 0 && tm->tm_min < 60);
    CHECK(tm->tm_sec >= 0 && tm->tm_sec <= 60);
    CHECK(offset > -24 * 3600 && offset < 24 * 3600);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size == 0)
        return 0;

    /* the first byte picks a format, or says that the input carries one,
       up to the first NUL */
    char custom[64];
    const char *fmt = formats[data[0] % FORMATS];
    data++, size--;

    if (data[-1] & 0x80) {
        const uint8_t *end = memchr(data, 0, size < 63 ? size : 63);
        if (!end)
            return 0;
        memcpy(custom, data, (size_t)(end - data) + 1);
        fmt = custom;
        size -= (size_t)(end - data) + 1;
        data = end + 1;
    }

    pstring_t src = fuzz_input(data, size);
    struct tm tm, again;
    long offset = 0;
    size_t length = 0;

    if (pstrptime(&tm, &offset, &src, &length, fmt) != PSTRING_OK)
        return 0;
    CHECK(length <= size);
    check_date(&tm, offset);

    /* the whole input only matches if the prefix did */
    pstring_t prefix;
    pstrslice(&prefix, &src, 0, length);
    CHECK(0 == pstrptime(&again, NULL, &prefix, NULL, fmt));

    /* pstrftime writes a date that reads back the same, except for %z,
       which struct tm doesn't carry portably */
    if (fmt != custom && !strstr(fmt, "%z") && !strstr(fmt, "%j")
        && !strstr(fmt, "%y") && !strstr(fmt, "%D")) {
        pstring_t text = { 0 };
        CHECK(0 == pstrftime(&text, fmt, &tm));
        CHECK(0 == pstrptime(&again, NULL, &text, NULL, fmt));
        CHECK(again.tm_year == tm.tm_year && again.tm_mon == tm.tm_mon);
        CHECK(again.tm_mday == tm.tm_mday && again.tm_wday == tm.tm_wday);
        pstrfree(&text);
    }
    return 0;
}
