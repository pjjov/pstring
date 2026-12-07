/*  pstring - fully-featured string library for C

    Copyright 2025-2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include "common.h"

static inline int is_url_safe(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')
        || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '~'
        || c == '.';
}

int pstrenc_url(pstring_t *dst, const pstring_t *src) {
    if (!dst || !src)
        return PSTRTHROW_EINVAL;

    const char *in = pstrbuf(src);
    size_t length = pstrlen(src);
    size_t required = length;

    for (size_t i = 0; i < length; i++)
        if (!is_url_safe(in[i]))
            required += 2;

    if (pstrreserve(dst, required))
        return PSTRTHROW_ENOMEM;

    const char *hexdigits = HEXDIGITS;
    char *out = pstrend(dst);

    for (size_t i = 0; i < length; i++) {
        if (is_url_safe(in[i])) {
            *out++ = in[i];
        } else {
            *out++ = '%';
            *out++ = hexdigits[(in[i] & 0xF0) >> 4];
            *out++ = hexdigits[in[i] & 0x0F];
        }
    }

    pstr__setlen(dst, pstrlen(dst) + required);
    return PSTRING_OK;
}

int pstrdec_url(pstring_t *dst, const pstring_t *src) {
    if (!dst || !src)
        return PSTRTHROW_EINVAL;

    if (pstrreserve(dst, pstrlen(src)))
        return PSTRTHROW_ENOMEM;

    char *out = pstrend(dst);
    const char *end = pstrend(src);
    const char *prev = pstrbuf(src);
    const char *escape;
    pstring_t search;

    pstrrange(&search, NULL, prev, end);

    while ((escape = pstrchr(&search, '%'))) {
        /* an incomplete escape at the end is kept */
        if (end - escape < 3)
            break;

        memcpy(out, prev, escape - prev);
        out += escape - prev;

        char hi = hex2num(escape[1]);
        char lo = hex2num(escape[2]);

        if (hi > 16 || lo > 16)
            return THROW_RESTORE(dst, PSTRTHROW_EDECODE);

        *out++ = hi * 16 + lo;
        prev = escape + 3;
        pstrrange(&search, NULL, prev, end);
    }

    memcpy(out, prev, end - prev);
    out += end - prev;

    pstr__setlen(dst, out - pstrbuf(dst));
    return PSTRING_OK;
}
