/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

/* Expressions, patterns, braces and words. Nothing here reads files or runs
   commands. */

#include "fuzz.h"

static int get(long long *out, const pstring_t *name, void *user) {
    (void)user;
    *out = (long long)pstrlen(name);
    return PSTRING_OK;
}

static int set(const pstring_t *name, long long value, void *user) {
    (void)name;
    (void)value;
    (void)user;
    return PSTRING_OK;
}

static int expand(void *dst, void *src, int flags, int kind, void *user) {
    if (kind == PSTREXPAND_GLOB)
        return PSTRING_OK;
    if (kind == PSTREXPAND_TILDE)
        return pstrcats(dst, "/home", 0);
    return pstrexpand_default_cb(dst, src, flags, kind, user);
}

static void fuzz_match(const pstring_t *src, int flags) {
    /* the pattern and the name are separated by a null character */
    const char *split = pstrchr(src, '\0');
    if (!split)
        return;

    pstring_t name;
    pstrrange(&name, src, split + 1, pstrend(src));
    pstrglob_match(pstrbuf(src), &name, flags);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 2)
        return 0;

    pstring_t src = fuzz_input(data + 2, size - 2);
    pstrarray_t words = { 0 };
    long long value;

    switch (data[0] % 4) {
    case 0:
        pstreval(&value, &src, get, set, NULL);
        break;
    case 1:
        fuzz_match(&src, data[1]);
        break;
    case 2:
        /* the number of results is exponential */
        if (pstrstrcount(&src, PSTR("{")) <= 4
            && pstrstrcount(&src, PSTR("..")) <= 1
            && pstrbrace(&words, &src, NULL) == PSTRING_OK) {
            CHECK(words.length > 0);
            pstrarray_free(&words);
        }
        break;
    case 3:
        if (pstrstrcount(&src, PSTR("{")) <= 4
            && pstrstrcount(&src, PSTR("..")) <= 1
            && pstrexpand(&words, &src, PSTREXPAND_NOCMD, expand) == PSTRING_OK)
            pstrarray_free(&words);
        break;
    }

    return 0;
}
