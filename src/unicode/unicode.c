/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

/* Functions that need the Unicode tables are in 'unicode_text.c'. */

#include <pstring/core.h>
#include <pstring/unicode.h>

#include <cpolyfill/unicode.h>

#include <stdint.h>
#include <string.h>

#define REPLACEMENT "\xEF\xBF\xBD"

/* Returns the length of the invalid sequence at `chr`: the longest one that
   could be the start of a character, or a single byte. */
static size_t invalid_length(const char *chr, const char *end) {
    unsigned char lead = (unsigned char)chr[0];
    int size = pf_utf8_clen(lead);

    if (size < 2 || end - chr < 2)
        return 1;

    /* overlong encodings, surrogates and values above U+10FFFF
       are recognized by the second byte */
    unsigned char second = (unsigned char)chr[1];
    unsigned char min = lead == 0xE0 ? 0xA0 : lead == 0xF0 ? 0x90 : 0x80;
    unsigned char max = lead == 0xED ? 0x9F : lead == 0xF4 ? 0x8F : 0xBF;

    if (second < min || second > max)
        return 1;

    size_t length = 2;
    while (length < (size_t)size && chr + length < end
           && pf_utf8_iscont(chr[length]))
        length++;

    return length;
}

int pstr__read_code(const char **chr, const char *end, uint32_t *code) {
    int size = pf_utf8_decode(*chr, (size_t)(end - *chr), code);

    if (size <= 0) {
        *chr += invalid_length(*chr, end);
        *code = PF_UNICODE_REPLACEMENT;
        return 0;
    }

    *chr += size;
    return 1;
}

int pstrisutf8(const pstring_t *str) {
    if (!str)
        return PSTRING_FALSE;

    size_t length = pstrlen(str);
    return length == 0 || pf_utf8_valid_prefix(pstrbuf(str), length) == length
        ? PSTRING_TRUE
        : PSTRING_FALSE;
}

int pstrfixutf8(pstring_t *str) {
    if (!str)
        return PSTRTHROW_EINVAL;
    if (pstrisutf8(str))
        return PSTRING_OK;

    size_t length = pstrlen(str);
    size_t extra = 0;
    uint32_t code;

    const char *end = pstrend(str);
    for (const char *chr = pstrbuf(str); chr < end;) {
        const char *prev = chr;
        if (!pstr__read_code(&chr, end, &code))
            extra += sizeof(REPLACEMENT) - 1 - (size_t)(chr - prev);
    }

    if (!pstrowned(str) && extra > pstrcap(str) - length)
        return PSTRTHROW_ENOMEM;
    if (pstrreserve(str, extra))
        return PSTRING_ENOMEM;

    /* Sequences never shrink, so with the input at the end of the buffer,
       the output can't catch up with it before all of it is read. */
    char *out = pstrbuf(str);
    const char *chr = out + extra;
    end = chr + length;
    memmove(out + extra, out, length);

    while (chr < end) {
        const char *prev = chr;
        if (pstr__read_code(&chr, end, &code)) {
            memmove(out, prev, (size_t)(chr - prev));
            out += chr - prev;
        } else {
            memcpy(out, REPLACEMENT, sizeof(REPLACEMENT) - 1);
            out += sizeof(REPLACEMENT) - 1;
        }
    }

    pstr__setlen(str, length + extra);
    return PSTRING_OK;
}

size_t pstrcount(const pstring_t *str) {
    size_t length = pstrlen(str);
    size_t count = 0;

    if (length == 0)
        return 0;

    const char *chr = pstrbuf(str);
    const char *end = chr + length;
    uint32_t code;

    while (chr < end) {
        if (*chr & 0x80) {
            pstr__read_code(&chr, end, &code);
            count++;
        } else {
            size_t span = pstr__ascii_span(chr, (size_t)(end - chr));
            chr += span;
            count += span;
        }
    }

    return count;
}

int pstrtruncate(pstring_t *str, size_t max) {
    if (!str)
        return PSTRTHROW_EINVAL;

    size_t length = pstrlen(str);
    if (length <= max)
        return PSTRING_OK;

    const char *buffer = pstrbuf(str);
    size_t start = max;
    uint32_t code;

    /* find the character that contains the byte at `max` */
    while (start > 0 && max - start < 3 && pf_utf8_iscont(buffer[start]))
        start--;

    int size = pf_utf8_decode(&buffer[start], length - start, &code);
    if (size > 0 && start + (size_t)size > max)
        max = start;

    pstr__setlen(str, max);
    return PSTRING_OK;
}

int pstr__next_start(
    const char **chr, const pstring_t *out, const pstring_t *str
) {
    if (!out || !str || pstrallocator(out))
        return PSTRTHROW_EINVAL;

    if (pstrsso(out)) {
        *chr = pstrbuf(str);
    } else {
        uintptr_t at = (uintptr_t)pstrend(out);
        if (at < (uintptr_t)pstrbuf(str) || at > (uintptr_t)pstrend(str))
            return PSTRTHROW_EINVAL;
        *chr = pstrend(out);
    }

    return *chr == pstrend(str) ? PSTRING_ENOENT : PSTRING_OK;
}

int pstrnextcode(pstring_t *out, const pstring_t *str, uint32_t *code) {
    const char *start = NULL;
    uint32_t tmp;

    int res = pstr__next_start(&start, out, str);
    if (res)
        return res;

    const char *chr = start;
    pstr__read_code(&chr, pstrend(str), code ? code : &tmp);
    return pstrrange(out, NULL, start, chr);
}

int pstr__read_prev_code(const char **chr, const char *begin, uint32_t *code) {
    const char *end = *chr;
    const char *start = end - 1;

    /* Every byte that is not a continuation byte starts a codepoint, valid or
       not, so the codepoint that ends at `end` can only start at the closest
       one. Otherwise, the last byte is a stray continuation byte. */
    while (start > begin && end - start < 4 && pf_utf8_iscont(*start))
        start--;

    const char *next = start;
    int valid = pstr__read_code(&next, end, code);
    if (next != end) {
        start = end - 1;
        *code = PF_UNICODE_REPLACEMENT;
        valid = 0;
    }

    *chr = start;
    return valid;
}

int pstr__prev_start(
    const char **chr, const pstring_t *out, const pstring_t *str
) {
    if (!out || !str || pstrallocator(out))
        return PSTRTHROW_EINVAL;

    if (pstrsso(out)) {
        *chr = pstrend(str);
    } else {
        uintptr_t at = (uintptr_t)pstrbuf(out);
        if (at < (uintptr_t)pstrbuf(str) || at > (uintptr_t)pstrend(str))
            return PSTRTHROW_EINVAL;
        *chr = pstrbuf(out);
    }

    return *chr == pstrbuf(str) ? PSTRING_ENOENT : PSTRING_OK;
}

int pstrprevcode(pstring_t *out, const pstring_t *str, uint32_t *code) {
    const char *end = NULL;
    uint32_t tmp;

    int res = pstr__prev_start(&end, out, str);
    if (res)
        return res;

    const char *chr = end;
    pstr__read_prev_code(&chr, pstrbuf(str), code ? code : &tmp);
    return pstrrange(out, NULL, chr, end);
}
