/*  pstring - fully-featured string library for C

    Copyright 2025-2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include <pstring/core.h>
#include <pstring/encoding.h>
#include <pstring/format.h>
#include <pstring/io.h>

#include "../stream.h"
#include <cpolyfill/exception.h>
#include <cpolyfill/io.h>
#include <wchar.h>

#include <limits.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

int pstrftime(pstring_t *dst, const char *fmt, const struct tm *src) {
    if (!dst || !fmt || !src)
        return PSTRTHROW_EINVAL;

    if (pstrreserve(dst, strlen(fmt) * 2))
        return PSTRING_ENOMEM;

    size_t space = pstrcap(dst) - pstrlen(dst);
    size_t written = strftime(pstrend(dst), space, fmt, src);
    pstr__setlen(dst, pstrlen(dst) + written);
    return written > 0 ? PSTRING_OK : PSTRTHROW_ENOMEM;
}

/* Longest format specifier, including the terminator. */
#define FORMAT_MAX 32

/* Specifiers that can't be registered: the standard ones with their length
   modifiers, up to C23, and the ones of this library. */
#define FORMAT_RESERVED    \
    "aAbBcdeEfFgGinopsuxX" \
    "hHjlLtwz"             \
    "DIPU"

static pstrfmt_fn *registered['z' + 1];

static int format_next(
    pf_stream_t *dst, const char **esc, pstrfmt_args_t *args
);

/* Checks if `chr` is a letter that can be registered. */
static int format_custom(char chr) {
    int letter = (chr >= 'a' && chr <= 'z') || (chr >= 'A' && chr <= 'Z');
    return letter && !strchr(FORMAT_RESERVED, chr);
}

int pstrfmt_register(char chr, pstrfmt_fn *fn) {
    if (!format_custom(chr) || !fn)
        return PSTRTHROW_EINVAL;

    registered[(int)chr] = fn;
    return PSTRING_OK;
}

/* Registered functions and encoders can throw, which would skip the clean-up.
   These return the code instead, and it's thrown again at the end. */
/* clang-format off */
static int call_specifier(
    pstrfmt_fn *fn, pf_stream_t *dst, const char *spec, pstrfmt_args_t *args
) {
    volatile int rc = PSTRING_OK;

    PF_TRY(pf_exception_thread_stack(), PSTRING_EXCEPTION, 0) {
        rc = fn(dst, spec, args);
    } PF_CATCH(e) {
        rc = e->code;
    } PF_TRY_END;

    return rc;
}

static int call_encoder(
    pstring_t *dst, const pstring_t *src, const char *encoding
) {
    volatile int rc = PSTRING_OK;

    PF_TRY(pf_exception_thread_stack(), PSTRING_EXCEPTION, 0) {
        rc = pstrenc(dst, src, encoding);
    } PF_CATCH(e) {
        rc = e->code;
    } PF_TRY_END;

    return rc;
}
/* clang-format on */

/* Copies a format specifier to `buffer`, unless it's too long. */
static int format_parse(const char **esc, char *buffer) {
    const char *start = *esc;
    const char *curr = *esc + 1;
    int precision = PSTRING_FALSE;

    for (char c; (c = *curr); curr++)
        if (c != '#' && c != '-' && c != '+' && c != '0' && c != ' ')
            break;

    while (*curr == '.' || *curr == '*' || (*curr >= '0' && *curr <= '9')) {
        if (*curr == '.') {
            if (precision)
                break;
            precision = PSTRING_TRUE;
        }

        curr++;
    }

    switch (*curr) {
    case 'h':
    case 'l':
        if (curr[1] == curr[0])
            curr++;
    case 'L':
    case 'z':
    case 'j':
    case 't':
        curr++;
    default:
        break;
    }

    if (*curr)
        curr++;

    if (curr - start < FORMAT_MAX) {
        memcpy(buffer, start, curr - start);
        buffer[curr - start] = '\0';
    } else {
        return PSTRING_EINVAL;
    }

    *esc = curr;
    return (int)(curr - start);
}

static int format_unsigned(
    unsigned long long *value, char chr, pstrfmt_args_t *args
) {
    uintmax_t max;

    switch (chr) {
        /* clang-format off */
    case 'b': max = (uint8_t)va_arg(args->list, unsigned int);  break;
    case 'w': max = (uint16_t)va_arg(args->list, unsigned int); break;
    case 'd': max = va_arg(args->list, uint32_t);               break;
    case 'q': max = va_arg(args->list, uint64_t);               break;
    case 'm': max = va_arg(args->list, uintmax_t);              break;
    case 'p': max = va_arg(args->list, uintptr_t);              break;
    case 's': max = va_arg(args->list, size_t);                 break;
    default: return PSTRING_EINVAL;
        /* clang-format on */
    }

    if (max > ULLONG_MAX)
        return PSTRING_ERANGE;

    *value = max;
    return PSTRING_OK;
}

