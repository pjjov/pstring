/*  pstring - fully-featured string library for C

    Copyright 2025-2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include <pstring/core.h>
#include <pstring/search.h>
#include <pstring/transform.h>

#include <limits.h>
#include <stdint.h>
#include <string.h>

#include "charset.h"
#include "utf8.h"

int pstrcat(pstring_t *dst, const pstring_t *src) {
    if (!dst || !src)
        return PSTRTHROW_EINVAL;

    if (pstrlen(src) > 0) {
        if (pstrreserve(dst, pstrlen(src)))
            return PSTRING_ENOMEM;

        memcpy(pstrend(dst), pstrbuf(src), pstrlen(src));
        pstr__setlen(dst, pstrlen(dst) + pstrlen(src));
    }

    return PSTRING_OK;
}

int pstrcats(pstring_t *dst, const char *src, size_t length) {
    if (!dst || !src)
        return PSTRTHROW_EINVAL;

    if (length == 0)
        length = strlen(src);

    if (length > 0) {
        if (pstrreserve(dst, length))
            return PSTRING_ENOMEM;

        memcpy(pstrend(dst), src, length);
        pstr__setlen(dst, pstrlen(dst) + length);
    }

    return PSTRING_OK;
}

int pstrcatc(pstring_t *dst, char chr) {
    if (!dst)
        return PSTRTHROW_EINVAL;

    if (pstrreserve(dst, 1))
        return PSTRING_ENOMEM;

    *pstrend(dst) = chr;
    pstr__setlen(dst, pstrlen(dst) + 1);
    return PSTRING_OK;
}

int pstrrcat(pstring_t *dst, const pstring_t *src) {
    if (!dst || !src)
        return PSTRTHROW_EINVAL;

    if (pstrlen(src) > 0) {
        if (pstrreserve(dst, pstrlen(src)))
            return PSTRING_ENOMEM;

        memmove(pstrslot(dst, pstrlen(src)), pstrbuf(dst), pstrlen(dst));
        memcpy(pstrbuf(dst), pstrbuf(src), pstrlen(src));
        pstr__setlen(dst, pstrlen(dst) + pstrlen(src));
    }

    return PSTRING_OK;
}

int pstrrcats(pstring_t *dst, const char *src, size_t length) {
    pstring_t tmp;
    if (pstrwrap(&tmp, (char *)src, length, length))
        return PSTRING_EINVAL;
    return pstrrcat(dst, &tmp);
}

int pstrrcatb(pstring_t *dst, const char *src, size_t length) {
    pstring_t tmp = { 0 };
    if (length > 0 && pstrwrapb(&tmp, (char *)src, length, length))
        return PSTRING_EINVAL;
    return pstrrcat(dst, &tmp);
}

static int pstr__move(pstring_t *dst, size_t at, size_t count) {
    if (pstrreserve(dst, count))
        return PSTRTHROW_ENOMEM;

    size_t dlen = pstrlen(dst);

    if (at < dlen)
        memmove(pstrslot(dst, at + count), pstrslot(dst, at), dlen - at);

    pstr__setlen(dst, dlen + count);
    return PSTRING_OK;
}

int pstrinsert(pstring_t *dst, size_t at, const pstring_t *src) {
    if (!dst || !src || at > pstrlen(dst))
        return PSTRTHROW_EINVAL;

    if (pstrlen(src) == 0)
        return PSTRING_OK;

    if (pstr__move(dst, at, pstrlen(src)))
        return PSTRTHROW_ENOMEM;

    memcpy(pstrslot(dst, at), pstrbuf(src), pstrlen(src));
    return PSTRING_OK;
}

int pstrinsertc(pstring_t *dst, size_t at, size_t count, char chr) {
    if (!dst || count == 0 || at > pstrlen(dst))
        return PSTRTHROW_EINVAL;

    if (pstr__move(dst, at, count))
        return PSTRTHROW_ENOMEM;

    memset(pstrslot(dst, at), chr, count);
    return PSTRING_OK;
}

int pstrinserts(pstring_t *dst, size_t at, const char *src, size_t length) {
    pstring_t tmp;
    if (pstrwrap(&tmp, (char *)src, length, length))
        return PSTRING_EINVAL;
    return pstrinsert(dst, at, &tmp);
}

int pstrinsertb(pstring_t *dst, size_t at, const char *src, size_t length) {
    pstring_t tmp = { 0 };
    if (length > 0 && pstrwrapb(&tmp, (char *)src, length, length))
        return PSTRING_EINVAL;
    return pstrinsert(dst, at, &tmp);
}

int pstrremove(pstring_t *str, size_t from, size_t to) {
    if (!str || from >= to)
        return PSTRTHROW_EINVAL;

    size_t len = pstrlen(str);
    if (from >= len || to > len)
        return PSTRTHROW_EINVAL;

    if (to < len)
        memmove(pstrslot(str, from), pstrslot(str, to), len - to);
    pstr__setlen(str, len - (to - from));
    return PSTRING_OK;
}

int pstrjoin(pstring_t *dst, const pstring_t *srcs, size_t count) {
    if (!dst || !srcs)
        return PSTRTHROW_EINVAL;

    size_t req = 0;
    for (size_t i = 0; i < count; i++)
        req += pstrlen(&srcs[i]);

    if (req > 0) {
        if (pstrreserve(dst, req))
            return PSTRING_ENOMEM;

        req = pstrlen(dst);
        for (size_t i = 0; i < count; i++) {
            memcpy(&pstrbuf(dst)[req], pstrbuf(&srcs[i]), pstrlen(&srcs[i]));
            req += pstrlen(&srcs[i]);
        }

        pstr__setlen(dst, req);
    }
    return PSTRING_OK;
}

int pstrjoinsep(
    pstring_t *dst, const pstring_t *srcs, size_t count, const pstring_t *sep
) {
    if (!dst || !sep || (!srcs && count > 0))
        return PSTRTHROW_EINVAL;

    if (count == 0)
        return PSTRING_OK;

    size_t slen = pstrlen(sep);
    if (slen > 0 && count - 1 > SIZE_MAX / 4 / slen)
        return PSTRTHROW_ENOMEM;

    size_t req = slen * (count - 1);
    for (size_t i = 0; i < count; i++)
        req += pstrlen(&srcs[i]);

    if (pstrreserve(dst, req))
        return PSTRING_ENOMEM;

    char *out = pstrend(dst);
    for (size_t i = 0; i < count; i++) {
        if (i > 0 && slen > 0) {
            memcpy(out, pstrbuf(sep), slen);
            out += slen;
        }

        if (pstrlen(&srcs[i]) > 0) {
            memcpy(out, pstrbuf(&srcs[i]), pstrlen(&srcs[i]));
            out += pstrlen(&srcs[i]);
        }
    }

    pstr__setlen(dst, pstrlen(dst) + req);
    return PSTRING_OK;
}

int pstrrepeat(pstring_t *dst, const pstring_t *src, size_t count) {
    if (!dst || !src)
        return PSTRTHROW_EINVAL;

    size_t slen = pstrlen(src);
    if (slen == 0 || count == 0)
        return PSTRING_OK;

    if (count > SIZE_MAX / 4 / slen)
        return PSTRTHROW_ENOMEM;
    if (pstrreserve(dst, slen * count))
        return PSTRING_ENOMEM;

    char *out = pstrend(dst);
    for (size_t i = 0; i < count; i++)
        memcpy(&out[i * slen], pstrbuf(src), slen);

    pstr__setlen(dst, pstrlen(dst) + slen * count);
    return PSTRING_OK;
}

int pstrrepl(
    pstring_t *str, const pstring_t *src, const pstring_t *dst, size_t max
) {
    if (!str || !src || !dst || pstrlen(src) == 0)
        return PSTRTHROW_EINVAL;

    if (max == 0)
        max = SIZE_MAX;

    size_t slen = pstrlen(src);
    size_t dlen = pstrlen(dst);

    pstring_t search;
    pstrslice(&search, str, 0, pstrlen(str));
    size_t length = pstrlen(str);
    ptrdiff_t diff = (ptrdiff_t)dlen - (ptrdiff_t)slen;
    char *match;

    while (max-- > 0) {
        if (!(match = pstrstr(&search, src)))
            break;

        if (diff > 0) {
            size_t offset = match - pstrbuf(str);

            if (pstrreserve(str, (size_t)diff))
                return PSTRING_ENOMEM;

            /* the buffer may have moved under us */
            match = pstrbuf(str) + offset;
        }

        /* source and destination overlap whenever the lengths differ */
        memmove(&match[dlen], match + slen, pstrend(str) - match - slen);

        if (dlen > 0)
            memcpy(match, pstrbuf(dst), dlen);

        length += diff;
        pstr__setlen(str, length);
        pstrrange(&search, NULL, &match[dlen], pstrend(str));
    }

    return PSTRING_OK;
}

