/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

/* Normalization, as defined by Unicode Standard Annex #15.

   Text is split in chunks that start at a boundary: a starter that is not
   reordered or composed with anything before it. Each chunk is decomposed,
   reordered and, for NFC, composed on its own. */

#include <pstring/core.h>
#include <pstring/transform.h>
#include <pstring/unicode.h>

#include <allocator.h>
#include <allocator_std.h>
#include <cpolyfill/unicode.h>

#include <stdint.h>
#include <string.h>

#include "../guard.h"
#include "normal_table.h"

/* Hangul syllables, see section 3.12 of the Unicode standard. */
#define S_BASE 0xAC00
#define L_BASE 0x1100
#define V_BASE 0x1161
#define T_BASE 0x11A7
#define L_COUNT 19
#define V_COUNT 21
#define T_COUNT 28
#define S_COUNT (L_COUNT * V_COUNT * T_COUNT)

/* Codepoints held without allocating, enough for any chunk of ordinary
   text. */
#define STACK_CODES 32

static unsigned normal_find(uint32_t code) {
    if (code > PF_UNICODE_MAX)
        code = PF_UNICODE_MAX; /* has no decomposition */

    uint32_t at = normal_stage1[code >> (NORMAL_LOW + NORMAL_HIGH)];
    uint32_t high = (code >> NORMAL_LOW) & ((1u << NORMAL_HIGH) - 1);
    at = normal_stage2[(at << NORMAL_HIGH) | high];
    uint32_t low = code & ((1u << NORMAL_LOW) - 1);
    return normal_words[normal_stage3[(at << NORMAL_LOW) | low]];
}

static unsigned combining_class(uint32_t code) {
    return normal_find(code) & NORMAL_CCC;
}

/* The codepoints of a chunk. */
typedef struct codes {
    uint32_t *items;
    size_t length;
    size_t capacity;
    allocator_t *allocator;
    uint32_t stack[STACK_CODES];
} codes_t;

static void codes_init(codes_t *c, allocator_t *allocator) {
    c->items = c->stack;
    c->length = 0;
    c->capacity = STACK_CODES;
    c->allocator = allocator ? allocator : &standard_allocator;
}

static void codes_free(codes_t *c) {
    if (c->items != c->stack)
        deallocate(c->allocator, c->items, c->capacity * sizeof(uint32_t));
}

static int codes_push(codes_t *c, uint32_t code) {
    if (c->length == c->capacity) {
        size_t capacity = c->capacity * 2;
        if (capacity > SIZE_MAX / sizeof(uint32_t))
            return PSTRING_ENOMEM;

        uint32_t *items = allocate(c->allocator, capacity * sizeof(uint32_t));
        if (!items)
            return PSTRING_ENOMEM;

        memcpy(items, c->items, c->length * sizeof(uint32_t));
        codes_free(c);
        c->items = items;
        c->capacity = capacity;
    }

    c->items[c->length++] = code;
    return PSTRING_OK;
}

/* Appends the full canonical decomposition of `code` to `c`. */
static int decompose(codes_t *c, uint32_t code) {
    uint32_t index = code - S_BASE;
    if (index < S_COUNT) {
        uint32_t t = index % T_COUNT;
        int res = codes_push(c, L_BASE + index / (V_COUNT * T_COUNT));
        if (!res)
            res = codes_push(c, V_BASE + index % (V_COUNT * T_COUNT) / T_COUNT);
        if (!res && t > 0)
            res = codes_push(c, T_BASE + t);
        return res;
    }

    unsigned word = normal_find(code);
    size_t length = (word & NORMAL_LENGTH) >> NORMAL_LENGTH_SHIFT;
    if (length == 0)
        return codes_push(c, code);

    const char *chr = (const char *)normal_data + (word >> NORMAL_OFFSET_SHIFT);
    const char *end = chr + length;
    while (chr < end) {
        uint32_t part;
        pstr__read_code(&chr, end, &part);
        if (codes_push(c, part))
            return PSTRING_ENOMEM;
    }

    return PSTRING_OK;
}

/* Sorts each run of non-starters by combining class, keeping the order of
   those of the same class. */
