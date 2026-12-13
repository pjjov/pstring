/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

/* Splitting text into characters, for the functions that work on whole
   characters without the Unicode tables. Private, never installed.

   A character is a valid UTF-8 sequence or, failing that, a single byte:
   each byte that is not part of a valid sequence is a character of its own.
   This is the rule of `pstrglob_match` and of the casing functions, and it
   lets sets of raw bytes keep working on binary data. */

#ifndef PSTRING_UTF8_H
#define PSTRING_UTF8_H

#include <stddef.h>
#include <stdint.h>

/** Length of the character at `chr`, which must be before `end`: the length
    of a valid sequence, or 1 for a byte that doesn't start one. */
static inline size_t pstr__utf8_len(const char *chr, const char *end) {
    const unsigned char *s = (const unsigned char *)chr;
    size_t left = (size_t)(end - chr);
    unsigned char lead = s[0];
    unsigned char min = 0x80, max = 0xBF;
    size_t size;

    if (lead < 0xC2)
        return 1; /* ASCII, continuation bytes and overlong leads */
    if (lead < 0xE0) {
        size = 2;
    } else if (lead < 0xF0) {
        size = 3;
        if (lead == 0xE0)
            min = 0xA0; /* overlong */
        else if (lead == 0xED)
            max = 0x9F; /* surrogates */
    } else if (lead < 0xF5) {
        size = 4;
        if (lead == 0xF0)
            min = 0x90; /* overlong */
        else if (lead == 0xF4)
            max = 0x8F; /* above U+10FFFF */
    } else {
        return 1;
    }

    if (left < size || s[1] < min || s[1] > max)
        return 1;
    for (size_t i = 2; i < size; i++)
        if ((s[i] & 0xC0) != 0x80)
            return 1;
    return size;
}

/** Start of the character that ends at `end`, which must be after `begin`
    and where a character ends when the text is read from `begin`. */
static inline const char *pstr__utf8_prev(const char *begin, const char *end) {
    const char *start = end - 1;

    /* Every byte that is not a continuation byte starts a character, so the
       one that ends at `end` can only start at the closest one. */
    while (start > begin && end - start < 4
           && ((unsigned char)*start & 0xC0) == 0x80)
        start--;

    return start + pstr__utf8_len(start, end) == end ? start : end - 1;
}

/** Packs the `length` bytes of a character into a number, so characters can
    be compared and sorted. Continuation bytes are never zero, so characters
    of different lengths get different numbers. */
static inline uint32_t pstr__utf8_key(const char *chr, size_t length) {
    const unsigned char *s = (const unsigned char *)chr;
    uint32_t key = 0;
    for (size_t i = 0; i < length; i++)
        key |= (uint32_t)s[i] << (8 * i);
    return key;
}

/** The codepoint of a character of `length` bytes from `pstr__utf8_len`, or
    U+FFFD for a single byte that is not valid. */
static inline uint32_t pstr__utf8_code(const char *chr, size_t length) {
    const unsigned char *s = (const unsigned char *)chr;
    switch (length) {
    case 2:
        return ((uint32_t)(s[0] & 0x1F) << 6) | (s[1] & 0x3F);
    case 3:
        return ((uint32_t)(s[0] & 0x0F) << 12) | ((uint32_t)(s[1] & 0x3F) << 6)
            | (s[2] & 0x3F);
    case 4:
        return ((uint32_t)(s[0] & 0x07) << 18) | ((uint32_t)(s[1] & 0x3F) << 12)
            | ((uint32_t)(s[2] & 0x3F) << 6) | (s[3] & 0x3F);
    default:
        return s[0] < 0x80 ? s[0] : 0xFFFD;
    }
}

#endif /* PSTRING_UTF8_H */