int pstrrepls(pstring_t *str, const char *src, const char *dst, size_t max) {
    if (!src || !dst)
        return PSTRTHROW_EINVAL;

    pstring_t _src, _dst;
    pstrwrap(&_src, (char *)src, 0, 0);
    pstrwrap(&_dst, (char *)dst, 0, 0);
    return pstrrepl(str, &_src, &_dst, max);
}

int pstrreplc(pstring_t *str, char src, char dst, size_t max) {
    if (!str || src == dst)
        return PSTRTHROW_EINVAL;

    if (max == 0)
        max = SIZE_MAX;

    pstring_t search;
    char *match = pstrbuf(str);

    pstrrange(&search, NULL, match, pstrend(str));

    while (max-- > 0 && (match = pstrchr(&search, src))) {
        *match = dst;
        pstrrange(&search, NULL, match + 1, pstrend(str));
    }

    return PSTRING_OK;
}

/* Removes the members of `chars`, or of ASCII whitespace if it's `NULL`, from
   the start of `str` if `left` is set and from its end if `right` is. */
static int strip(pstring_t *str, const char *chars, int left, int right) {
    if (!str)
        return PSTRTHROW_EINVAL;

    pstr_charset_t local;
    const pstr_charset_t *set = chars ? pstr__charset(&local, chars)
                                      : &pstr__whitespace;

    const char *buffer = pstrbuf(str);
    size_t length = pstrlen(str);
    size_t from = left ? pstr__charset_scan(set, buffer, length, 0) : 0;
    size_t to = length;

    if (right) {
        size_t end = 0;
        size_t at = pstr__charset_rscan(
            set, buffer + from, length - from, 0, &end
        );
        to = at == length - from ? from : from + end;
    }

    return pstrcut(str, from, to);
}

