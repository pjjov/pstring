/*  pstring - fully-featured string library for C

    Copyright 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#ifndef PSTRING_WORDEXP_WORDS_H
#define PSTRING_WORDEXP_WORDS_H

#include <pstring/core.h>

#define PSTR_ARRAY_DEFAULT_ALLOCATOR NULL
#include "../array.h"

/* The words that `pstrexpand_with` collects, and that `PSTREXPAND_GLOB`
   passes to the callback as `dst`. */
typedef PSTR_ARRAY(pstring_t) words_t;

static inline int words_push_dup(words_t *words, const pstring_t *s) {
    pstring_t *dst;

    if (!(dst = PSTR_ARRAY_INCR(words, 1)))
        return PSTRING_ENOMEM;

    if (pstrdup(dst, s, NULL)) {
        PSTR_ARRAY_DECR(words, 1);
        return PSTRING_ENOMEM;
    }

    return PSTRING_OK;
}

#endif
