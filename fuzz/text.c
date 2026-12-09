/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

/* Functions for text, which have to accept invalid UTF-8. */

#include "fuzz.h"

#include <string.h>

static void fuzz_search(const pstring_t *src) {
    /* the first byte is the length of the substring */
    size_t length = pstrlen(src) > 0 ? (unsigned char)pstrget(src, 0) % 8 : 0;
    pstring_t sub, str, joined = { 0 };
    pstrarray_t parts = { 0 };

    pstrslice(&sub, src, 1, 1 + length);
    pstrslice(&str, src, 1 + length, pstrlen(src));

    const char *first = pstrstr(&str, &sub);
    const char *last = pstrrstr(&str, &sub);
    CHECK(!first == !last && first <= last);

    if (pstrlen(&sub) > 0) {
        CHECK(0 == pstrarray_split(&parts, &str, &sub));
        CHECK(parts.length == pstrstrcount(&str, &sub) + 1);
        CHECK(0 == pstrjoinsep(&joined, parts.items, parts.length, &sub));
        CHECK(pstrequal(&joined, &str));

        CHECK(0 == pstrrepl(&joined, &sub, PSTR("longer than it was"), 0));
        CHECK(0 == pstrarray_sort(&parts, NULL));
        for (size_t i = 1; i < parts.length; i++)
            CHECK(pstrcmp(&parts.items[i - 1], &parts.items[i]) <= 0);
    }

    pstrarray_free(&parts);
    pstrfree(&joined);
}

static void fuzz_numbers(const pstring_t *src) {
    int64_t integer;
    uint64_t unsigned_;
    double number;
    size_t length;

    for (int base = 0; base <= 36; base += base == 0 ? 2 : 1) {
        if (pstrtoint64(&integer, src, &length, base) == PSTRING_OK)
            CHECK(length > 0 && length <= pstrlen(src));
        if (pstrtouint64(&unsigned_, src, &length, base) == PSTRING_OK)
            CHECK(length > 0 && length <= pstrlen(src));
    }

    if (pstrtodouble(&number, src, &length) == PSTRING_OK)
        CHECK(length > 0 && length <= pstrlen(src));
}

static void fuzz_unicode(const pstring_t *src, size_t width) {
    pstring_t str = { 0 };

    CHECK(0 == pstrdup(&str, src, NULL));
    CHECK(0 == pstrfixutf8(&str));
    CHECK(pstrisutf8(&str));
    CHECK(pstrcount(&str) == pstrcount(src));

    CHECK(0 == pstrtruncate(&str, width));
    CHECK(pstrlen(&str) <= width && pstrisutf8(&str));
    pstrfree(&str);

#ifndef PSTRING_NO_UNICODE_TABLES
    CHECK(0 == pstrdup(&str, src, NULL));
    CHECK(0 == pstrwordwrap(&str, width + 1));
    CHECK(pstrlen(&str) <= pstrlen(src));
    CHECK(0 == pstrtruncwidth(&str, width, "…"));
    CHECK(pstrwidth(&str) <= width);
    CHECK(0 == pstrpad(&str, width, ' '));
    pstrfree(&str);

    CHECK(0 == pstrdup(&str, src, NULL));
    CHECK(0 == pstrcasefold(&str));
    CHECK(pstrcaseequal(&str, src));
    CHECK(0 == pstrtoupper(&str));
    CHECK(0 == pstrtolower(&str));
    CHECK(0 == pstrcapitalize(&str));
    pstrfree(&str);
#endif
}

static void fuzz_transform(const pstring_t *src, int count) {
    pstring_t str = { 0 };

    CHECK(0 == pstrdup(&str, src, NULL));
    CHECK(pstrindent(&str, 0, 4) >= 0);
    CHECK(0 == pstrindent(&str, count + 1, 4));
    CHECK(0 == pstrdedent(&str, count + 1, 4));
    CHECK(0 == pstrstrip(&str, NULL));
    pstrfree(&str);
}

static int sign(int value) { return (value > 0) - (value < 0); }

/* Natural order is a total order that agrees with equality. */
static void fuzz_natural(const pstring_t *src) {
    size_t half = pstrlen(src) / 2;
    pstring_t a, b;
    pstrslice(&a, src, 0, half);
    pstrslice(&b, src, half, pstrlen(src));

    CHECK(sign(pstrnatcmp(&a, &b)) == -sign(pstrnatcmp(&b, &a)));
    CHECK((pstrnatcmp(&a, &b) == 0) == pstrequal(&a, &b));
    CHECK(sign(pstrnatcasecmp(&a, &b)) == -sign(pstrnatcasecmp(&b, &a)));
    CHECK((pstrnatcasecmp(&a, &b) == 0) == pstrequal(&a, &b));
    CHECK(pstrnatcmp(&a, &a) == 0);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size == 0)
        return 0;

    pstring_t src = fuzz_input(data + 1, size - 1);
    fuzz_search(&src);
    fuzz_numbers(&src);
    fuzz_unicode(&src, data[0] % 32);
    fuzz_transform(&src, data[0] % 8);
    fuzz_natural(&src);
    return 0;
}
