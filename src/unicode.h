/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#ifndef PSTRING_UNICODE_PRIVATE_H
#define PSTRING_UNICODE_PRIVATE_H

#include <stdint.h>

typedef struct pstring_t pstring_t;

/* Reads a codepoint at `*chr`, which must be before `end`. Returns false if
   it was replaced, because it's not valid. */
int pstr__read_code(const char **chr, const char *end, uint32_t *code);

/* Finds the end of `out` in `str`, where the next item starts. Returns ENOENT
   if there are no more items. */
int pstr__next_start(
    const char **chr, const pstring_t *out, const pstring_t *str
);

#endif /* PSTRING_UNICODE_PRIVATE_H */
