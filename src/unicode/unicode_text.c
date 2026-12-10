/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

/* The part of the unicode module that needs the Unicode tables. It's not built
   if the `unicode_tables` option is disabled. */

#include <pstring/core.h>
#include <pstring/unicode.h>

#include <cpolyfill/unicode.h>

#include <stdint.h>
#include <string.h>

#include "unicode_table.h"

#define EMOJI_SELECTOR 0xFE0F

static unsigned unicode_find(uint32_t code) {
    if (code > PF_UNICODE_MAX)
        code = PF_UNICODE_MAX; /* has no special properties */

    uint32_t at = unicode_stage1[code >> (UNICODE_LOW + UNICODE_HIGH)];
    uint32_t high = (code >> UNICODE_LOW) & ((1u << UNICODE_HIGH) - 1);
    at = unicode_stage2[(at << UNICODE_HIGH) | high];
    uint32_t low = code & ((1u << UNICODE_LOW) - 1);
    return unicode_words[unicode_stage3[(at << UNICODE_LOW) | low]];
}

static int word_width(unsigned word) {
    return (int)((word & UNICODE_WIDTH) >> UNICODE_WIDTH_SHIFT);
}

/* What was read of a grapheme cluster, to apply the rules of UAX #29. */
typedef struct cluster {
    unsigned prev;  /* break property of the last codepoint */
    int indicators; /* number of regional indicators */
    int conjunct;   /* 1 after a consonant, 2 if a linker followed */
    int emoji;      /* 1 after a pictograph, 2 if a joiner followed */
} cluster_t;

static void cluster_push(cluster_t *c, unsigned word) {
    unsigned type = word & UNICODE_BREAK;

    switch (word & UNICODE_CONJUNCT) {
    case CONJUNCT_CONSONANT:
        c->conjunct = 1;
        break;
    case CONJUNCT_LINKER:
        c->conjunct = c->conjunct ? 2 : 0;
        break;
    case CONJUNCT_EXTEND:
        break;
    default:
        c->conjunct = 0;
    }

    if (word & UNICODE_PICTOGRAPHIC)
        c->emoji = 1;
    else if (type == BREAK_ZWJ && c->emoji == 1)
        c->emoji = 2;
    else if (type != BREAK_EXTEND || c->emoji == 2)
        c->emoji = 0;

    c->indicators += type == BREAK_REGIONAL_INDICATOR;
    c->prev = type;
}

/* Applies the rules of UAX #29 that only depend on the break properties of
   two adjacent codepoints. Returns -1 if the other rules decide. */
static int pair_joins(unsigned prev, unsigned next) {
    /* GB3, GB4, GB5 */
    if (prev == BREAK_CR && next == BREAK_LF)
        return 1;
    if (prev == BREAK_CR || prev == BREAK_LF || prev == BREAK_CONTROL)
        return 0;
    if (next == BREAK_CR || next == BREAK_LF || next == BREAK_CONTROL)
        return 0;

    /* GB9, GB9a, GB9b */
    if (next == BREAK_EXTEND || next == BREAK_ZWJ || next == BREAK_SPACINGMARK)
        return 1;
    if (prev == BREAK_PREPEND)
        return 1;

    /* GB6, GB7, GB8 */
    if (prev == BREAK_L)
        return next == BREAK_L || next == BREAK_V || next == BREAK_LV
            || next == BREAK_LVT;
    if (prev == BREAK_LV || prev == BREAK_V)
        return next == BREAK_V || next == BREAK_T;
    if (prev == BREAK_LVT || prev == BREAK_T)
        return next == BREAK_T;

    return -1;
}

/* Checks if a codepoint belongs to the cluster before it. */
static int cluster_joins(const cluster_t *c, unsigned word) {
    int joins = pair_joins(c->prev, word & UNICODE_BREAK);
    if (joins >= 0)
        return joins;

    /* GB9c */
    if (c->conjunct == 2 && (word & UNICODE_CONJUNCT) == CONJUNCT_CONSONANT)
        return 1;

    /* GB11 */
    if (c->emoji == 2 && (word & UNICODE_PICTOGRAPHIC))
        return 1;

    /* GB12, GB13 */
    return c->prev == BREAK_REGIONAL_INDICATOR
        && (word & UNICODE_BREAK) == BREAK_REGIONAL_INDICATOR
        && c->indicators % 2 == 1;
}

/* Reads the property word of the codepoint that ends at `*chr`. */
static unsigned read_prev_word(const char **chr, const char *begin) {
    uint32_t code;
    pstr__read_prev_code(chr, begin, &code);
    return unicode_find(code);
}

/* Checks if the codepoint with the property word `next` belongs to the
   cluster before it, whose last codepoint has the word `prev` and starts at
   `chr`. The text between `begin` and `chr` is read for the context. */
