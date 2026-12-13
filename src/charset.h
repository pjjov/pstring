/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

/* Sets of UTF-8 characters, for the functions of search.h and transform.h
   that take one as a string. Private, never installed. */

#ifndef PSTRING_CHARSET_H
#define PSTRING_CHARSET_H

#include <stddef.h>
#include <stdint.h>

#include "simd.h"

/* Longest set, in bytes: the rest of a longer one is ignored. */
#define PSTRING_MAX_SET 256

/** A set of characters, as `src/utf8.h` splits them.

    ASCII characters are found with the byte set `ascii`, and the others by
    their keys, which are sorted. To search for the members, `last` also holds
    the last byte of every other character, which the vector loops can find:
    continuation bytes are spread over 64 values, so they are rarer in text
    than lead bytes. The character around each byte that is found is then
    checked. Characters of two bytes, from U+0080 to U+07FF, are also in the
    bitmap `two`. Without other characters, `last` and `two` are not used. */
typedef struct pstr_charset {
    pstr_set_t ascii;
    pstr_set_t last;
    unsigned char two[(0xE0 - 0xC2) * 64 / 8];
    size_t count;
    uint32_t keys[PSTRING_MAX_SET];
} pstr_charset_t;

/** ASCII whitespace, the default set of the strip functions. */
extern const pstr_charset_t pstr__whitespace;

/** Compiles `set`, which is not `NULL`. The result is `local` or a set
    cached by the calling thread, valid until the next call. */
const pstr_charset_t *pstr__charset(pstr_charset_t *local, const char *set);

/** Index of the first character of `buffer` whose membership in `set` is
    `wanted`, or `length`. */
size_t pstr__charset_scan(
    const pstr_charset_t *set, const char *buffer, size_t length, int wanted
);

/** Index of the last character of `buffer` whose membership in `set` is
    `wanted`, or `length`. Its end is stored in `end`, if it's found. */
size_t pstr__charset_rscan(
    const pstr_charset_t *set,
    const char *buffer,
    size_t length,
    int wanted,
    size_t *end
);

#endif /* PSTRING_CHARSET_H */