static int format_signed(long long *value, char chr, pstrfmt_args_t *args) {
    intmax_t max;

    switch (chr) {
        /* clang-format off */
    case 'b': max = (int8_t)va_arg(args->list, int);  break;
    case 'w': max = (int16_t)va_arg(args->list, int); break;
    case 'd': max = va_arg(args->list, int32_t);      break;
    case 'q': max = va_arg(args->list, int64_t);      break;
    case 'm': max = va_arg(args->list, intmax_t);     break;
    case 'p': max = va_arg(args->list, intptr_t);     break;
    case 'P': max = va_arg(args->list, ptrdiff_t);    break;
    default: return PSTRING_EINVAL;
        /* clang-format on */
    }

    if (max > LLONG_MAX || max < LLONG_MIN)
        return PSTRING_ERANGE;

    *value = max;
    return PSTRING_OK;
}

static int format_parse_enc(const char **esc, char *out, int max) {
    const char *end, *start = *esc;

    for (end = start; *end != '%'; end++)
        if (*end == '\0')
            return PSTRING_EINVAL;

    if (end - start >= max)
        return PSTRING_EINVAL;

    memcpy(out, start, end - start);
    out[end - start] = '\0';
    *esc = end;
    return PSTRING_OK;
}

static int format_encoded(
    pstring_t *dst, const char **esc, pstrfmt_args_t *args
) {
    pstring_t buf = { 0 };
    pf_stream_t stream;
    char format[32];

    if (format_parse_enc(esc, format, 32))
        return PSTRING_EINVAL;
    if (pf_stream_pstring(&stream, &buf))
        return PSTRING_ENOMEM;

    const char *encoding = format;
    if (0 == strcmp(format, "*"))
        encoding = va_arg(args->list, const char *);

    int result = format_next(&stream, esc, args);
    if (result == PSTRING_OK)
        result = call_encoder(dst, &buf, encoding);

    pf_stream_close(&stream);
    pstrfree(&buf);
    return result;
}

static int format_std(
    pf_stream_t *dst, const char *fmt, int len, pstrfmt_args_t *args
) {
    /*
        Calling `vprintf` consumes the `va_list`, causing undefined behaviour.
        To solve this, we call printf by manually passing arguments.
    */

    const char *hasWidth = NULL;
    const char *hasPrec = NULL;

    int width, prec;
    int result = PSTRING_EINVAL;

    if ((hasWidth = strchr(fmt, '*'))) {
        width = va_arg(args->list, int);

        if ((hasPrec = strchr(hasWidth + 1, '*')))
            prec = va_arg(args->list, int);
    }

    char type = fmt[len - 1];
    char mod = len >= 2 ? fmt[len - 2] : '\0';
    int ll = (len >= 3 && fmt[len - 2] == 'l' && fmt[len - 3] == 'l');

    /* clang-format off */

#define PRINTF_2(TYPE) \
    result = pf_stream_printf(dst, fmt, width, prec, va_arg(args->list, TYPE))
#define PRINTF_1(TYPE) \
    result = pf_stream_printf(dst, fmt, width, va_arg(args->list, TYPE))
#define PRINTF_0(TYPE) \
    result = pf_stream_printf(dst, fmt, va_arg(args->list, TYPE))

#define SWITCH(X)                           \
    switch (type) {                         \
    case 'd': case 'i': case 'X':           \
    case 'u': case 'o': case 'x':           \
        if (mod == 'l' && ll) X(long long); \
        else if (mod == 'l')  X(long);      \
        else if (mod == 'j')  X(intmax_t);  \
        else if (mod == 'z')  X(size_t);    \
        else if (mod == 't')  X(ptrdiff_t); \
        else                  X(int);       \
        break;                              \
    case 'f': case 'F':                     \
    case 'e': case 'E':                     \
    case 'g': case 'G':                     \
    case 'a': case 'A':                     \
        if (mod == 'L') X(long double);     \
        else            X(double);          \
        break;                              \
    case 'c':                               \
        if (mod == 'L') X(wint_t);          \
        else            X(int);             \
        break;                              \
    case 's': case 'p': case 'n':           \
        X(void *);                          \
        break;                              \
    }

    /* clang-format on */

    if (hasPrec) {
        SWITCH(PRINTF_2);
    } else if (hasWidth) {
        SWITCH(PRINTF_1);
    } else {
        SWITCH(PRINTF_0);
    }

#undef PRINTF_0
#undef PRINTF_1
#undef PRINTF_2
#undef SWITCH

    /* pf_stream_printf gives the number of bytes written. */
    return result < 0 ? result : PSTRING_OK;
}

