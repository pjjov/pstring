/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#ifndef PSTRING_FUZZ_H
#define PSTRING_FUZZ_H

#include <pstring/pstring.h>

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

/* Stops the fuzzer and saves the input, also in release builds. */
#define CHECK(cond) ((cond) ? (void)0 : abort())

/* Called by libFuzzer for every input. `data` is not null-terminated. */
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

/* Wraps the input as a slice. */
static inline pstring_t fuzz_input(const uint8_t *data, size_t size) {
    pstring_t str;
    CHECK(0 == pstrwrapb(&str, (char *)data, size, size));
    return str;
}

#endif /* PSTRING_FUZZ_H */
