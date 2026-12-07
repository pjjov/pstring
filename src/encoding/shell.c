/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include "common.h"

/* Characters that never have a special meaning in a word. */
#define SHELL_SAFE                                         \
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz" \
    "0123456789_@%+:,./-"

/* Characters that split or expand a word, unless they are quoted. */
#define SHELL_SPECIAL " \t\r\n|&;<>()$`*?[]{}~#!"

int pstrenc_shell(pstring_t *dst, const pstring_t *src) {
    if (!dst || !src)
        return PSTRTHROW_EINVAL;

    const char *in = pstrbuf(src);
    size_t length = pstrlen(src);

    if (length > 0 && pstrspn(src, SHELL_SAFE) == length) {
        if (pstrreserve(dst, length))
            return PSTRING_ENOMEM;

        memcpy(pstrend(dst), in, length);
        pstr__setlen(dst, pstrlen(dst) + length);
        return PSTRING_OK;
    }

    size_t required = length + 2;
    for (size_t i = 0; i < length; i++) {
        if (in[i] == '\0')
            return PSTRTHROW_EENCODE;
        if (in[i] == '\'')
            required += 3;
    }

    if (pstrreserve(dst, required))
        return PSTRING_ENOMEM;

    char *out = pstrend(dst);
    *out++ = '\'';

    for (size_t i = 0; i < length; i++) {
        if (in[i] == '\'') {
            memcpy(out, "'\\''", 4);
            out += 4;
        } else {
            *out++ = in[i];
        }
    }

    *out++ = '\'';
    pstr__setlen(dst, pstrlen(dst) + required);
    return PSTRING_OK;
}

int pstrdec_shell(pstring_t *dst, const pstring_t *src) {
    if (!dst || !src)
        return PSTRTHROW_EINVAL;

    /* quotes are only removed */
    if (pstrreserve(dst, pstrlen(src)))
        return PSTRING_ENOMEM;

    const char *chr = pstrbuf(src);
    const char *end = pstrend(src);
    char *out = pstrend(dst);
    char quote = '\0';

    for (; chr < end; chr++) {
        if (*chr == '\0')
            return THROW_RESTORE(dst, PSTRTHROW_EDECODE);

        if (quote == '\'') {
            if (*chr == '\'')
                quote = '\0';
            else
                *out++ = *chr;
        } else if (*chr == '\\') {
            if (++chr == end || *chr == '\0')
                return THROW_RESTORE(dst, PSTRTHROW_EDECODE);
            if (*chr == '\n')
                continue; /* joins two lines */

            /* only some characters can be escaped in double quotes */
            if (quote && *chr != '$' && *chr != '`' && *chr != '"'
                && *chr != '\\')
                *out++ = '\\';
            *out++ = *chr;
        } else if (quote) {
            if (*chr == '$' || *chr == '`')
                return THROW_RESTORE(dst, PSTRTHROW_EDECODE);
            if (*chr == '"')
                quote = '\0';
            else
                *out++ = *chr;
        } else if (*chr == '\'' || *chr == '"') {
            quote = *chr;
        } else if (strchr(SHELL_SPECIAL, *chr)) {
            return THROW_RESTORE(dst, PSTRTHROW_EDECODE);
        } else {
            *out++ = *chr;
        }
    }

    if (quote)
        return THROW_RESTORE(dst, PSTRTHROW_EDECODE);

    pstr__setlen(dst, out - pstrbuf(dst));
    return PSTRING_OK;
}