static int format_next(
    pf_stream_t *dst, const char **esc, pstrfmt_args_t *args
) {
    /* zeroed, with space for replacing the last character with `lld` */
    char format[FORMAT_MAX + 2] = { 0 };
    int len = format_parse(esc, format);

    if (len < 0)
        return len;

    switch (format[len - 1]) {
    case '%':
        /* a single one is incomplete */
        return len == 2 ? pf_stream_write_all(dst, "%", 1) : PSTRING_EINVAL;

    case 'P': {
        pstring_t *arg = va_arg(args->list, pstring_t *);
        return pf_stream_write_all(dst, pstrbuf(arg), pstrlen(arg));
    }

    case '!': {
        pstring_t enc = { 0 };

        int result = format_encoded(&enc, esc, args);
        if (result == PSTRING_OK)
            result = pf_stream_write_all(dst, pstrbuf(&enc), pstrlen(&enc));

        pstrfree(&enc);
        return result;
    }

    case 'D': {
        const char *fmt = va_arg(args->list, const char *);
        const struct tm *tp = va_arg(args->list, const struct tm *);

        char buffer[256];
        if (0 == strftime(buffer, 256, fmt, tp))
            return PSTRING_EINVAL;

        size_t fmtlen = pstr__nlen(buffer, 256);
        return pf_stream_write_all(dst, buffer, fmtlen);
    }

    case 'U': {
        if (strchr(format, '*'))
            return PSTRING_EINVAL;

        unsigned long long value;
        if (format_unsigned(&value, *(*esc)++, args))
            return PSTRING_EINVAL;

        format[len - 1] = 'l';
        format[len] = 'l';
        format[len + 1] = 'u';
        return pstr__stream_printf(dst, format, value);
    }

    case 'I': {
        if (strchr(format, '*'))
            return PSTRING_EINVAL;

        long long value;
        if (format_signed(&value, *(*esc)++, args))
            return PSTRING_EINVAL;

        format[len - 1] = 'l';
        format[len] = 'l';
        format[len + 1] = 'd';
        return pstr__stream_printf(dst, format, value);
    }

    default:
        if (!format_custom(format[len - 1]))
            return format_std(dst, format, len, args);

        pstrfmt_fn *fn = registered[(int)format[len - 1]];
        return fn ? call_specifier(fn, dst, format, args) : PSTRING_ENOSYS;
    }
}

/* Leaves throwing the result to the callers, which have to clean up first. */
static int format_all(pf_stream_t *stream, const char *fmt, va_list list) {
    pstrfmt_args_t args;
    const char *next;
    int rc = PSTRING_OK;

    va_copy(args.list, list);

    while (!rc && (next = strchr(fmt, '%'))) {
        if (next > fmt)
            rc = pf_stream_write_all(stream, fmt, next - fmt);
        if (!rc)
            rc = format_next(stream, &next, &args);
        fmt = next;
    }

    if (!rc && *fmt)
        rc = pf_stream_write_all(stream, fmt, strlen(fmt));

    va_end(args.list);
    return rc;
}

int pstrfmtv(pstring_t *dst, const char *fmt, va_list args) {
    if (!dst || !fmt)
        return PSTRTHROW_EINVAL;

    pf_stream_t stream;
    if (pf_stream_pstring(&stream, dst))
        return PSTRTHROW_EINVAL;

    size_t original = pstrlen(dst);
    int rc = format_all(&stream, fmt, args);
    pf_stream_close(&stream);

    if (rc) {
        pstr__setlen(dst, original);
        return PSTRTHROW(rc, NULL);
    }

    return PSTRING_OK;
}

int pstrfmt(pstring_t *dst, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int result = pstrfmtv(dst, fmt, args);
    va_end(args);
    return result;
}

int pstrprintf(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int result = pstrvprintf(fmt, args);
    va_end(args);
    return result;
}

int pstrvprintf(const char *fmt, va_list args) {
    pf_stream_t stream;

    if (pf_stream_from_file(&stream, stdout, false))
        return PSTRTHROW_EINVAL;

    return pstrvfprintf(&stream, fmt, args);
}

int pstrerrorf(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int result = pstrverrorf(fmt, args);
    va_end(args);
    return result;
}

int pstrverrorf(const char *fmt, va_list args) {
    pf_stream_t stream;

    if (pf_stream_from_file(&stream, stderr, false))
        return PSTRTHROW_EINVAL;

    return pstrvfprintf(&stream, fmt, args);
}

int pstrfprintf(pf_stream_t *stream, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int result = pstrvfprintf(stream, fmt, args);
    va_end(args);
    return result;
}

int pstrvfprintf(pf_stream_t *stream, const char *fmt, va_list args) {
    if (!stream || !fmt)
        return PSTRTHROW_EINVAL;

    int rc = format_all(stream, fmt, args);
    return rc ? PSTRTHROW(rc, NULL) : PSTRING_OK;
}
