/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

/* Every TOML document that loads can be saved, and loading the result gives
   the same object, which saves as the same text. */

#include "fuzz.h"

#include <pstring/object.h>
#include <pstring/serde.h>

#include <math.h>

/* NaN isn't equal to itself, so trees that hold one never compare equal. */
static int has_nan(const pstrobj_t *obj) {
    if (obj->type == PSTROBJ_DOUBLE && isnan(obj->as.double_))
        return 1;
    for (const pstrobj_t *c = obj->child; c; c = c->next)
        if (has_nan(c))
            return 1;
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    pstring_t src = fuzz_input(data, size);
    pstring_t text = { 0 }, again = { 0 };

    pstrobj_t *obj = pstrobj_from_buffer("toml", &src, NULL);
    if (!obj)
        return 0;

    CHECK(pstrobj_to_buffer(obj, "toml", &text) == PSTRING_OK);

    pstrobj_t *copy = pstrobj_from_buffer("toml", &text, NULL);
    CHECK(copy);
    CHECK(has_nan(obj) || pstrobj_equal(obj, copy));
    CHECK(pstrobj_to_buffer(copy, "toml", &again) == PSTRING_OK);
    CHECK(pstrequal(&text, &again));

    pstrobj_free(copy);
    pstrobj_free(obj);
    pstrfree(&text);
    pstrfree(&again);
    return 0;
}
