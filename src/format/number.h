/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#ifndef PSTRING_SRC_FORMAT_NUMBER_H
#define PSTRING_SRC_FORMAT_NUMBER_H

/* Private: number text for the format readers and writers.

   Numbers use the JSON grammar and always `.` as the decimal point,
   whatever the locale. */

#include <pstring/core.h>
#include <pstring/object.h>

#include <allocator.h>
#include <allocator_std.h>

#include <errno.h>
#include <locale.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static inline char pstr__decimal_point(void) {
    const char *point = localeconv()->decimal_point;
    return point && point[0] ? point[0] : '.';
}

static inline int pstr__isdigit(char c) { return c >= '0' && c <= '9'; }

/* Checks `text` against the JSON number grammar. Returns 1 for an
   integer, 2 for a number with a fraction or exponent, 0 otherwise. */
static inline int pstr__number_kind(const char *text, size_t len) {
    size_t i = 0;
    int kind = 1;

    if (i < len && text[i] == '-')
        i++;

    if (i < len && text[i] == '0') {
        i++;
    } else if (i < len && text[i] >= '1' && text[i] <= '9') {
        while (i < len && pstr__isdigit(text[i]))
            i++;
    } else {
        return 0;
    }

    if (i < len && text[i] == '.') {
        if (++i >= len || !pstr__isdigit(text[i]))
            return 0;
        while (i < len && pstr__isdigit(text[i]))
            i++;
        kind = 2;
    }

    if (i < len && (text[i] == 'e' || text[i] == 'E')) {
        if (++i < len && (text[i] == '+' || text[i] == '-'))
            i++;
        if (i >= len || !pstr__isdigit(text[i]))
            return 0;
        while (i < len && pstr__isdigit(text[i]))
            i++;
        kind = 2;
    }

    return i == len ? kind : 0;
}

/* Sets `out` to the number in `text`. An integer too large for int64_t
   becomes a double. Returns EINVAL when `text` is not a JSON number. */
static inline int pstr__parse_number(
    pstrobj_t *out, const char *text, size_t len
) {
    int kind = pstr__number_kind(text, len);
    char small[64];
    char *buf = small;
    int rc;

    if (kind == 0)
        return PSTRING_EINVAL;

    if (len >= sizeof(small) && !(buf = allocate(&standard_allocator, len + 1)))
        return PSTRING_ENOMEM;

    memcpy(buf, text, len);
    buf[len] = '\0';

    errno = 0;
    long long integer = kind == 1 ? strtoll(buf, NULL, 10) : 0;

    if (kind == 1 && errno != ERANGE) {
        rc = pstrobj_set_int64(out, (int64_t)integer);
    } else {
        char point = pstr__decimal_point();
        char *dot = strchr(buf, '.');

        if (dot)
            *dot = point;

        rc = pstrobj_set_double(out, strtod(buf, NULL));
    }

    if (buf != small)
        deallocate(&standard_allocator, buf, len + 1);

    return rc;
}

/* Writes the shortest text that reads back as `value`, always with a
   fraction or exponent so that it reads back as a double. Returns the
   length, or EDOM for infinity and NaN, which JSON can't represent. */
static inline int pstr__format_double(char *buf, size_t size, double value) {
    char point = pstr__decimal_point();
    int len = 0;

    if (!isfinite(value))
        return PSTRING_EDOM;

    for (int precision = 15; precision <= 17; precision++) {
        len = snprintf(buf, size, "%.*g", precision, value);

        if (len <= 0 || (size_t)len >= size)
            return PSTRING_EINVAL;
        if (strtod(buf, NULL) == value)
            break;
    }

    char *dot = strchr(buf, point);
    if (dot)
        *dot = '.';

    if (!strpbrk(buf, ".e") && (size_t)len + 2 < size) {
        buf[len++] = '.';
        buf[len++] = '0';
        buf[len] = '\0';
    }

    return len;
}

#endif
