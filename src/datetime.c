/*  pstring - fully-featured string library for C

    Copyright 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

/* The part of the format module that reads dates, the counterpart of
   pstrftime. */

#include <pstring/core.h>
#include <pstring/format.h>

#include <string.h>
#include <time.h>

static const char *const month_names[12] = {
    "January", "February", "March",     "April",   "May",      "June",
    "July",    "August",   "September", "October", "November", "December",
};

static const char *const day_names[7] = {
    "Sunday",   "Monday", "Tuesday",  "Wednesday",
    "Thursday", "Friday", "Saturday",
};

/** The fields read so far. Zero or -1 means not read. */
typedef struct date_t {
    int year;
    int month; /* 1-12 */
    int day;   /* 1-31 */
    int yday;  /* 1-366 */
    int hour;
    int hour12; /* 1-12 */
    int pm;     /* -1, 0 or 1 */
    int minute;
    int second;
    int wday; /* -1 or 0-6 from Sunday */
    long offset;
} date_t;

typedef struct scan_t {
    const char *text;
    size_t length;
    size_t pos;
} scan_t;

static int date_isspace(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\v' || c == '\f'
        || c == '\r';
}

static int date_lower(int c) {
    return c >= 'A' && c <= 'Z' ? c + 'a' - 'A' : c;
}

static void skip_space(scan_t *scan) {
    while (scan->pos < scan->length && date_isspace(scan->text[scan->pos]))
        scan->pos++;
}

/** Reads 1 to `digits` digits, after optional spaces, into a value in
    `[min, max]`. */
static int read_number(scan_t *scan, int digits, int min, int max, int *out) {
    skip_space(scan);

    int value = 0;
    int count = 0;
    while (count < digits && scan->pos < scan->length) {
        char c = scan->text[scan->pos];
        if (c < '0' || c > '9')
            break;
        value = value * 10 + (c - '0');
        scan->pos++;
        count++;
    }

    if (count == 0 || value < min || value > max)
        return PSTRING_EINVAL;
    *out = value;
    return PSTRING_OK;
}

/** Checks if the input continues with `word`, ignoring case. */
static size_t match_word(const scan_t *scan, const char *word, size_t length) {
    if (scan->length - scan->pos < length)
        return 0;
    for (size_t i = 0; i < length; i++) {
        if (date_lower((unsigned char)scan->text[scan->pos + i])
            != date_lower((unsigned char)word[i]))
            return 0;
    }
    return length;
}

/** Reads a full or abbreviated (3 letters) name from `names`. */
static int read_name(
    scan_t *scan, const char *const *names, int count, int *out
) {
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < count; i++) {
            size_t length = pass == 0 ? strlen(names[i]) : 3;
            if (match_word(scan, names[i], length)) {
                scan->pos += length;
                *out = i;
                return PSTRING_OK;
            }
        }
    }
    return PSTRING_EINVAL;
}

static int read_offset(scan_t *scan, long *out) {
    if (scan->pos >= scan->length)
        return PSTRING_EINVAL;

    char c = scan->text[scan->pos];
    if (c == 'Z' || c == 'z') {
        scan->pos++;
        *out = 0;
        return PSTRING_OK;
    }
    if (c != '+' && c != '-')
        return PSTRING_EINVAL;
    scan->pos++;

    /* exactly two digits each, so "+0100" splits into hours and minutes */
    int digits[4];
    int count = 0;
    int colon = 0;

    while (count < 4 && scan->pos < scan->length) {
        char d = scan->text[scan->pos];
        if (count == 2 && d == ':' && !colon) {
            colon = 1;
            scan->pos++;
            continue;
        }
        if (d < '0' || d > '9')
            break;
        digits[count++] = d - '0';
        scan->pos++;
    }

    if (count != 2 && count != 4)
        return PSTRING_EINVAL;
    if (colon && count != 4)
        return PSTRING_EINVAL;

    int hours = digits[0] * 10 + digits[1];
    int minutes = count == 4 ? digits[2] * 10 + digits[3] : 0;
    if (hours > 23 || minutes > 59)
        return PSTRING_EINVAL;

    long seconds = (long)hours * 3600 + (long)minutes * 60;
    *out = c == '-' ? -seconds : seconds;
    return PSTRING_OK;
}

static int scan_format(scan_t *scan, const char *fmt, date_t *date);

