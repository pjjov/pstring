/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include <cpolyfill/assert.h>
#include <cpolyfill/exception.h>
#include <cpolyfill/test.h>

#include <locale.h>
#include <math.h>
#include <string.h>
#include <time.h>

#include <pstring/pstring.h>

int test_format_int64(int seed, int rep) {
    static const struct {
        const char *text;
        int base;
        int result;
        int64_t value;
    } cases[] = {
        { "0", 10, 0, 0 },
        { "42", 10, 0, 42 },
        { "+42", 10, 0, 42 },
        { "-42", 10, 0, -42 },
        { "007", 10, 0, 7 },
        { "9223372036854775807", 10, 0, INT64_MAX },
        { "-9223372036854775808", 10, 0, INT64_MIN },
        { "9223372036854775808", 10, PSTRING_ERANGE, INT64_MAX },
        { "-9223372036854775809", 10, PSTRING_ERANGE, INT64_MIN },
        { "99999999999999999999999", 10, PSTRING_ERANGE, INT64_MAX },
        { "ff", 16, 0, 255 },
        { "0xFF", 16, 0, 255 },
        { "0xFF", 0, 0, 255 },
        { "-0x10", 0, 0, -16 },
        { "0b101", 0, 0, 5 },
        { "0b101", 2, 0, 5 },
        { "0b1", 16, 0, 0xB1 },
        { "017", 0, 0, 15 },
        { "0", 0, 0, 0 },
        { "Zz", 36, 0, 35 * 36 + 35 },
        { "", 10, PSTRING_EINVAL, -1 },
        { "-", 10, PSTRING_EINVAL, -1 },
        { "+-1", 10, PSTRING_EINVAL, -1 },
        { " 1", 10, PSTRING_EINVAL, -1 },
        { "1 ", 10, PSTRING_EINVAL, -1 },
        { "0x", 0, PSTRING_EINVAL, -1 },
        { "0xg", 16, PSTRING_EINVAL, -1 },
        { "08", 0, PSTRING_EINVAL, -1 },
        { "12a", 10, PSTRING_EINVAL, -1 },
        { "1", 1, PSTRING_EINVAL, -1 },
        { "1", 37, PSTRING_EINVAL, -1 },
    };

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        pstring_t str;
        int64_t value = -1;
        PF_ASSERT_ALWAYS_EQ(pstrwrap(&str, (char *)cases[i].text, 0, 0), 0);
        PF_ASSERT_ALWAYS_EQ(
            pstrtoint64(&value, &str, NULL, cases[i].base), cases[i].result
        );
        PF_ASSERT_ALWAYS(value == cases[i].value);
    }

    /* text after the number, also outside of the slice */
    pstring_t slice;
    size_t length = 99;
    int64_t value;
    PF_ASSERT_ALWAYS_EQ(pstrslice(&slice, PSTR("a12345"), 1, 3), 0);
    PF_ASSERT_ALWAYS_EQ(pstrtoint64(&value, &slice, NULL, 10), 0);
    PF_ASSERT_ALWAYS(value == 12);
    PF_ASSERT_ALWAYS_EQ(pstrtoint64(&value, PSTR("-7px"), &length, 10), 0);
    PF_ASSERT_ALWAYS(value == -7 && length == 2);
    PF_ASSERT_ALWAYS_EQ(pstrtoint64(&value, PSTR("0xyz"), &length, 0), 0);
    PF_ASSERT_ALWAYS(value == 0 && length == 1);
    PF_ASSERT_ALWAYS_EQ(
        pstrtoint64(&value, PSTR("px"), &length, 10), PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS(value == 0 && length == 1);

    return 0;
}

