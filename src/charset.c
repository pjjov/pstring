/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0

    Copyright 2026 Предраг Јовановић

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

    http://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
    See the License for the specific language governing permissions and
    limitations under the License.
*/

#include <pstring/core.h>
#include <pstring/search.h>

#include <cpolyfill/stdc.h>

#include <stdint.h>
#include <string.h>

#include "charset.h"
#include "utf8.h"

/* Sets of characters

   The vector loops of simd.c look for bytes. Since no byte of a character
   outside of ASCII is ever an ASCII byte, a set of ASCII characters only
   needs them. With other characters, the loops find the bytes that could
   end one of them, and only those are decoded. When searching for the
   characters that are not in a set, runs of ASCII are skipped by the loops,
   and the characters after them are decoded one at a time. */

const pstr_charset_t pstr__whitespace = {
    /* ' ' is 0x20, and '\t' to '\r' are 0x09 to 0x0D */
    { { 1u << 2, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 0, 0 }, { 0 } },
    { { 0 }, { 0 } },
    { 0 },
    0,
    { 0 },
};

static int is_cont(char c) { return ((unsigned char)c & 0xC0) == 0x80; }

/* Index of a 2-byte character in `pstr_charset_t.two`. */
static size_t two_index(const char *chr) {
    return ((size_t)(unsigned char)chr[0] - 0xC2) * 64
        + ((size_t)(unsigned char)chr[1] - 0x80);
}

static int is_member(const pstr_charset_t *set, const char *chr, size_t size) {
    if (size == 1 && (unsigned char)*chr < 0x80)
        return pstr__set_test(&set->ascii, *chr);

    /* the last byte rules out most characters, without a search */
    if (set->count == 0 || !pstr__set_test(&set->last, chr[size - 1]))
        return 0;

    if (size == 2) {
        size_t index = two_index(chr);
        return (set->two[index / 8] >> (index % 8)) & 1;
    }

    uint32_t key = pstr__utf8_key(chr, size);
    size_t low = 0, high = set->count;

    while (low < high) {
        size_t mid = low + (high - low) / 2;
        if (set->keys[mid] == key)
            return 1;
        if (set->keys[mid] < key)
            low = mid + 1;
        else
            high = mid;
    }
    return 0;
}

static void build(pstr_charset_t *out, const char *set, size_t length) {
    memset(&out->ascii, 0, sizeof(out->ascii));
    out->count = 0;

    size_t i = 0;
    while (i < length && (unsigned char)set[i] < 0x80)
        pstr__set_add(&out->ascii, (unsigned char)set[i++]);

    if (i == length)
        return;

    out->last = out->ascii;
    memset(out->two, 0, sizeof(out->two));
    const char *end = set + length;

    for (const char *chr = set + i; chr < end;) {
        if ((unsigned char)*chr < 0x80) {
            pstr__set_add(&out->ascii, (unsigned char)*chr);
            pstr__set_add(&out->last, (unsigned char)*chr);
            chr++;
            continue;
        }

        size_t size = pstr__utf8_len(chr, end);
        uint32_t key = pstr__utf8_key(chr, size);
        pstr__set_add(&out->last, (unsigned char)chr[size - 1]);
        if (size == 2) {
            size_t index = two_index(chr);
            out->two[index / 8] |= (unsigned char)(1u << (index % 8));
        }
        chr += size;

        /* insertion into the sorted keys, without duplicates */
        size_t at = out->count;
        while (at > 0 && out->keys[at - 1] > key)
            at--;
        if (at > 0 && out->keys[at - 1] == key)
            continue;

        memmove(
            &out->keys[at + 1],
            &out->keys[at],
            (out->count - at) * sizeof(out->keys[0])
        );
        out->keys[at] = key;
        out->count++;
    }
}

/* Building a set costs about a nanosecond per byte, so the last large set
   compiled by each thread is kept, and compared by content: calls in a loop
   usually pass the same set. */
#define PSTRING_SMALL_SET 8

#if PF_HAS_THREAD_LOCAL
typedef struct set_cache {
    size_t length;
    char chars[PSTRING_MAX_SET];
    pstr_charset_t set;
} set_cache_t;

static PF_THREAD_LOCAL set_cache_t g_set_cache;
#endif

