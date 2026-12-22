/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

/* Any template either fails to compile, or renders the same text twice. */

#include "fuzz.h"

#include <pstring/object.h>
#include <pstring/template.h>

static pstrobj_t *data;
static pstrtmpl_t *partial;

static int find_partial(
    const pstrtmpl_t **out, const pstring_t *name, void *user
) {
    *out = partial;
    return PSTRING_OK;
}

static void init(void) {
    data = pstrobj_from_buffer(
        "json",
        PSTR(
            "{\"a\":[1,{\"b\":\"<x>\\ny\"}],\"b\":\"&\",\"c\":{\"a\":2.5},"
            "\"d\":true,\"e\":null}"
        ),
        NULL
    );
    partial = pstrtmpl_compile(
        PSTR("{{b}}\n\n{{#c}}\n {{a}}\n{{/c}}\n{{! x }}y"), NULL
    );
    CHECK(data && partial);
}

int LLVMFuzzerTestOneInput(const uint8_t *input, size_t size) {
    if (!data)
        init();

    /* the time to render nested lists is exponential */
    size_t sections = 0;
    for (size_t i = 0; i < size; i++)
        sections += input[i] == '#';
    if (sections > 12 || size > 4096)
        return 0;

    pstring_t src = fuzz_input(input, size);
    pstring_t out = { 0 }, again = { 0 };
    pstrtmpl_options_t options = { .partial = find_partial };

    pstrtmpl_t *t = pstrtmpl_compile(&src, NULL);
    if (!t) {
        CHECK(*pstrtmpl_last_error());
        return 0;
    }

    int rc = pstrtmpl_render_buffer(t, data, &options, &out);
    CHECK(pstrtmpl_render_buffer(t, data, &options, &again) == rc);
    CHECK(pstrequal(&out, &again));
    CHECK(!rc || (pstrlen(&out) == 0 && *pstrtmpl_last_error()));

    pstrtmpl_free(t);
    pstrfree(&out);
    pstrfree(&again);
    return 0;
}