int test_format_uint64(int seed, int rep) {
    uint64_t value = 1;

    PF_ASSERT_ALWAYS_EQ(
        pstrtouint64(&value, PSTR("18446744073709551615"), NULL, 10), 0
    );
    PF_ASSERT_ALWAYS(value == UINT64_MAX);

    value = 1;
    PF_ASSERT_ALWAYS_EQ(
        pstrtouint64(&value, PSTR("18446744073709551616"), NULL, 10),
        PSTRING_ERANGE
    );
    PF_ASSERT_ALWAYS(value == UINT64_MAX);

    PF_ASSERT_ALWAYS_EQ(
        pstrtouint64(&value, PSTR("-1"), NULL, 10), PSTRING_ERANGE
    );
    PF_ASSERT_ALWAYS(value == 0);
    PF_ASSERT_ALWAYS_EQ(pstrtouint64(&value, PSTR("-0"), NULL, 10), 0);
    PF_ASSERT_ALWAYS_EQ(pstrtouint64(&value, PSTR("+8"), NULL, 10), 0);
    PF_ASSERT_ALWAYS(value == 8);
    PF_ASSERT_ALWAYS_EQ(
        pstrtouint64(&value, PSTR("-"), NULL, 10), PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS(value == 8);

    return 0;
}

static void check_doubles(void) {
    static const struct {
        const char *text;
        int result;
        double value;
    } cases[] = {
        { "0", 0, 0.0 },
        { "1.5", 0, 1.5 },
        { "-1.25e2", 0, -125.0 },
        { "+.5", 0, 0.5 },
        { "5.", 0, 5.0 },
        { "1E+3", 0, 1000.0 },
        { "0.1", 0, 0.1 },
        { "1.7976931348623157e308", 0, 1.7976931348623157e308 },
        { "5e-324", 0, 5e-324 },
        { "1e-999", 0, 0.0 },
        { "1e999", PSTRING_ERANGE, INFINITY },
        { "-1e999", PSTRING_ERANGE, -INFINITY },
        { "-Infinity", 0, -INFINITY },
        { "inf", 0, INFINITY },
        { "", PSTRING_EINVAL, 7.0 },
        { ".", PSTRING_EINVAL, 7.0 },
        { "-", PSTRING_EINVAL, 7.0 },
        { "e5", PSTRING_EINVAL, 7.0 },
        { "1e", PSTRING_EINVAL, 7.0 },
        { "1,5", PSTRING_EINVAL, 7.0 },
        { "0x10", PSTRING_EINVAL, 7.0 },
        { " 1", PSTRING_EINVAL, 7.0 },
    };

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        pstring_t str;
        double value = 7.0;
        PF_ASSERT_ALWAYS_EQ(pstrwrap(&str, (char *)cases[i].text, 0, 0), 0);
        PF_ASSERT_ALWAYS_EQ(pstrtodouble(&value, &str, NULL), cases[i].result);
        PF_ASSERT_ALWAYS(value == cases[i].value);
    }
}

