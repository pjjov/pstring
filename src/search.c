/*  pstring - fully-featured string library for C

    Copyright 2025-2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include <pstring/core.h>
#include <pstring/search.h>

#include <string.h>

/* The functions that take a set of characters are in 'charset.c', and
   `pstrchr` and `pstrrchr` in 'simd.c'. */

char *pstrstr(const pstring_t *str, const pstring_t *sub) {
    if (!str || !sub)
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    if (pstrlen(sub) > pstrlen(str))
        return NULL;

    if (pstrlen(sub) == 0)
        return pstrbuf(str);

    char ch = pstrbuf(sub)[0];
    char *end = pstrend(str) - pstrlen(sub) + 1;

    char *match;
    pstring_t search;
    pstrrange(&search, NULL, pstrbuf(str), end);

    while ((match = pstrchr(&search, ch))) {
        if (0 == memcmp(match, pstrbuf(sub), pstrlen(sub)))
            return match;
        pstrrange(&search, NULL, match + 1, end);
    }

    return NULL;
}

char *pstrrstr(const pstring_t *str, const pstring_t *sub) {
    if (!str || !sub)
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    size_t length = pstrlen(sub);
    if (length > pstrlen(str))
        return NULL;
    if (length == 0)
        return pstrend(str);

    /* only the positions where `sub` can start */
    char *match;
    pstring_t search;
    pstrslice(&search, str, 0, pstrlen(str) - length + 1);

    while ((match = pstrrchr(&search, pstrbuf(sub)[0]))) {
        if (0 == memcmp(match, pstrbuf(sub), length))
            return match;
        pstrrange(&search, NULL, pstrbuf(&search), match);
    }

    return NULL;
}

size_t pstrstrcount(const pstring_t *str, const pstring_t *sub) {
    if (pstrlen(str) == 0 || pstrlen(sub) == 0)
        return 0;

    size_t count = 0;
    const char *match;
    pstring_t search;
    pstrslice(&search, str, 0, pstrlen(str));

    while ((match = pstrstr(&search, sub))) {
        pstrrange(&search, NULL, match + pstrlen(sub), pstrend(str));
        count++;
    }

    return count;
}

/* Where the next token of `src` starts: at the end of the token in `dst`, or at
   the start of `src` if `dst` was just initialized. Tokens are never SSO. */
static const char *token_end(const pstring_t *dst, const pstring_t *src) {
    return pstrsso(dst) ? pstrbuf(src) : pstrend(dst);
}

int pstrtok(pstring_t *dst, const pstring_t *src, const char *set) {
    if (!dst || !src)
        return PSTRTHROW_EINVAL;

    if (!set) {
        *dst = (pstring_t) { 0 };
        return PSTRING_OK;
    }

    pstring_t search;

    pstrrange(&search, src, token_end(dst, src), pstrend(src));
    const char *start = pstrcpbrk(&search, set);

    if (!start)
        return PSTRING_ENOENT;

    pstrrange(&search, src, start, pstrend(src));
    const char *end = pstrpbrk(&search, set);

    pstrrange(dst, src, start, end ? end : pstrend(src));
    return PSTRING_OK;
}

int pstrsplit(pstring_t *dst, const pstring_t *src, const pstring_t *sep) {
    if (!dst || !src)
        return PSTRTHROW_EINVAL;

    if (!sep) {
        *dst = (pstring_t) { 0 };
        return PSTRING_OK;
    }

    if (pstrlen(sep) == 0)
        return PSTRTHROW_EINVAL;

    pstring_t search;
    const char *start = token_end(dst, src);
    pstrrange(&search, src, start, pstrend(src));

    /* The first token starts right away, even if it's empty. The others come
       after a separator, so there are none left if `src` ends without one. */
    if (!pstrsso(dst)) {
        if (pstrprefixp(&search, sep))
            start += pstrlen(sep);
        else if (pstrlen(&search) == 0)
            return PSTRING_ENOENT;
        pstrrange(&search, src, start, pstrend(src));
    }

    const char *end = pstrstr(&search, sep);
    pstrrange(dst, src, start, end ? end : pstrend(src));
    return PSTRING_OK;
}

int pstrsplits(
    pstring_t *dst, const pstring_t *src, const char *sep, size_t length
) {
    if (sep == NULL)
        return pstrsplit(dst, src, NULL);
    pstring_t tmp;
    pstrwrap(&tmp, (char *)sep, length, length);
    return pstrsplit(dst, src, &tmp);
}

int pstrprefix(const pstring_t *str, const char *prefix, size_t length) {
    if (!str || !prefix)
        return PSTRTHROW_EINVAL;

    return pstrprefixb(str, prefix, length ? length : strlen(prefix));
}

int pstrprefixb(const pstring_t *str, const char *prefix, size_t length) {
    if (!str || !prefix)
        return PSTRTHROW_EINVAL;

    return length <= pstrlen(str) && 0 == memcmp(pstrbuf(str), prefix, length);
}

int pstrprefixp(const pstring_t *str, const pstring_t *prefix) {
    if (!str || !prefix)
        return PSTRTHROW_EINVAL;

    return pstrprefixb(str, pstrbuf(prefix), pstrlen(prefix));
}

int pstrsuffix(const pstring_t *str, const char *suffix, size_t length) {
    if (!str || !suffix)
        return PSTRTHROW_EINVAL;

    return pstrsuffixb(str, suffix, length ? length : strlen(suffix));
}

int pstrsuffixb(const pstring_t *str, const char *suffix, size_t length) {
    if (!str || !suffix)
        return PSTRTHROW_EINVAL;

    return length <= pstrlen(str)
        && 0 == memcmp(pstrend(str) - length, suffix, length);
}

int pstrsuffixp(const pstring_t *str, const pstring_t *suffix) {
    if (!str || !suffix)
        return PSTRTHROW_EINVAL;

    return pstrsuffixb(str, pstrbuf(suffix), pstrlen(suffix));
}
