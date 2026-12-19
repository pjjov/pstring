/*  pstring - fully-featured string library for C

    Copyright 2025-2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include "common.h"

/* Bytes from 0x80 up are UTF-8 and are not escaped. Neither is `/`, whose
   escape is optional. */
static inline int is_json_esc(unsigned char c) {
    return c < 0x20 || c == '\\' || c == '"';
}

int pstrenc_json(pstring_t *dst, const pstring_t *src) {
    if (!dst || !src)
        return PSTRTHROW_EINVAL;

    if (pstrreserve(dst, pstrlen(src)))
        return PSTRTHROW_ENOMEM;

    const char *hexdigits = HEXDIGITS;
    const char *curr = pstrbuf(src);
    const char *end = pstrend(src);
    size_t i;

    /* the terminator is restored if growing `dst` fails */
    pstr__guard_t guard;
    pstr__guard_begin(&guard);

    for (i = 0; curr < end; i++, curr++) {
        if (pstrreserve(dst, i + 6))
            return pstr__guard_return(
                &guard, THROW_RESTORE(dst, PSTRTHROW_ENOMEM)
            );

        unsigned char c = (unsigned char)*curr;
        char *out = pstrend(dst);
        if (is_json_esc(c))
            out[i++] = '\\';

        switch (*curr) {
            /* clang-format off */
        case '\b': out[i] = 'b'; break;
        case '\f': out[i] = 'f'; break;
        case '\n': out[i] = 'n'; break;
        case '\r': out[i] = 'r'; break;
        case '\t': out[i] = 't'; break;
            /* clang-format on */
        default:
            if (c < 0x20) {
                memcpy(&out[i], "u00", 3);
                out[i + 3] = hexdigits[c >> 4];
                out[i + 4] = hexdigits[c & 0xF];
                i += 4;
            } else {
                out[i] = *curr;
            }

            break;
        }
    }

    pstr__guard_end(&guard);
    pstr__setlen(dst, pstrlen(dst) + i);
    return PSTRING_OK;
}

/* Reads a `\uXXXX` escape at `chr` into `out`. */
static int read_json_unicode(const char *chr, const char *end, uint32_t *out) {
    if (end - chr < 6 || chr[0] != '\\' || chr[1] != 'u')
        return PSTRING_EDECODE;

    uint32_t code = 0;

    for (int i = 2; i < 6; i++) {
        uint8_t hex = (uint8_t)hex2num(chr[i]);
        if (hex >= 16)
            return PSTRING_EDECODE;

        code = (code << 4) | hex;
    }

    *out = code;
    return PSTRING_OK;
}

int pstrdec_json(pstring_t *dst, const pstring_t *src) {
    if (!dst || !src)
        return PSTRTHROW_EINVAL;

    if (pstrreserve(dst, pstrlen(src)))
        return PSTRTHROW_ENOMEM;

    pstring_t search;
    pstrslice(&search, src, 0, pstrlen(src));

    const char *match, *prev = pstrbuf(src);
    const char *end = pstrend(src);
    char *out = pstrend(dst);

    while ((match = pstrchr(&search, '\\'))) {
        memcpy(out, prev, match - prev);
        out += match - prev;
        prev = match + 2;

        if (&match[1] >= end)
            return THROW_RESTORE(dst, PSTRTHROW_EDECODE);

        switch (match[1]) {
            /* clang-format off */
        case '\\': *out++ = '\\'; break;
        case '\'': *out++ = '\''; break;
        case '/':  *out++ = '/';  break;
        case '"':  *out++ = '"';  break;
        case 'b':  *out++ = '\b'; break;
        case 'f':  *out++ = '\f'; break;
        case 'n':  *out++ = '\n'; break;
        case 'r':  *out++ = '\r'; break;
        case 't':  *out++ = '\t'; break;
            /* clang-format on */

        case 'u': {
            uint32_t code, low;

            if (read_json_unicode(match, end, &code))
                return THROW_RESTORE(dst, PSTRTHROW_EDECODE);

            prev = match + 6;

            if (code >= 0xD800 && code <= 0xDFFF) {
                /* a pair of surrogates is one character */
                if (code <= 0xDBFF && !read_json_unicode(prev, end, &low)
                    && low >= 0xDC00 && low <= 0xDFFF) {
                    code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
                    prev += 6;
                } else {
                    code = 0xFFFD;
                }
            }

            out = pstr_write_utf8(out, code);
            break;
        }

        default:
            return THROW_RESTORE(dst, PSTRTHROW_EDECODE);
        }

        pstrrange(&search, NULL, prev, pstrend(src));
    }

    memcpy(out, prev, end - prev);
    out += end - prev;

    pstr__setlen(dst, out - pstrbuf(dst));
    return PSTRING_OK;
}