int test_format_double(int seed, int rep) {
    double value = 0;
    size_t length;

    check_doubles();

    PF_ASSERT_ALWAYS_EQ(pstrtodouble(&value, PSTR("NaN"), NULL), 0);
    PF_ASSERT_ALWAYS(isnan(value));
    PF_ASSERT_ALWAYS_EQ(pstrtodouble(&value, PSTR("2.5em"), &length), 0);
    PF_ASSERT_ALWAYS(value == 2.5 && length == 3);

    /* longer than the buffer on the stack */
    pstring_t str = { 0 };
    PF_ASSERT_ALWAYS_EQ(pstrcats(&str, "1.", 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrinsertc(&str, 2, 500, '0'), 0);
    PF_ASSERT_ALWAYS_EQ(pstrcats(&str, "e1", 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrtodouble(&value, &str, NULL), 0);
    PF_ASSERT_ALWAYS(value == 10.0);
    pstrfree(&str);

    /* locales with a decimal comma, if one is installed */
    static const char *const locales[] = {
        "de_DE.UTF-8",
        "sr_RS.UTF-8",
        "fr_FR.UTF-8",
    };
    for (size_t i = 0; i < sizeof(locales) / sizeof(locales[0]); i++)
        if (setlocale(LC_NUMERIC, locales[i]))
            check_doubles();
    setlocale(LC_NUMERIC, "C");

    return 0;
}

int test_format_specifiers(int seed, int rep) {
    pstring_t str = { 0 };

    PF_ASSERT_ALWAYS_EQ(pstrfmt(&str, "%d%% of %Us", 5, (size_t)10), 0);
    PF_ASSERT_ALWAYS(pstrequals(&str, "5% of 10", 0));
    pstrclear(&str);

    PF_ASSERT_ALWAYS_EQ(
        pstrfmt(&str, "%*d|%.*s|%*.*f|%.f", 3, 7, 2, "abc", 5, 1, 2.5, 4.0), 0
    );
    PF_ASSERT_ALWAYS(pstrequals(&str, "  7|ab|  2.5|4", 0));
    pstrclear(&str);

    /* the longest one that is supported, 31 characters */
    PF_ASSERT_ALWAYS_EQ(
        pstrfmt(&str, "%00000000000000000000000000004Id", (int32_t)7), 0
    );
    PF_ASSERT_ALWAYS(pstrequals(&str, "0007", 0));

    /* on error, the string is left unchanged */
    PF_ASSERT_ALWAYS_EQ(
        pstrfmt(&str, "%000000000000000000000000000000000004Id", (int32_t)7),
        PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS_EQ(pstrfmt(&str, "100%"), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrfmt(&str, "100%."), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrequals(&str, "0007", 0));

    pstrfree(&str);
    return 0;
}

static int format_throws(
    pf_stream_t *dst, const char *spec, pstrfmt_args_t *args
) {
    int rc = pstrfprintf(dst, "some output");
    return rc ? rc : PSTRTHROW_EDOM;
}

int test_format_errors(int seed, int rep) {
    pstring_t str = { 0 };
    volatile int caught = 0;

    PF_ASSERT_ALWAYS_EQ(pstrcats(&str, "kept", 0), 0);

    /* the original error is returned */
    PF_ASSERT_ALWAYS_EQ(pstrfmt(&str, "a%!unknown%d", 1), PSTRING_ENOSYS);
    PF_ASSERT_ALWAYS_EQ(pstrfmt(&str, "a%!hex%", 1), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrequals(&str, "kept", 0));

    /* also restored before throwing */
    /* clang-format off */
    PF_TRY(pf_exception_thread_stack(), PSTRING_EXCEPTION, 0) {
        pstrfmt(&str, "%d%", 1);
    } PF_CATCH(ex) {
        caught = ex->code == PSTRING_EINVAL;
    } PF_TRY_END;
    /* clang-format on */

    PF_ASSERT_ALWAYS(caught);
    PF_ASSERT_ALWAYS(pstrequals(&str, "kept", 0));

    /* the same if the error was thrown by an encoder or registered function */
    PF_ASSERT_ALWAYS_EQ(pstrfmt_register('K', format_throws), 0);
    caught = 0;

    /* clang-format off */
    PF_TRY(pf_exception_thread_stack(), PSTRING_EXCEPTION, 0) {
        pstrfmt(&str, "a%!unknown%d", 1);
    } PF_CATCH(ex) {
        caught += ex->code == PSTRING_ENOSYS;
    } PF_TRY_END;

    PF_TRY(pf_exception_thread_stack(), PSTRING_EXCEPTION, 0) {
        pstrfmt(&str, "a%K");
    } PF_CATCH(ex) {
        caught += ex->code == PSTRING_EDOM;
    } PF_TRY_END;
    /* clang-format on */

    PF_ASSERT_ALWAYS_EQ(caught, 2);
    PF_ASSERT_ALWAYS(pstrequals(&str, "kept", 0));

    pstrfree(&str);
    return 0;
}

/* `%V`: two numbers with the given flags, width and precision */
static int format_pair(
    pf_stream_t *dst, const char *spec, pstrfmt_args_t *args
) {
    int width = strchr(spec, '*') ? va_arg(args->list, int) : 0;
    int first = va_arg(args->list, int);
    double second = va_arg(args->list, double);

    if (first < 0)
        return PSTRING_EDOM;
    return pstrfprintf(dst, "<%s %*d %.1f>", spec, width, first, second);
}

static int format_other(
    pf_stream_t *dst, const char *spec, pstrfmt_args_t *args
) {
    return pstrfprintf(dst, "[%s]", va_arg(args->list, const char *));
}

int test_format_register(int seed, int rep) {
    static const char reserved[] = "aAbBcdeEfFgGinopsuxXhHjlLtwzDIPU%!*.-+ #01";
    pstring_t str = { 0 };

    for (const char *chr = reserved; *chr; chr++)
        PF_ASSERT_ALWAYS_EQ(
            pstrfmt_register(*chr, format_pair), PSTRING_EINVAL
        );
    PF_ASSERT_ALWAYS_EQ(pstrfmt_register('\0', format_pair), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrfmt_register('\xff', format_pair), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrfmt_register('V', NULL), PSTRING_EINVAL);

    PF_ASSERT_ALWAYS_EQ(pstrfmt(&str, "%V", 1, 2.0), PSTRING_ENOSYS);
    PF_ASSERT_ALWAYS_EQ(pstrfmt_register('V', format_pair), 0);

    /* the arguments after it are read correctly */
    PF_ASSERT_ALWAYS_EQ(
        pstrfmt(&str, "%d%V%s %-*V%d", 0, 1, 2.5, "x", 3, 4, 5.5, 6), 0
    );
    PF_ASSERT_ALWAYS(pstrequals(&str, "0<%V 1 2.5>x <%-*V   4 5.5>6", 0));
    pstrclear(&str);

    PF_ASSERT_ALWAYS_EQ(pstrfmt(&str, "%!html%V", 1, 2.0), 0);
    PF_ASSERT_ALWAYS(pstrequals(&str, "&lt;%V 1 2.0&gt;", 0));

    PF_ASSERT_ALWAYS_EQ(pstrfmt(&str, "%V", -1, 2.0), PSTRING_EDOM);
    PF_ASSERT_ALWAYS(pstrequals(&str, "&lt;%V 1 2.0&gt;", 0));
    pstrclear(&str);

    PF_ASSERT_ALWAYS_EQ(pstrfmt_register('V', format_other), 0);
    PF_ASSERT_ALWAYS_EQ(pstrfmt(&str, "%V", "new"), 0);
    PF_ASSERT_ALWAYS(pstrequals(&str, "[new]", 0));

    pstrfree(&str);
    return 0;
}

static int tm_is(
    const struct tm *tm, int year, int mon, int mday, int hour, int min, int sec
) {
    return tm->tm_year == year - 1900 && tm->tm_mon == mon - 1
        && tm->tm_mday == mday && tm->tm_hour == hour && tm->tm_min == min
        && tm->tm_sec == sec && tm->tm_isdst == -1;
}

int test_format_ptime(int seed, int rep) {
    struct tm tm;
    long offset = 1;
    size_t length;

    PF_ASSERT_ALWAYS_EQ(
        pstrptime(
            &tm, &offset, PSTR("2026-12-09T14:05:07+01:30"), NULL, "%FT%T%z"
        ),
        0
    );
    PF_ASSERT_ALWAYS(tm_is(&tm, 2026, 12, 9, 14, 5, 7));
    PF_ASSERT_ALWAYS(tm.tm_wday == 3 && tm.tm_yday == 342);
    PF_ASSERT_ALWAYS(offset == 5400);

    /* offsets */
    PF_ASSERT_ALWAYS_EQ(pstrptime(&tm, &offset, PSTR("Z"), NULL, "%z"), 0);
    PF_ASSERT_ALWAYS(offset == 0);
    PF_ASSERT_ALWAYS_EQ(pstrptime(&tm, &offset, PSTR("-0800"), NULL, "%z"), 0);
    PF_ASSERT_ALWAYS(offset == -8 * 3600);
    PF_ASSERT_ALWAYS_EQ(pstrptime(&tm, &offset, PSTR("+05"), NULL, "%z"), 0);
    PF_ASSERT_ALWAYS(offset == 5 * 3600);
    PF_ASSERT_ALWAYS_EQ(
        pstrptime(&tm, &offset, PSTR("+1"), NULL, "%z"), PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS_EQ(
        pstrptime(&tm, &offset, PSTR("+01:"), NULL, "%z"), PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS_EQ(
        pstrptime(&tm, &offset, PSTR("+2400"), NULL, "%z"), PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS_EQ(pstrptime(&tm, &offset, PSTR("2026"), NULL, "%Y"), 0);
    PF_ASSERT_ALWAYS(offset == 0);

    /* names, 12-hour clock, spaces */
    PF_ASSERT_ALWAYS_EQ(
        pstrptime(
            &tm,
            NULL,
            PSTR("wed,  9 DEC 2026 02:05 pm"),
            NULL,
            "%a, %e %b %Y %I:%M %p"
        ),
        0
    );
    PF_ASSERT_ALWAYS(tm_is(&tm, 2026, 12, 9, 14, 5, 0));
    PF_ASSERT_ALWAYS_EQ(
        pstrptime(
            &tm,
            NULL,
            PSTR("Wednesday 9 December 2026 12 AM"),
            NULL,
            "%A %d %B %Y %I %p"
        ),
        0
    );
    PF_ASSERT_ALWAYS(tm_is(&tm, 2026, 12, 9, 0, 0, 0));
    PF_ASSERT_ALWAYS_EQ(pstrptime(&tm, NULL, PSTR("12 pm"), NULL, "%I %p"), 0);
    PF_ASSERT_ALWAYS(tm.tm_hour == 12);
    PF_ASSERT_ALWAYS_EQ(pstrptime(&tm, NULL, PSTR("May 2"), NULL, "%b %d"), 0);
    PF_ASSERT_ALWAYS(tm_is(&tm, 1900, 5, 2, 0, 0, 0));

    /* a weekday has to agree with the date */
    PF_ASSERT_ALWAYS_EQ(
        pstrptime(&tm, NULL, PSTR("Thu 2026-12-09"), NULL, "%a %F"),
        PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS_EQ(
        pstrptime(&tm, NULL, PSTR("3 2026-12-09"), NULL, "%u %F"), 0
    );
    PF_ASSERT_ALWAYS_EQ(
        pstrptime(&tm, NULL, PSTR("0 2026-12-13"), NULL, "%w %F"), 0
    );

    /* other shorthands, two-digit years, days of the year */
    PF_ASSERT_ALWAYS_EQ(
        pstrptime(&tm, NULL, PSTR("02/29/24 23:59"), NULL, "%D %R"), 0
    );
    PF_ASSERT_ALWAYS(tm_is(&tm, 2024, 2, 29, 23, 59, 0));
    PF_ASSERT_ALWAYS_EQ(pstrptime(&tm, NULL, PSTR("69"), NULL, "%y"), 0);
    PF_ASSERT_ALWAYS(tm.tm_year == 69);
    PF_ASSERT_ALWAYS_EQ(
        pstrptime(&tm, NULL, PSTR("2024 060"), NULL, "%Y %j"), 0
    );
    PF_ASSERT_ALWAYS(tm_is(&tm, 2024, 2, 29, 0, 0, 0) && tm.tm_yday == 59);
    PF_ASSERT_ALWAYS_EQ(
        pstrptime(&tm, NULL, PSTR("2023 366"), NULL, "%Y %j"), PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS_EQ(
        pstrptime(&tm, NULL, PSTR("20261209"), NULL, "%Y%m%d"), 0
    );
    PF_ASSERT_ALWAYS(tm_is(&tm, 2026, 12, 9, 0, 0, 0));
    PF_ASSERT_ALWAYS_EQ(
        pstrptime(&tm, NULL, PSTR("100%"), NULL, "%S%%"), PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS_EQ(pstrptime(&tm, NULL, PSTR("60%"), NULL, "%S%%"), 0);
    PF_ASSERT_ALWAYS_EQ(pstrptime(&tm, NULL, PSTR("a\t\n b"), NULL, "a%nb"), 0);
    PF_ASSERT_ALWAYS_EQ(pstrptime(&tm, NULL, PSTR("ab"), NULL, "a b"), 0);

    /* dates that don't exist */
    PF_ASSERT_ALWAYS_EQ(
        pstrptime(&tm, NULL, PSTR("2026-04-31"), NULL, "%F"), PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS_EQ(
        pstrptime(&tm, NULL, PSTR("2100-02-29"), NULL, "%F"), PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS_EQ(
        pstrptime(&tm, NULL, PSTR("2000-02-29"), NULL, "%F"), 0
    );
    PF_ASSERT_ALWAYS_EQ(
        pstrptime(&tm, NULL, PSTR("2026-13-01"), NULL, "%F"), PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS_EQ(
        pstrptime(&tm, NULL, PSTR("24:00"), NULL, "%R"), PSTRING_EINVAL
    );

    /* trailing text */
    PF_ASSERT_ALWAYS_EQ(
        pstrptime(&tm, NULL, PSTR("2026-12-09 rest"), NULL, "%F"),
        PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS_EQ(
        pstrptime(&tm, NULL, PSTR("2026-12-09 rest"), &length, "%F"), 0
    );
    PF_ASSERT_ALWAYS(length == 10);

    /* mismatches and unsupported specifiers */
    PF_ASSERT_ALWAYS_EQ(
        pstrptime(&tm, NULL, PSTR("2026/12/09"), NULL, "%F"), PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS_EQ(
        pstrptime(&tm, NULL, PSTR(""), NULL, "%Y"), PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS_EQ(
        pstrptime(&tm, NULL, PSTR("x"), NULL, "%c"), PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS_EQ(
        pstrptime(&tm, NULL, PSTR("UTC"), NULL, "%Z"), PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS_EQ(
        pstrptime(&tm, NULL, PSTR("1"), NULL, "%"), PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS_EQ(
        pstrptime(NULL, NULL, PSTR("1"), NULL, "%d"), PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS_EQ(pstrptime(&tm, NULL, NULL, NULL, "%d"), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(
        pstrptime(&tm, NULL, PSTR("1"), NULL, NULL), PSTRING_EINVAL
    );

    /* what pstrftime writes is read back */
    struct tm date = { 0 };
    date.tm_year = 1999 - 1900;
    date.tm_mon = 0;
    date.tm_mday = 5;
    date.tm_hour = 7;
    date.tm_min = 8;
    date.tm_sec = 9;
    date.tm_wday = 2;
    date.tm_yday = 4;

    const char *formats[] = {
        "%a %b %e %H:%M:%S %Y",
        "%A, %d %B %Y %I:%M:%S %p",
        "%F %T",
        "%D %R:%S %j",
    };
    pstring_t text = { 0 };
    for (size_t i = 0; i < sizeof(formats) / sizeof(formats[0]); i++) {
        pstrclear(&text);
        PF_ASSERT_ALWAYS_EQ(pstrftime(&text, formats[i], &date), 0);
        PF_ASSERT_ALWAYS_EQ(pstrptime(&tm, NULL, &text, NULL, formats[i]), 0);
        PF_ASSERT_ALWAYS(tm_is(&tm, 1999, 1, 5, 7, 8, 9));
        PF_ASSERT_ALWAYS(tm.tm_wday == 2 && tm.tm_yday == 4);
    }
    pstrfree(&text);
    return 0;
}

const pf_test_t suite_format[] = {
    { test_format_int64, "/pstring/format/int64" },
    { test_format_uint64, "/pstring/format/uint64" },
    { test_format_double, "/pstring/format/double" },
    { test_format_specifiers, "/pstring/format/specifiers" },
    { test_format_register, "/pstring/format/register" },
    { test_format_errors, "/pstring/format/errors" },
    { test_format_ptime, "/pstring/format/ptime" },
    { 0 },
};