static void reorder(codes_t *c) {
    for (size_t i = 1; i < c->length; i++) {
        uint32_t code = c->items[i];
        unsigned ccc = combining_class(code);
        if (ccc == 0)
            continue;

        /* starters have the class 0, so they stop the search */
        size_t at = i;
        while (at > 0 && combining_class(c->items[at - 1]) > ccc) {
            c->items[at] = c->items[at - 1];
            at--;
        }
        c->items[at] = code;
    }
}

/* Finds the primary composite of `first` and `second`. */
static int compose_pair(uint32_t first, uint32_t second, uint32_t *out) {
    uint32_t l = first - L_BASE, v = second - V_BASE;
    if (l < L_COUNT && v < V_COUNT) {
        *out = S_BASE + (l * V_COUNT + v) * T_COUNT;
        return 1;
    }

    uint32_t s = first - S_BASE, t = second - T_BASE;
    if (s < S_COUNT && s % T_COUNT == 0 && t - 1 < T_COUNT - 1) {
        *out = first + t;
        return 1;
    }

    if (!(normal_find(second) & NORMAL_NFC_MAYBE))
        return 0;

    uint64_t key = ((uint64_t)first << 21) | second;
    size_t low = 0;
    size_t high = sizeof(normal_pairs) / sizeof(normal_pairs[0]);
    while (low < high) {
        size_t middle = low + (high - low) / 2;
        uint64_t found = normal_pairs[middle] >> 21;
        if (found == key) {
            *out = (uint32_t)(normal_pairs[middle] & 0x1FFFFF);
            return 1;
        }
        if (found < key)
            low = middle + 1;
        else
            high = middle;
    }

    return 0;
}

/* Replaces each codepoint that is not blocked from the last starter with
   their composite, if there is one. */
static void compose(codes_t *c) {
    if (c->length < 2)
        return;

    uint32_t *items = c->items;
    size_t starter = 0, out = 1;

    /* a class above any other if the chunk doesn't start with a starter */
    unsigned last = combining_class(items[0]) ? 256 : 0;

    for (size_t i = 1; i < c->length; i++) {
        uint32_t code = items[i], composite;
        unsigned ccc = combining_class(code);

        if ((last < ccc || last == 0)
            && compose_pair(items[starter], code, &composite)) {
            items[starter] = composite;
            continue;
        }

        if (ccc == 0)
            starter = out;
        last = ccc;
        items[out++] = code;
    }

    c->length = out;
}

/* Normalizes the chunk that starts with `code`, which ends at `chr`, into
   `c`. Stores its end in `*chr`. */
static int read_chunk(
    codes_t *c, uint32_t code, const char **chr, const char *end, int form
) {
    c->length = 0;
    if (decompose(c, code))
        return PSTRING_ENOMEM;

    while (*chr < end) {
        const char *next = *chr;
        if (!pstr__read_code(&next, end, &code)
            || (normal_find(code) & NORMAL_BOUNDARY))
            break;
        if (decompose(c, code))
            return PSTRING_ENOMEM;
        *chr = next;
    }

    reorder(c);
    if (form == PSTR_NFC)
        compose(c);
    return PSTRING_OK;
}

/* Returns the start of the first chunk that may change, or `end`. */
static const char *quick_check(const char *chr, const char *end, int form) {
    unsigned no = form == PSTR_NFC ? NORMAL_NFC_NO | NORMAL_NFC_MAYBE
                                   : NORMAL_NFD_NO;
    const char *chunk = chr;
    unsigned last = 0;

    while (chr < end) {
        /* ASCII characters are boundaries that never change */
        size_t span = pstr__ascii_span(chr, (size_t)(end - chr));
        if (span > 0) {
            chr += span;
            chunk = chr - 1;
            last = 0;
            continue;
        }

        const char *start = chr;
        uint32_t code;
        if (!pstr__read_code(&chr, end, &code)) {
            chunk = chr; /* invalid bytes are a chunk of their own */
            last = 0;
            continue;
        }

        unsigned word = normal_find(code);
        unsigned ccc = word & NORMAL_CCC;
        if (word & NORMAL_BOUNDARY)
            chunk = start;
        if ((word & no) || (ccc != 0 && last > ccc))
            return chunk;
        last = ccc;
    }

    return end;
}

