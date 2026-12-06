/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include <pstring/casing.h>
#include <pstring/core.h>

#include <cpolyfill/unicode.h>

#include <string.h>

#include "casing_table.h"
#include "simd.h"

/* The order is shared with tools/casing.py. */
enum casing_op {
    CASING_TO_LOWER,
    CASING_TO_UPPER,
    CASING_TO_TITLE,
    CASING_TO_FOLD,
};

#define CASING_CASED (CASING_LOWER | CASING_UPPER | CASING_TITLE)

#define CAPITAL_SIGMA 0x03A3
#define FINAL_SIGMA 0x03C2

/* Invalid bytes are represented by values after the last code point. */
#define INVALID_BYTE 0x110000

static const casing_record_t *casing_find(uint32_t code) {
    if (code >= CASING_LIMIT)
        code = 0; /* NUL has no mappings or flags */

    uint32_t block = casing_stage1[code >> CASING_SHIFT];
    uint32_t low = code & ((1u << CASING_SHIFT) - 1);
    return &casing_records[casing_stage2[(block << CASING_SHIFT) | low]];
}

static int casing_flags(uint32_t code) {
    if (code < CASING_LIMIT)
        return casing_find(code)->flags;

    size_t count = sizeof(casing_ignorable) / sizeof(casing_ignorable[0]);
    for (size_t i = 0; i < count; i++)
        if (code >= casing_ignorable[i][0] && code <= casing_ignorable[i][1])
            return CASING_IGNORABLE;

    return 0;
}

static uint32_t casing_simple(uint32_t code, int op) {
    return code + (uint32_t)casing_find(code)->simple[op];
}

/* Reads a character at `*chr`, which must be before `end`. */
static uint32_t read_char(const char **chr, const char *end) {
    unsigned char byte = (unsigned char)**chr;

    if (byte < 0x80) {
        (*chr)++;
        return byte;
    }

    uint32_t code;
    int size = pf_utf8_decode(*chr, (size_t)(end - *chr), &code);

    if (size <= 0) {
        (*chr)++;
        return INVALID_BYTE + byte;
    }

    *chr += size;
    return code;
}

/* Writes `code` to `out`, returning the number of bytes used. */
static size_t write_char(char out[4], uint32_t code) {
    if (code >= INVALID_BYTE) {
        out[0] = (char)(code - INVALID_BYTE);
        return 1;
    }

    return (size_t)pf_utf8_encode(code, out);
}

/* Updates `cased`, which tells if the last character that isn't
   case-ignorable is cased. This is the left context of a final sigma. */
static int next_context(int cased, int flags) {
    return flags & CASING_IGNORABLE ? cased : (flags & CASING_CASED) != 0;
}

/* Checks if the text at `chr` continues the word before it. */
static int word_continues(const char *chr, const char *end) {
    while (chr < end) {
        int flags = casing_flags(read_char(&chr, end));
        if (!(flags & CASING_IGNORABLE))
            return (flags & CASING_CASED) != 0;
    }

    return 0;
}

typedef struct casing_result {
    size_t length;
    int overlaps; /* the output would overwrite input that wasn't read yet */
} casing_result_t;

/* Converts `src` to `out`, or only measures the result if `out` is `NULL`.
   The first character is converted with `first` and the others with `op`.
   `out` can be equal to `src`, unless the result `overlaps`. */
