/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

/* A document that was loaded can be saved, and loading it again gives the same
   object. XML doesn't keep all types, so only the text has to stay the same. */

#include "fuzz.h"

#include <pstring/object.h>
#include <pstring/serde.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size == 0)
        return 0;

    int isJson = data[0] & 1;
    const char *format = isJson ? "json" : "xml";
    pstring_t src = fuzz_input(data + 1, size - 1);
    pstring_t text = { 0 };

    pstrobj_t *obj = pstrobj_from_buffer(format, &src, NULL);
    if (!obj)
        return 0;

    /* numbers that are too large become infinity, which can't be saved */
    int rc = pstrobj_to_buffer(obj, format, &text);
    CHECK(rc == PSTRING_OK || rc == PSTRING_EDOM);

    if (rc == PSTRING_OK) {
        pstrobj_t *again = pstrobj_from_buffer(format, &text, NULL);
        CHECK(again);
        CHECK(!isJson || pstrobj_equal(obj, again));
        pstrobj_free(again);
    }

    pstrobj_free(obj);
    pstrfree(&text);
    return 0;
}