static int scan_spec(scan_t *scan, char spec, date_t *date) {
    int value;
    int rc;

    switch (spec) {
    case 'Y':
        return read_number(scan, 4, 0, 9999, &date->year);
    case 'y':
        rc = read_number(scan, 2, 0, 99, &value);
        if (!rc)
            date->year = value < 69 ? 2000 + value : 1900 + value;
        return rc;
    case 'm':
        return read_number(scan, 2, 1, 12, &date->month);
    case 'd':
    case 'e':
        return read_number(scan, 2, 1, 31, &date->day);
    case 'j':
        return read_number(scan, 3, 1, 366, &date->yday);
    case 'H':
        return read_number(scan, 2, 0, 23, &date->hour);
    case 'I':
        return read_number(scan, 2, 1, 12, &date->hour12);
    case 'M':
        return read_number(scan, 2, 0, 59, &date->minute);
    case 'S':
        return read_number(scan, 2, 0, 60, &date->second);
    case 'u':
        rc = read_number(scan, 1, 1, 7, &value);
        if (!rc)
            date->wday = value % 7;
        return rc;
    case 'w':
        return read_number(scan, 1, 0, 6, &date->wday);
    case 'p':
        if (match_word(scan, "AM", 2) || match_word(scan, "PM", 2)) {
            date->pm = date_lower((unsigned char)scan->text[scan->pos]) == 'p';
            scan->pos += 2;
            return PSTRING_OK;
        }
        return PSTRING_EINVAL;
    case 'b':
    case 'h':
    case 'B':
        rc = read_name(scan, month_names, 12, &value);
        if (!rc)
            date->month = value + 1;
        return rc;
    case 'a':
    case 'A':
        return read_name(scan, day_names, 7, &date->wday);
    case 'z':
        return read_offset(scan, &date->offset);
    case 'F':
        return scan_format(scan, "%Y-%m-%d", date);
    case 'T':
        return scan_format(scan, "%H:%M:%S", date);
    case 'D':
        return scan_format(scan, "%m/%d/%y", date);
    case 'R':
        return scan_format(scan, "%H:%M", date);
    case 'n':
    case 't':
        skip_space(scan);
        return PSTRING_OK;
    case '%':
        if (scan->pos < scan->length && scan->text[scan->pos] == '%') {
            scan->pos++;
            return PSTRING_OK;
        }
        return PSTRING_EINVAL;
    default:
        return PSTRING_ENOSYS;
    }
}

static int scan_format(scan_t *scan, const char *fmt, date_t *date) {
    for (; *fmt; fmt++) {
        if (*fmt == '%') {
            fmt++;
            if (!*fmt)
                return PSTRING_ENOSYS;

            int rc = scan_spec(scan, *fmt, date);
            if (rc)
                return rc;
        } else if (date_isspace(*fmt)) {
            skip_space(scan);
        } else {
            if (scan->pos >= scan->length || scan->text[scan->pos] != *fmt)
                return PSTRING_EINVAL;
            scan->pos++;
        }
    }
    return PSTRING_OK;
}

static int is_leap(int year) {
    return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

static int days_in_month(int year, int month) {
    static const int days[12] = {
        31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31
    };
    return month == 2 && is_leap(year) ? 29 : days[month - 1];
}

/** Day of the week (0 is Sunday) of a date in the proleptic Gregorian
    calendar, for years from 0. */
static int weekday(int year, int month, int day) {
    /* Sakamoto's method */
    static const int shift[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
    if (month < 3)
        year--;
    /* keep the year positive for year 0 in January and February */
    year += 400;
    return (year + year / 4 - year / 100 + year / 400 + shift[month - 1] + day)
        % 7;
}

/** Checks the fields that were read and fills in the rest. */
static int date_finish(date_t *date, struct tm *out) {
    int year = date->year;
    int yday = 0;

    if (date->yday) {
        int days = is_leap(year) ? 366 : 365;
        if (date->yday > days)
            return PSTRING_EINVAL;

        int month = 1;
        int day = date->yday;
        while (day > days_in_month(year, month))
            day -= days_in_month(year, month++);

        if ((date->month && date->month != month)
            || (date->day && date->day != day))
            return PSTRING_EINVAL;
        date->month = month;
        date->day = day;
    }

    if (!date->month)
        date->month = 1;
    if (!date->day)
        date->day = 1;
    if (date->day > days_in_month(year, date->month))
        return PSTRING_EINVAL;

    for (int m = 1; m < date->month; m++)
        yday += days_in_month(year, m);
    yday += date->day - 1;

    int wday = weekday(year, date->month, date->day);
    if (date->wday >= 0 && date->wday != wday)
        return PSTRING_EINVAL;

    int hour = date->hour;
    if (date->hour12)
        hour = date->hour12 % 12 + (date->pm == 1 ? 12 : 0);

    memset(out, 0, sizeof(*out));
    out->tm_year = year - 1900;
    out->tm_mon = date->month - 1;
    out->tm_mday = date->day;
    out->tm_yday = yday;
    out->tm_wday = wday;
    out->tm_hour = hour;
    out->tm_min = date->minute;
    out->tm_sec = date->second;
    out->tm_isdst = -1;
    return PSTRING_OK;
}

int pstrptime(
    struct tm *out,
    long *offset,
    const pstring_t *str,
    size_t *length,
    const char *fmt
) {
    if (!out || !str || !fmt)
        return PSTRTHROW_EINVAL;

    date_t date = { 0 };
    date.year = 1900;
    date.pm = -1;
    date.wday = -1;

    scan_t scan = { pstrbuf(str), pstrlen(str), 0 };
    int rc = scan_format(&scan, fmt, &date);

    if (rc == PSTRING_ENOSYS)
        return PSTRTHROW(PSTRING_EINVAL, "unsupported date specifier");
    if (rc)
        return PSTRTHROW(PSTRING_EINVAL, "date doesn't match the format");
    if (!length && scan.pos != scan.length)
        return PSTRTHROW(PSTRING_EINVAL, "text after the date");
    if (date_finish(&date, out))
        return PSTRTHROW(PSTRING_EINVAL, "invalid date");

    if (offset)
        *offset = date.offset;
    if (length)
        *length = scan.pos;
    return PSTRING_OK;
}