int pstrlstrip(pstring_t *str, const char *chars) {
    return strip(str, chars, 1, 0);
}

int pstrrstrip(pstring_t *str, const char *chars) {
    return strip(str, chars, 0, 1);
}

int pstrstrip(pstring_t *str, const char *chars) {
    return strip(str, chars, 1, 1);
}

/* Removes the characters that pass `fn` from the start of `str` if `left` is
   set and from its end if `right` is. */
static int strip_fn(pstring_t *str, pstrcode_fn *fn, int left, int right) {
    if (!str || !fn)
        return PSTRTHROW_EINVAL;

    const char *buffer = pstrbuf(str);
    const char *from = buffer;
    const char *to = pstrend(str);

    while (left && from < to) {
        size_t size = pstr__utf8_len(from, to);
        if (!fn(pstr__utf8_code(from, size)))
            break;
        from += size;
    }

    while (right && to > from) {
        const char *start = pstr__utf8_prev(from, to);
        if (!fn(pstr__utf8_code(start, (size_t)(to - start))))
            break;
        to = start;
    }

    return pstrcut(str, (size_t)(from - buffer), (size_t)(to - buffer));
}

int pstrlstripfn(pstring_t *str, pstrcode_fn *fn) {
    return strip_fn(str, fn, 1, 0);
}

int pstrrstripfn(pstring_t *str, pstrcode_fn *fn) {
    return strip_fn(str, fn, 0, 1);
}

int pstrstripfn(pstring_t *str, pstrcode_fn *fn) {
    return strip_fn(str, fn, 1, 1);
}

/* Returns the number of leading blanks and tabs that make up an indentation
   of `max` columns, and stores the number of columns in `out`. */
static size_t count_indent(const pstring_t *str, int max, int tab, int *out) {
    const char *chr = pstrbuf(str);
    const char *end = pstrend(str);
    int count = 0;

    for (; count < max && chr < end && (*chr == ' ' || *chr == '\t'); chr++)
        count += *chr == '\t' ? tab : 1;

    if (out)
        *out = count;
    return (size_t)(chr - pstrbuf(str));
}

int pstrdedent(pstring_t *str, int count, int tab) {
    if (!str)
        return PSTRTHROW_EINVAL;

    if (count <= 0)
        count = INT_MAX;
    if (tab <= 0)
        tab = 4;

    char *line = pstrbuf(str);
    char *end = pstrend(str);
    char *out = line;

    while (line < end) {
        pstring_t search;
        pstrrange(&search, NULL, line, end);

        /* the line break is moved along with its line */
        char *match = pstrchr(&search, '\n');
        char *next = match ? match + 1 : end;

        line += count_indent(&search, count, tab, NULL);
        memmove(out, line, (size_t)(next - line));
        out += next - line;
        line = next;
    }

    pstr__setlen(str, (size_t)(out - pstrbuf(str)));
    return PSTRING_OK;
}

int pstrindent(pstring_t *str, int count, int tab) {
    if (!str)
        return PSTRTHROW_EINVAL;

    if (count < 0)
        count = 0;
    if (tab <= 0)
        tab = 4;

    size_t prev = 0;
    pstring_t search;
    int indent, min = -1;

    while (prev < pstrlen(str)) {
        pstrrange(&search, NULL, &pstrbuf(str)[prev], pstrend(str));

        char *found = pstrchr(&search, '\n');
        size_t match = found ? (size_t)(found - pstrbuf(str)) : pstrlen(str);

        pstrrange(&search, NULL, &pstrbuf(str)[prev], &pstrbuf(str)[match]);

        if (count <= 0) {
            count_indent(&search, INT_MAX, tab, &indent);
            if (min == -1 || min > indent)
                min = indent;
        } else if (pstrinsertc(str, prev, count, ' '))
            return PSTRING_ENOMEM;

        prev = match + count + 1;
    }

    return min == -1 ? 0 : min;
}