/* Appends the normalization of the text from `chr` to `end` to `out`. */
static int normalize(
    pstring_t *out, codes_t *c, const char *chr, const char *end, int form
) {
    while (chr < end) {
        /* the last ASCII character can be composed with what follows */
        size_t span = pstr__ascii_span(chr, (size_t)(end - chr));
        if (span > 1) {
            if (pstrcatb(out, chr, span - 1))
                return PSTRING_ENOMEM;
            chr += span - 1;
            continue;
        }

        const char *start = chr;
        uint32_t code;
        if (!pstr__read_code(&chr, end, &code)) {
            if (pstrcatb(out, start, (size_t)(chr - start)))
                return PSTRING_ENOMEM;
            continue;
        }

        if (read_chunk(c, code, &chr, end, form)
            || pstrreserve(out, c->length * 4))
            return PSTRING_ENOMEM;

        char *buffer = pstrend(out);
        for (size_t i = 0; i < c->length; i++)
            buffer += pf_utf8_encode(c->items[i], buffer);
        pstr__setlen(out, (size_t)(buffer - pstrbuf(out)));
    }

    return PSTRING_OK;
}

int pstrnormalize(pstring_t *str, int form) {
    if (!str || (form != PSTR_NFC && form != PSTR_NFD))
        return PSTRTHROW_EINVAL;

    const char *begin = pstrbuf(str);
    const char *end = pstrend(str);
    const char *start = quick_check(begin, end, form);
    if (start == end)
        return PSTRING_OK;

    size_t length = pstrlen(str);
    pstring_t tmp;
    if (pstralloc(&tmp, length + length / 4, pstrallocator(str)))
        return PSTRING_ENOMEM;

    /* `tmp` and `c` are freed if growing them throws */
    pstr__guard_t guard;
    pstr__guard_begin(&guard);

    codes_t c;
    codes_init(&c, pstrallocator(str));
    int res = pstrcatb(&tmp, begin, (size_t)(start - begin));
    if (!res)
        res = normalize(&tmp, &c, start, end, form);
    codes_free(&c);

    if (res) {
        pstrfree(&tmp);
        return PSTR__GUARD_THROW(&guard, PSTRING_ENOMEM);
    }

    pstr__guard_end(&guard);

    /* a codepoint that may compose doesn't always change */
    size_t result = pstrlen(&tmp);
    if (result == length && memcmp(begin, pstrbuf(&tmp), length) == 0) {
        pstrfree(&tmp);
    } else if (result <= pstrcap(str)) {
        memcpy(pstrbuf(str), pstrbuf(&tmp), result);
        pstr__setlen(str, result);
        pstrfree(&tmp);
    } else if (!pstrowned(str)) {
        pstrfree(&tmp);
        return PSTRTHROW_ENOMEM;
    } else {
        pstrfree(str);
        *str = tmp;
    }

    return PSTRING_OK;
}

int pstrisnormalized(const pstring_t *str, int form) {
    if (!str || (form != PSTR_NFC && form != PSTR_NFD))
        return PSTRING_FALSE;

    const char *end = pstrend(str);
    const char *chr = quick_check(pstrbuf(str), end, form);
    if (chr == end)
        return PSTRING_TRUE;

    /* compare each chunk with its normalization */
    codes_t c;
    codes_init(&c, NULL);
    int same = 1;

    while (same && chr < end) {
        const char *start = chr;
        uint32_t code;
        if (!pstr__read_code(&chr, end, &code))
            continue;

        if (read_chunk(&c, code, &chr, end, form)) {
            same = 0;
            break;
        }

        for (size_t i = 0; same && i < c.length; i++) {
            same = start < chr;
            if (same) {
                pstr__read_code(&start, chr, &code);
                same = code == c.items[i];
            }
        }
        same = same && start == chr;
    }

    codes_free(&c);
    return same ? PSTRING_TRUE : PSTRING_FALSE;
}