static int cluster_joins_back(
    unsigned prev, unsigned next, const char *chr, const char *begin
) {
    int joins = pair_joins(prev & UNICODE_BREAK, next & UNICODE_BREAK);
    if (joins >= 0)
        return joins;

    /* GB9c: Consonant [Extend Linker]* Linker [Extend Linker]* x Consonant */
    if ((next & UNICODE_CONJUNCT) == CONJUNCT_CONSONANT) {
        const char *at = chr;
        int linked = 0;
        unsigned word = prev;
        for (;;) {
            unsigned conjunct = word & UNICODE_CONJUNCT;
            if (conjunct == CONJUNCT_CONSONANT)
                return linked;
            if (conjunct != CONJUNCT_LINKER && conjunct != CONJUNCT_EXTEND)
                break;
            linked |= conjunct == CONJUNCT_LINKER;
            if (at == begin)
                break;
            word = read_prev_word(&at, begin);
        }
    }

    /* GB11: ExtPict Extend* ZWJ x ExtPict */
    if ((next & UNICODE_PICTOGRAPHIC) && (prev & UNICODE_BREAK) == BREAK_ZWJ) {
        const char *at = chr;
        while (at > begin) {
            unsigned word = read_prev_word(&at, begin);
            if (word & UNICODE_PICTOGRAPHIC)
                return 1;
            if ((word & UNICODE_BREAK) != BREAK_EXTEND)
                break;
        }
    }

    /* GB12, GB13: an odd number of indicators before the break */
    if ((prev & UNICODE_BREAK) == BREAK_REGIONAL_INDICATOR
        && (next & UNICODE_BREAK) == BREAK_REGIONAL_INDICATOR) {
        const char *at = chr;
        size_t count = 1;
        while (at > begin
               && (read_prev_word(&at, begin) & UNICODE_BREAK)
                   == BREAK_REGIONAL_INDICATOR)
            count++;
        return count % 2 == 1;
    }

    return 0;
}

/* Returns the start of the cluster that ends at `end`,
   which must be after `begin`. */
static const char *read_prev_cluster(const char *begin, const char *end) {
    const char *chr = end;
    unsigned next = read_prev_word(&chr, begin);

    while (chr > begin) {
        const char *prev = chr;
        unsigned word = read_prev_word(&prev, begin);
        if (!cluster_joins_back(word, next, prev, begin))
            break;
        next = word;
        chr = prev;
    }

    return chr;
}

/* Returns the end of the cluster at `chr`, which must be before `end`,
   and stores its width in `width`. */
static const char *read_cluster(
    const char *chr, const char *end, size_t *width
) {
    cluster_t c = { 0 };
    uint32_t code;

    pstr__read_code(&chr, end, &code);
    unsigned word = unicode_find(code);
    unsigned base = word; /* last codepoint that isn't a part of another */
    int last = word_width(word);
    size_t total = (size_t)last;

    cluster_push(&c, word);

    while (chr < end) {
        const char *next = chr;
        pstr__read_code(&next, end, &code);
        word = unicode_find(code);

        if (!cluster_joins(&c, word))
            break;

        int joined = c.emoji == 2 && (word & UNICODE_PICTOGRAPHIC);
        int toned = c.emoji == 1 && code >= 0x1F3FB && code <= 0x1F3FF;
        int styled = code == EMOJI_SELECTOR && (base & UNICODE_EMOJI)
            && (base & UNICODE_BREAK) != BREAK_REGIONAL_INDICATOR;

        if (joined || toned || styled) {
            /* shown as an emoji, even if the base is a narrow symbol */
            if (last == 1) {
                total++;
                last = 2;
            }
        } else if (word_width(word) > 0) {
            last = word_width(word);
            total += (size_t)last;
            base = word;
        }

        cluster_push(&c, word);
        chr = next;
    }

    *width = total;
    return chr;
}

int pstrnextgrapheme(pstring_t *out, const pstring_t *str) {
    const char *start = NULL;
    size_t width;

    int res = pstr__next_start(&start, out, str);
    if (res)
        return res;

    const char *end = read_cluster(start, pstrend(str), &width);
    return pstrrange(out, NULL, start, end);
}

int pstrprevgrapheme(pstring_t *out, const pstring_t *str) {
    const char *end = NULL;

    int res = pstr__prev_start(&end, out, str);
    if (res)
        return res;

    const char *start = read_prev_cluster(pstrbuf(str), end);
    return pstrrange(out, NULL, start, end);
}

size_t pstrwidth(const pstring_t *str) {
    size_t length = pstrlen(str);
    size_t total = 0;

    if (length == 0)
        return 0;

    const char *chr = pstrbuf(str);
    const char *end = chr + length;

    while (chr < end) {
        /* the last ASCII character can be combined with what follows */
        size_t span = pstr__ascii_span(chr, (size_t)(end - chr));
        for (; span > 1; span--, chr++)
            total += *chr >= 0x20 && *chr != 0x7F;

        size_t width;
        chr = read_cluster(chr, end, &width);
        total += width;
    }

    return total;
}

