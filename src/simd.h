/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

/* Byte sets and the vector loops that search for them, from simd.c.
   Private, never installed. */

#ifndef PSTRING_SIMD_H
#define PSTRING_SIMD_H

#include <stddef.h>
#include <string.h>

/** A set of bytes, compiled into two 16-byte tables, used by the vectorised
    `pshufb` or `tbl` lookup and by the scalar code alike: `low` for bytes
    below 0x80 and `high` for the others.

    Entry `i` of `low` holds a bitmask of every high nibble `h` such that the
    byte `(h << 4) | i` is a member of the set, and `high` does the same for
    `((h + 8) << 4) | i`. Both lookups give 0 for an index with the top bit
    set, so a byte only finds its row in the table that covers it. Testing a
    vector of bytes then takes three lookups, however large the set is.

    There is no separate bitmap for the scalar code: updating it made a
    chain of dependent loads and stores, as neighbouring characters share
    its bytes, which took most of the time of a call with a large set. */
typedef struct pstr_set {
    unsigned char low[16];
    unsigned char high[16];
} pstr_set_t;

static inline void pstr__set_add(pstr_set_t *s, unsigned char c) {
    unsigned char *table = c < 0x80 ? s->low : s->high;
    table[c & 0x0F] |= (unsigned char)(1u << ((c >> 4) & 7));
}

static inline int pstr__set_test(const pstr_set_t *s, char c) {
    unsigned char u = (unsigned char)c;
    const unsigned char *table = u < 0x80 ? s->low : s->high;
    return (table[u & 0x0F] >> ((u >> 4) & 7)) & 1;
}

/** Index of the first byte of `buffer` whose membership in `set` is
    `wanted`, or `length`. */
size_t pstr__scan(
    const char *buffer, size_t length, const pstr_set_t *set, int wanted
);

/** Index of the last byte of `buffer` whose membership in `set` is
    `wanted`, or `length`. */
size_t pstr__rscan(
    const char *buffer, size_t length, const pstr_set_t *set, int wanted
);

#endif /* PSTRING_SIMD_H */
