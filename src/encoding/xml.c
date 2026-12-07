/*  pstring - fully-featured string library for C

    Copyright 2025-2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include "common.h"

int pstrenc_xml(pstring_t *dst, const pstring_t *src) {
    if (!dst || !src)
        return PSTRTHROW_EINVAL;

    if (pstrreserve(dst, pstrlen(src)))
        return PSTRTHROW_ENOMEM;

    pstring_t search;
    pstrslice(&search, src, 0, pstrlen(src));

    const char *match, *prev = pstrbuf(src);
    const char *end = pstrend(src);
    size_t i = 0;

    while ((match = pstrpbrk(&search, "<>&\"'"))) {
        if (pstrreserve(dst, i + match - prev + 6))
            return THROW_RESTORE(dst, PSTRTHROW_ENOMEM);

        char *out = pstrend(dst);
        memcpy(&out[i], prev, match - prev);
        i += match - prev;

        switch (*match) {
            /* clang-format off */
        case '<':  memcpy(&out[i], "&lt;", 4);   i += 4; break;
        case '>':  memcpy(&out[i], "&gt;", 4);   i += 4; break;
        case '&':  memcpy(&out[i], "&amp;", 5);  i += 5; break;
        case '"':  memcpy(&out[i], "&quot;", 6); i += 6; break;
        case '\'': memcpy(&out[i], "&#39;", 5);  i += 5; break;
            /* clang-format on */
        }

        prev = match + 1;
        pstrrange(&search, NULL, prev, end);
    }

    /* the characters before could have taken up the space for the rest */
    if (pstrreserve(dst, i + (end - prev)))
        return THROW_RESTORE(dst, PSTRTHROW_ENOMEM);

    memcpy(&pstrend(dst)[i], prev, end - prev);
    pstr__setlen(dst, pstrlen(dst) + i + (end - prev));
    return PSTRING_OK;
}

/* Decodes a character reference, `#` followed by decimal digits or `x` and
   hexadecimal digits. Returns the length written to `out`. */
static int decode_xml_number(char *out, const pstring_t *entity) {
    size_t len = pstrlen(entity);
    size_t i = 1;
    uint32_t base = 10, code = 0;

    if (len > 1 && (pstrget(entity, 1) == 'x' || pstrget(entity, 1) == 'X')) {
        base = 16;
        i = 2;
    }

    if (i >= len)
        return PSTRING_EDECODE;

    for (; i < len; i++) {
        char c = pstrget(entity, i);
        uint32_t digit = (uint32_t)(base == 16 ? hex2num(c) : dec2num(c));

        if (digit >= base)
            return PSTRING_EDECODE;

        code = code * base + digit;

        if (code > 0x10FFFF)
            return PSTRING_EDECODE;
    }

    if (code == 0 || (code >= 0xD800 && code <= 0xDFFF))
        return PSTRING_EDECODE;

    return (int)(pstr_write_utf8(out, code) - out);
}

/* Decodes the entity between `&` and `;`. Returns the length written to
   `out`, or EDECODE for an unknown entity. */
static int decode_xml(char *out, const pstring_t *entity) {
    static const struct {
        const char *name;
        char value;
    } names[] = {
        { "amp", '&' },  { "lt", '<' },    { "gt", '>' },
        { "quot", '"' }, { "apos", '\'' },
    };

    if (pstrlen(entity) > 0 && pstrget(entity, 0) == '#')
        return decode_xml_number(out, entity);

    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        if (pstrequals(entity, names[i].name, 0)) {
            out[0] = names[i].value;
            return 1;
        }
    }

    return PSTRING_EDECODE;
}

int pstrdec_xml(pstring_t *dst, const pstring_t *src) {
    if (!dst || !src)
        return PSTRTHROW_EINVAL;

    if (pstrreserve(dst, pstrlen(src)))
        return PSTRTHROW_ENOMEM;

    pstring_t search;
    pstrslice(&search, src, 0, pstrlen(src));

    const char *amp, *semi;
    const char *prev = pstrbuf(src);
    const char *end = pstrend(src);
    size_t i = 0;
    int shift;

    while ((amp = pstrchr(&search, '&'))) {
        if (pstrreserve(dst, i + amp - prev + 6))
            return THROW_RESTORE(dst, PSTRTHROW_ENOMEM);

        /* copy unescaped chunk */
        char *out = pstrend(dst);
        memcpy(&out[i], prev, amp - prev);
        i += amp - prev;

        /* find semicolon */
        pstrrange(&search, NULL, amp, end);
        if (!(semi = pstrchr(&search, ';')))
            return THROW_RESTORE(dst, PSTRTHROW_EDECODE);

        /* decode character entity */
        pstrrange(&search, NULL, amp + 1, semi);
        if ((shift = decode_xml(&out[i], &search)) < 0)
            return THROW_RESTORE(dst, PSTRTHROW_EDECODE);

        i += (size_t)shift;
        prev = semi + 1;
        pstrrange(&search, NULL, prev, end);
    }

    memcpy(&pstrend(dst)[i], prev, end - prev);
    pstr__setlen(dst, pstrlen(dst) + i + (end - prev));
    return PSTRING_OK;
}
