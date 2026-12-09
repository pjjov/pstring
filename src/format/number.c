/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

/* The part of the format module that reads numbers. */

#include <pstring/core.h>
#include <pstring/format.h>

#include <allocator.h>
#include <allocator_std.h>

#include <locale.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static int digit_value(char c) {
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'z')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'Z')
        return c - 'A' + 10;
    return 36;
}

static int read_sign(const char **chr, const char *end) {
    if (*chr < end && (**chr == '-' || **chr == '+'))
        return *(*chr)++ == '-';
    return 0;
}

/* Skips a prefix such as `0x`, if a digit comes after it. */
static int skip_prefix(
    const char **chr, const char *end, char letter, int base
) {
    const char *c = *chr;

    if (end - c < 3 || c[0] != '0' || (c[1] | 0x20) != letter
        || digit_value(c[2]) >= base)
        return 0;

    *chr += 2;
    return 1;
}

int pstr__read_uint64(
    uint64_t *out, const char **chr, const char *end, int base
) {
    if (base == 0) {
        if (skip_prefix(chr, end, 'x', 16))
            base = 16;
        else if (skip_prefix(chr, end, 'b', 2))
            base = 2;
        else
            base = *chr < end && **chr == '0' ? 8 : 10;
    } else if (base == 16) {
        skip_prefix(chr, end, 'x', 16);
    } else if (base == 2) {
        skip_prefix(chr, end, 'b', 2);
    }

    const char *start = *chr;
    uint64_t value = 0;
    int res = PSTRING_OK;

    for (; *chr < end; (*chr)++) {
        int digit = digit_value(**chr);
        if (digit >= base)
            break;

        if (value > (UINT64_MAX - (uint64_t)digit) / (uint64_t)base)
            res = PSTRING_ERANGE;
        else
            value = value * (uint64_t)base + (uint64_t)digit;
    }

    if (*chr == start)
        return PSTRING_EINVAL;

    *out = res ? UINT64_MAX : value;
    return res;
}

int pstr__read_int64(
    int64_t *out, const char **chr, const char *end, int base
) {
    int negative = read_sign(chr, end);
    uint64_t limit = (uint64_t)INT64_MAX + (negative ? 1 : 0);
    uint64_t value;

    int res = pstr__read_uint64(&value, chr, end, base);
    if (res == PSTRING_EINVAL)
        return res;

    if (value > limit) {
        res = PSTRING_ERANGE;
        value = limit;
    }

    if (!negative)
        *out = (int64_t)value;
    else
        *out = value == limit ? INT64_MIN : -(int64_t)value;
    return res;
}

static const char *skip_digits(const char *chr, const char *end) {
    while (chr < end && *chr >= '0' && *chr <= '9')
        chr++;
    return chr;
}

static int skip_word(const char **chr, const char *end, const char *word) {
    size_t length = strlen(word);

    if ((size_t)(end - *chr) < length)
        return 0;

    for (size_t i = 0; i < length; i++)
        if (((*chr)[i] | 0x20) != word[i])
            return 0;

    *chr += length;
    return 1;
}

int pstr__read_double(double *out, const char **chr, const char *end) {
    const char *start = *chr;
    int negative = read_sign(chr, end);

    if (skip_word(chr, end, "infinity") || skip_word(chr, end, "inf")) {
        *out = negative ? -INFINITY : INFINITY;
        return PSTRING_OK;
    }

    if (skip_word(chr, end, "nan")) {
        *out = NAN;
        return PSTRING_OK;
    }

    const char *digits = *chr;
    const char *stop = skip_digits(digits, end);
    const char *dot = NULL;
    size_t count = (size_t)(stop - digits);

    if (stop < end && *stop == '.') {
        dot = stop;
        stop = skip_digits(dot + 1, end);
        count += (size_t)(stop - dot - 1);
    }

    if (count == 0)
        return PSTRING_EINVAL;

    if (stop < end && (*stop == 'e' || *stop == 'E')) {
        const char *exponent = stop + 1;
        read_sign(&exponent, end);
        const char *last = skip_digits(exponent, end);
        if (last > exponent)
            stop = last;
    }

    /* `strtod` needs a null-terminated string, with the decimal point of the
       current locale */
    const char *point = localeconv()->decimal_point;
    if (!point || !*point)
        point = ".";

    size_t length = (size_t)(stop - start);
    size_t size = length + strlen(point) + 1;
    char small[128];
    char *buffer = small;

    if (size > sizeof(small) && !(buffer = allocate(&standard_allocator, size)))
        return PSTRING_ENOMEM;

    size_t before = dot ? (size_t)(dot - start) : length;
    memcpy(buffer, start, before);
    buffer[before] = '\0';

    if (dot) {
        strcpy(&buffer[before], point);
        size_t after = before + strlen(point);
        memcpy(&buffer[after], dot + 1, (size_t)(stop - dot - 1));
        buffer[after + (size_t)(stop - dot - 1)] = '\0';
    }

    *out = strtod(buffer, NULL);
    *chr = stop;

    if (buffer != small)
        deallocate(&standard_allocator, buffer, size);

    return isinf(*out) ? PSTRING_ERANGE : PSTRING_OK;
}

/* Checks if a number was read and if it can end at `chr`. Stores its length
   in `length`. Without it, the number has to end where `str` does. */
static int is_complete(
    int *res, const pstring_t *str, const char *chr, size_t *length
) {
    if (*res != PSTRING_OK && *res != PSTRING_ERANGE)
        return 0;

    if (length) {
        *length = (size_t)(chr - pstrbuf(str));
    } else if (chr != pstrend(str)) {
        *res = PSTRING_EINVAL;
        return 0;
    }

    return 1;
}

static int valid_base(int base) {
    return base == 0 || (base >= 2 && base <= 36);
}

int pstrtoint64(int64_t *out, const pstring_t *str, size_t *length, int base) {
    if (!out || !str || !valid_base(base))
        return PSTRTHROW_EINVAL;

    int64_t value;
    const char *chr = pstrbuf(str);
    int res = pstr__read_int64(&value, &chr, pstrend(str), base);

    if (is_complete(&res, str, chr, length))
        *out = value;
    return res ? PSTRTHROW(res, NULL) : PSTRING_OK;
}

int pstrtouint64(
    uint64_t *out, const pstring_t *str, size_t *length, int base
) {
    if (!out || !str || !valid_base(base))
        return PSTRTHROW_EINVAL;

    uint64_t value = 0;
    const char *chr = pstrbuf(str);
    int negative = read_sign(&chr, pstrend(str));
    int res = pstr__read_uint64(&value, &chr, pstrend(str), base);

    if (negative && value != 0) {
        value = 0;
        res = PSTRING_ERANGE;
    }

    if (is_complete(&res, str, chr, length))
        *out = value;
    return res ? PSTRTHROW(res, NULL) : PSTRING_OK;
}

int pstrtodouble(double *out, const pstring_t *str, size_t *length) {
    if (!out || !str)
        return PSTRTHROW_EINVAL;

    double value;
    const char *chr = pstrbuf(str);
    int res = pstr__read_double(&value, &chr, pstrend(str));

    if (is_complete(&res, str, chr, length))
        *out = value;
    return res ? PSTRTHROW(res, NULL) : PSTRING_OK;
}