static casing_result_t convert(
    char *out, const char *src, size_t length, int first, int op
) {
    casing_result_t result = { 0, 0 };
    const char *chr = src;
    const char *end = src + length;
    int cased = 0;

    while (chr < end) {
        int current = chr == src ? first : op;

        if ((unsigned char)*chr < 0x80) {
            size_t left = (size_t)(end - chr);
            size_t span = current == op ? pstr__ascii_span(chr, left) : 1;
            const char *last = chr + span;

            /* Find the context before writing, which can overwrite `chr`. */
            while (last > chr) {
                int flags = casing_flags((unsigned char)*--last);
                if (!(flags & CASING_IGNORABLE)) {
                    cased = next_context(cased, flags);
                    break;
                }
            }

            if (out) {
                int upper = current == CASING_TO_UPPER
                    || current == CASING_TO_TITLE;
                pstr__ascii_flip(
                    out + result.length, chr, span, upper ? 'a' : 'A'
                );
            }

            chr += span;
            result.length += span;
            continue;
        }

        uint32_t code = read_char(&chr, end);
        const casing_record_t *record = casing_find(code);
        const uint16_t *full = &casing_expansions[record->full[current]];

        char bytes[12];
        size_t size = 0;

        if (*full > 0) {
            for (int i = 1; i <= *full; i++)
                size += write_char(&bytes[size], full[i]);
        } else if (
            code == CAPITAL_SIGMA && current == CASING_TO_LOWER && cased
            && !word_continues(chr, end)
        ) {
            size = write_char(bytes, FINAL_SIGMA);
        } else {
            uint32_t to = code + (uint32_t)record->simple[current];
            size = write_char(bytes, to);
        }

        cased = next_context(cased, casing_flags(code));

        if (out)
            memcpy(out + result.length, bytes, size);

        result.length += size;
        if (result.length > (size_t)(chr - src))
            result.overlaps = 1;
    }

    return result;
}

static int convert_pstring(pstring_t *str, int first, int op) {
    if (!str)
        return PSTRTHROW_EINVAL;

    char *buffer = pstrbuf(str);
    size_t length = pstrlen(str);
    casing_result_t result = convert(NULL, buffer, length, first, op);

    if (!result.overlaps) {
        convert(buffer, buffer, length, first, op);
        pstr__setlen(str, result.length);
        return PSTRING_OK;
    }

    int fits = result.length <= pstrcap(str);
    if (!fits && !pstrowned(str))
        return PSTRTHROW_ENOMEM;

    pstring_t tmp;
    if (pstralloc(&tmp, result.length, pstrallocator(str)))
        return PSTRING_ENOMEM;

    convert(pstrbuf(&tmp), buffer, length, first, op);
    pstr__setlen(&tmp, result.length);

    if (fits) {
        memcpy(buffer, pstrbuf(&tmp), result.length);
        pstr__setlen(str, result.length);
        pstrfree(&tmp);
    } else {
        pstrfree(str);
        *str = tmp;
    }

    return PSTRING_OK;
}

int pstrtolower(pstring_t *str) {
    return convert_pstring(str, CASING_TO_LOWER, CASING_TO_LOWER);
}

int pstrtoupper(pstring_t *str) {
    return convert_pstring(str, CASING_TO_UPPER, CASING_TO_UPPER);
}

int pstrcapitalize(pstring_t *str) {
    return convert_pstring(str, CASING_TO_TITLE, CASING_TO_LOWER);
}

int pstrcasefold(pstring_t *str) {
    return convert_pstring(str, CASING_TO_FOLD, CASING_TO_FOLD);
}

/* Checks if `str` has cased characters and all of them have `flag`. */
static int all_cased(const pstring_t *str, int flag) {
    const char *chr = pstrbuf(str);
    size_t length = pstrlen(str);
    int found = PSTRING_FALSE;

    if (length == 0)
        return PSTRING_FALSE;

    for (const char *end = chr + length; chr < end;) {
        int flags = casing_flags(read_char(&chr, end)) & CASING_CASED;
        if (flags & ~flag)
            return PSTRING_FALSE;
        if (flags)
            found = PSTRING_TRUE;
    }

    return found;
}

int pstrislower(const pstring_t *str) { return all_cased(str, CASING_LOWER); }
int pstrisupper(const pstring_t *str) { return all_cased(str, CASING_UPPER); }

/* Iterates over the case folded form of a string. */
typedef struct folder {
    const char *chr;
    const char *end;
    const uint16_t *pending; /* rest of the last character's expansion */
    int left;                /* number of `pending` code points */
} folder_t;

static folder_t folder_new(const char *buffer, size_t length) {
    return (folder_t) { buffer, length ? buffer + length : buffer, NULL, 0 };
}