const pstr_charset_t *pstr__charset(pstr_charset_t *local, const char *set) {
    size_t length = pstr__nlen(set, PSTRING_MAX_SET);

#if PF_HAS_THREAD_LOCAL
    if (length > PSTRING_SMALL_SET) {
        set_cache_t *cache = &g_set_cache;
        if (cache->length != length || memcmp(cache->chars, set, length)) {
            build(&cache->set, set, length);
            memcpy(cache->chars, set, length);
            cache->length = length;
        }
        return &cache->set;
    }
#endif

    build(local, set, length);
    return local;
}

/* The character that contains the byte at `at`, which is not ASCII, as its
   start and size. `from` is where a character starts, before `at`. */
static size_t around(
    const char *buffer, size_t length, size_t from, size_t at, size_t *size
) {
    /* Every byte that is not a continuation byte starts a character. */
    size_t start = at;
    while (start > from && at - start < 3 && is_cont(buffer[start]))
        start--;

    *size = pstr__utf8_len(buffer + start, buffer + length);
    if (start + *size > at)
        return start;

    /* a byte that is not part of the sequence before it */
    *size = 1;
    return at;
}

/* When the bytes that the vector loops find are mostly in characters that
   aren't members, as with `Ѐ` (D0 80) in Russian text full of `р` (D1 80),
   starting a loop for each of them costs more than decoding the text. After
   DENSE_HITS of them, each less than DENSE_GAP bytes after the previous one,
   the next DENSE_BYTES are decoded instead. */
#define DENSE_HITS 4
#define DENSE_GAP 16
#define DENSE_BYTES 256

static size_t find_first(
    const pstr_charset_t *set, const char *buffer, size_t length
) {
    if (set->count == 0)
        return pstr__scan(buffer, length, &set->ascii, 1);

    size_t from = 0;
    int dense = 0;

    for (;;) {
        if (dense >= DENSE_HITS) {
            size_t stop = length - from > DENSE_BYTES ? from + DENSE_BYTES
                                                      : length;
            while (from < stop) {
                size_t size = pstr__utf8_len(buffer + from, buffer + length);
                if (is_member(set, buffer + from, size))
                    return from;
                from += size;
            }
            dense = 0;
        }

        size_t at = from
            + pstr__scan(buffer + from, length - from, &set->last, 1);
        if (at == length || (unsigned char)buffer[at] < 0x80)
            return at;

        size_t size;
        size_t start = around(buffer, length, from, at, &size);
        if (is_member(set, buffer + start, size))
            return start;

        dense = start - from < DENSE_GAP ? dense + 1 : 0;
        from = start + size;
    }
}

static size_t find_first_not(
    const pstr_charset_t *set, const char *buffer, size_t length
) {
    size_t at = 0;
    for (;;) {
        at += pstr__scan(buffer + at, length - at, &set->ascii, 0);
        if (at == length || (unsigned char)buffer[at] < 0x80)
            return at;

        do {
            size_t size = pstr__utf8_len(buffer + at, buffer + length);
            if (!is_member(set, buffer + at, size))
                return at;
            at += size;
        } while (at < length && (unsigned char)buffer[at] >= 0x80);
    }
}

static size_t find_last(
    const pstr_charset_t *set, const char *buffer, size_t length, size_t *end
) {
    const pstr_set_t *bytes = set->count ? &set->last : &set->ascii;
    size_t to = length;
    int dense = 0;

    for (;;) {
        if (dense >= DENSE_HITS) {
            size_t stop = to > DENSE_BYTES ? to - DENSE_BYTES : 0;
            while (to > stop) {
                const char *chr = pstr__utf8_prev(buffer, buffer + to);
                size_t start = (size_t)(chr - buffer);
                if (is_member(set, chr, to - start)) {
                    *end = to;
                    return start;
                }
                to = start;
            }
            dense = 0;
        }

        size_t at = pstr__rscan(buffer, to, bytes, 1);
        if (at == to)
            return length;

        size_t size = 1, start = at;
        if ((unsigned char)buffer[at] >= 0x80)
            start = around(buffer, length, 0, at, &size);

        if (is_member(set, buffer + start, size)) {
            *end = start + size;
            return start;
        }

        dense = to - (start + size) < DENSE_GAP ? dense + 1 : 0;
        to = start;
    }
}