static int pad(pstring_t *str, size_t left, size_t right, char chr) {
    if (left > SIZE_MAX - right || left + right > SIZE_MAX / 4
        || (!pstrowned(str) && left + right > pstrcap(str) - pstrlen(str)))
        return PSTRTHROW_ENOMEM;

    /* reserve everything first, so that a failure doesn't change `str` */
    if (pstrreserve(str, left + right))
        return PSTRING_ENOMEM;

    size_t length = pstrlen(str);
    char *buffer = pstrbuf(str);
    memmove(buffer + left, buffer, length);
    memset(buffer, chr, left);
    memset(buffer + left + length, chr, right);
    pstr__setlen(str, left + length + right);
    return PSTRING_OK;
}

/* Returns the number of columns missing in `str`, or an error. */
static int missing(size_t *out, const pstring_t *str, size_t width, char chr) {
    if (!str || chr < 0x20 || chr >= 0x7F)
        return PSTRTHROW_EINVAL;

    size_t current = pstrwidth(str);
    *out = current < width ? width - current : 0;
    return PSTRING_OK;
}

int pstrpad(pstring_t *str, size_t width, char chr) {
    size_t count = 0;
    int res = missing(&count, str, width, chr);
    return res ? res : pad(str, count / 2, count - count / 2, chr);
}

int pstrlpad(pstring_t *str, size_t width, char chr) {
    size_t count = 0;
    int res = missing(&count, str, width, chr);
    return res ? res : pad(str, count, 0, chr);
}

int pstrrpad(pstring_t *str, size_t width, char chr) {
    size_t count = 0;
    int res = missing(&count, str, width, chr);
    return res ? res : pad(str, 0, count, chr);
}

int pstrtruncwidth(pstring_t *str, size_t width, const char *suffix) {
    if (!str)
        return PSTRTHROW_EINVAL;

    if (pstrwidth(str) <= width)
        return PSTRING_OK;

    size_t length = suffix ? strlen(suffix) : 0;
    if (length > 0) {
        pstring_t tmp;
        pstrwrapb(&tmp, (char *)suffix, length, length);

        size_t columns = pstrwidth(&tmp);
        if (columns <= width)
            width -= columns;
        else
            length = 0;
    }

    const char *chr = pstrbuf(str);
    const char *end = pstrend(str);

    while (chr < end) {
        size_t columns;
        const char *next = read_cluster(chr, end, &columns);
        if (columns > width)
            break;
        width -= columns;
        chr = next;
    }

    size_t cut = (size_t)(chr - pstrbuf(str));
    if (length > 0) {
        if (cut + length > pstrcap(str)) {
            if (!pstrowned(str))
                return PSTRTHROW_ENOMEM;
            if (pstrreserve(str, length))
                return PSTRING_ENOMEM;
        }
        memcpy(pstrbuf(str) + cut, suffix, length);
    }

    pstr__setlen(str, cut + length);
    return PSTRING_OK;
}

static int is_blank(char c) { return c == ' ' || c == '\t'; }

int pstrwordwrap(pstring_t *str, size_t width) {
    if (!str || width == 0)
        return PSTRTHROW_EINVAL;

    const char *chr = pstrbuf(str);
    const char *end = pstrend(str);
    char *out = pstrbuf(str);
    size_t column = 0;
    int first = 1; /* no words in this line yet */

    while (chr < end) {
        if (*chr == '\n') {
            *out++ = *chr++;
            column = 0;
            first = 1;
            continue;
        }

        const char *word = chr;
        while (word < end && is_blank(*word))
            word++;

        const char *next = word;
        while (next < end && !is_blank(*next) && *next != '\n')
            next++;

        pstring_t slice;
        pstrrange(&slice, NULL, word, next);
        size_t gap = (size_t)(word - chr);
        size_t columns = pstrwidth(&slice);

        /* There is always a gap before a word that isn't the first one, so
           the output never overtakes the input. */
        if (!first && columns > 0 && column + gap + columns > width) {
            *out++ = '\n';
            chr = word;
            column = columns;
        } else {
            column += gap + columns;
        }

        memmove(out, chr, (size_t)(next - chr));
        out += next - chr;
        chr = next;
        first = 0;
    }

    pstr__setlen(str, (size_t)(out - pstrbuf(str)));
    return PSTRING_OK;
}

int pstrcode_width(uint32_t code) { return word_width(unicode_find(code)); }

static int has_class(uint32_t code, unsigned mask) {
    return unicode_find(code) & mask ? PSTRING_TRUE : PSTRING_FALSE;
}

int pstrcode_isalpha(uint32_t code) { return has_class(code, UNICODE_ALPHA); }
int pstrcode_isdigit(uint32_t code) { return has_class(code, UNICODE_DIGIT); }
int pstrcode_isspace(uint32_t code) { return has_class(code, UNICODE_SPACE); }
int pstrcode_ispunct(uint32_t code) { return has_class(code, UNICODE_PUNCT); }
int pstrcode_isalnum(uint32_t code) {
    return has_class(code, UNICODE_ALPHA | UNICODE_DIGIT);
}
