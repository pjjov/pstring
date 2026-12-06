/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#ifndef PSTRING_SIMD_H
#define PSTRING_SIMD_H

#include <stddef.h>

/* Returns the number of ASCII bytes at the start of `str`. */
size_t pstr__ascii_span(const char *str, size_t length);

/* Copies ASCII bytes from `src` to `dst`, changing the case of the 26 letters
   starting with `first` ('a' or 'A'). The buffers may overlap only if `dst`
   is not after `src`. */
void pstr__ascii_flip(char *dst, const char *src, size_t length, char first);

#endif /* PSTRING_SIMD_H */