static int folder_done(const folder_t *f) {
    return f->left == 0 && f->chr == f->end;
}

static uint32_t folder_next(folder_t *f) {
    if (f->left > 0) {
        f->left--;
        return *f->pending++;
    }

    uint32_t code = read_char(&f->chr, f->end);
    if (code < 0x80)
        return code >= 'A' && code <= 'Z' ? code + ('a' - 'A') : code;

    const casing_record_t *record = casing_find(code);
    const uint16_t *full = &casing_expansions[record->full[CASING_TO_FOLD]];

    if (*full > 0) {
        f->left = *full - 1;
        f->pending = full + 2;
        return full[1];
    }

    return code + (uint32_t)record->simple[CASING_TO_FOLD];
}

int pstrcasecmp(const pstring_t *left, const pstring_t *right) {
    if (left == right)
        return 0;

    folder_t l = folder_new(pstrbuf(left), pstrlen(left));
    folder_t r = folder_new(pstrbuf(right), pstrlen(right));

    while (!folder_done(&l) && !folder_done(&r)) {
        uint32_t a = folder_next(&l);
        uint32_t b = folder_next(&r);
        if (a != b)
            return a < b ? -1 : 1;
    }

    /* a proper prefix sorts before the longer string */
    return folder_done(&r) - folder_done(&l);
}

int pstrcasecmps(const pstring_t *left, const char *right, size_t length) {
    pstring_t tmp = { 0 };
    if (right)
        pstrwrap(&tmp, (char *)right, length, length);
    return pstrcasecmp(left, &tmp);
}

int pstrcaseequal(const pstring_t *left, const pstring_t *right) {
    return pstrcasecmp(left, right) == 0 ? PSTRING_TRUE : PSTRING_FALSE;
}

int pstrcaseequals(const pstring_t *left, const char *right, size_t length) {
    return pstrcasecmps(left, right, length) == 0 ? PSTRING_TRUE
                                                  : PSTRING_FALSE;
}

/* Returns the end of the match of `sub` at `chr`, or `NULL`. */
static const char *match_folded(
    const char *chr, const char *end, const pstring_t *sub
) {
    folder_t f = folder_new(chr, (size_t)(end - chr));
    folder_t s = folder_new(pstrbuf(sub), pstrlen(sub));

    while (!folder_done(&s))
        if (folder_done(&f) || folder_next(&f) != folder_next(&s))
            return NULL;

    return f.left == 0 ? f.chr : NULL;
}

int pstrcasestr(pstring_t *out, const pstring_t *str, const pstring_t *sub) {
    if (!out || !str || !sub)
        return PSTRTHROW_EINVAL;

    const char *chr = pstrbuf(str);
    const char *end = pstrend(str);

    for (;;) {
        const char *match = match_folded(chr, end, sub);
        if (match)
            return pstrrange(out, NULL, chr, match);
        if (chr == end)
            return PSTRING_ENOENT;
        read_char(&chr, end);
    }
}

uint32_t pstrcode_tolower(uint32_t code) {
    return casing_simple(code, CASING_TO_LOWER);
}

uint32_t pstrcode_toupper(uint32_t code) {
    return casing_simple(code, CASING_TO_UPPER);
}

uint32_t pstrcode_totitle(uint32_t code) {
    return casing_simple(code, CASING_TO_TITLE);
}

uint32_t pstrcode_casefold(uint32_t code) {
    return casing_simple(code, CASING_TO_FOLD);
}

int pstrcode_islower(uint32_t code) {
    return casing_flags(code) & CASING_LOWER ? PSTRING_TRUE : PSTRING_FALSE;
}

int pstrcode_isupper(uint32_t code) {
    return casing_flags(code) & CASING_UPPER ? PSTRING_TRUE : PSTRING_FALSE;
}

int pstrcode_istitle(uint32_t code) {
    return casing_flags(code) & CASING_TITLE ? PSTRING_TRUE : PSTRING_FALSE;
}