static size_t find_last_not(
    const pstr_charset_t *set, const char *buffer, size_t length, size_t *end
) {
    size_t to = length;

    for (;;) {
        size_t at = pstr__rscan(buffer, to, &set->ascii, 0);
        if (at == to)
            return length;

        /* `at + 1` is where a character ends, as the next byte is ASCII */
        size_t stop = at + 1;
        if ((unsigned char)buffer[at] < 0x80) {
            *end = stop;
            return at;
        }

        do {
            const char *start = pstr__utf8_prev(buffer, buffer + stop);
            size_t index = (size_t)(start - buffer);
            if (!is_member(set, start, stop - index)) {
                *end = stop;
                return index;
            }
            stop = index;
        } while (stop > 0 && (unsigned char)buffer[stop - 1] >= 0x80);

        to = stop;
    }
}

size_t pstr__charset_scan(
    const pstr_charset_t *set, const char *buffer, size_t length, int wanted
) {
    return wanted ? find_first(set, buffer, length)
                  : find_first_not(set, buffer, length);
}

size_t pstr__charset_rscan(
    const pstr_charset_t *set,
    const char *buffer,
    size_t length,
    int wanted,
    size_t *end
) {
    size_t unused;
    if (!end)
        end = &unused;
    return wanted ? find_last(set, buffer, length, end)
                  : find_last_not(set, buffer, length, end);
}

/* Public functions */

size_t pstrspn(const pstring_t *str, const char *set) {
    pstr_charset_t local;
    if (!str || !set)
        return 0;

    const pstr_charset_t *chars = pstr__charset(&local, set);
    return find_first_not(chars, pstrbuf(str), pstrlen(str));
}

size_t pstrcspn(const pstring_t *str, const char *set) {
    pstr_charset_t local;
    if (!str || !set)
        return 0;

    const pstr_charset_t *chars = pstr__charset(&local, set);
    return find_first(chars, pstrbuf(str), pstrlen(str));
}

size_t pstrrspn(const pstring_t *str, const char *set) {
    pstr_charset_t local;
    if (!str || !set)
        return 0;

    const pstr_charset_t *chars = pstr__charset(&local, set);
    size_t length = pstrlen(str), end;
    size_t at = find_last_not(chars, pstrbuf(str), length, &end);

    /* from the end of the last character that is not a member */
    return at == length ? length : length - end;
}

size_t pstrrcspn(const pstring_t *str, const char *set) {
    pstr_charset_t local;
    if (!str || !set)
        return 0;

    const pstr_charset_t *chars = pstr__charset(&local, set);
    size_t length = pstrlen(str), end;
    size_t at = find_last(chars, pstrbuf(str), length, &end);

    return at == length ? length : length - end;
}

char *pstrpbrk(const pstring_t *str, const char *set) {
    pstr_charset_t local;
    if (!str || !set)
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    const pstr_charset_t *chars = pstr__charset(&local, set);
    size_t length = pstrlen(str);
    size_t at = find_first(chars, pstrbuf(str), length);
    return at == length ? NULL : &pstrbuf(str)[at];
}

char *pstrcpbrk(const pstring_t *str, const char *set) {
    pstr_charset_t local;
    if (!str || !set)
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    const pstr_charset_t *chars = pstr__charset(&local, set);
    size_t length = pstrlen(str);
    size_t at = find_first_not(chars, pstrbuf(str), length);
    return at == length ? NULL : &pstrbuf(str)[at];
}

char *pstrrpbrk(const pstring_t *str, const char *set) {
    pstr_charset_t local;
    if (!str || !set)
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    const pstr_charset_t *chars = pstr__charset(&local, set);
    size_t length = pstrlen(str), end;
    size_t at = find_last(chars, pstrbuf(str), length, &end);
    return at == length ? NULL : &pstrbuf(str)[at];
}

char *pstrrcpbrk(const pstring_t *str, const char *set) {
    pstr_charset_t local;
    if (!str || !set)
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    const pstr_charset_t *chars = pstr__charset(&local, set);
    size_t length = pstrlen(str), end;
    size_t at = find_last_not(chars, pstrbuf(str), length, &end);
    return at == length ? NULL : &pstrbuf(str)[at];
}
