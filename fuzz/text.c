/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

/* Functions for text, which have to accept invalid UTF-8. */

#include "fuzz.h"

#include <cpolyfill/io.h>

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

    /* checking in two chunks gives the same result */
    pstrutf8_t state = { 0 };
    size_t half = width < pstrlen(src) ? width : pstrlen(src);
    int valid = pstrutf8_feedb(&state, pstrbuf(src), half)
        && pstrutf8_feedb(&state, pstrbuf(src) + half, pstrlen(src) - half)
        && pstrutf8_done(&state);
    CHECK(valid == pstrisutf8(src));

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

/* Reading backwards finds the same codepoints and clusters. */
static void fuzz_iterate(const pstring_t *src) {
    pstring_t next = { 0 }, prev = { 0 };
    size_t count = 0;
    uint32_t code;

    while (pstrnextcode(&next, src, &code) == PSTRING_OK)
        count++;
    while (pstrprevcode(&prev, src, &code) == PSTRING_OK)
        count--;
    CHECK(count == 0);

#ifndef PSTRING_NO_UNICODE_TABLES
    next = (pstring_t) { 0 };
    prev = (pstring_t) { 0 };
    while (pstrnextgrapheme(&next, src) == PSTRING_OK)
        count++;
    while (pstrprevgrapheme(&prev, src) == PSTRING_OK) {
        /* reading forwards from its start finds the same cluster */
        size_t at = (size_t)(pstrbuf(&prev) - pstrbuf(src));
        pstring_t check;
        CHECK(0 == pstrslice(&check, src, at, at));
        CHECK(0 == pstrnextgrapheme(&check, src));
        CHECK(pstrbuf(&check) == pstrbuf(&prev));
        CHECK(pstrlen(&check) == pstrlen(&prev));
        count--;
    }
    CHECK(count == 0);
#endif
}

#ifndef PSTRING_NO_UNICODE_TABLES
/* Normalizes `src` to `form` and checks the result. */
static void normalize(pstring_t *out, const pstring_t *src, int form) {
    CHECK(0 == pstrdup(out, src, NULL));
    CHECK(0 == pstrnormalize(out, form));
    CHECK(pstrisnormalized(out, form));
    CHECK(pstrisnormalized(src, form) == pstrequal(out, src));
}

static void fuzz_normalize(const pstring_t *src) {
    pstring_t nfc = { 0 }, nfd = { 0 }, again = { 0 };

    normalize(&nfc, src, PSTR_NFC);
    normalize(&nfd, src, PSTR_NFD);
    CHECK(pstrcount(&nfd) >= pstrcount(&nfc));

    normalize(&again, &nfd, PSTR_NFC);
    CHECK(pstrequal(&again, &nfc));
    pstrfree(&again);
    normalize(&again, &nfc, PSTR_NFD);
    CHECK(pstrequal(&again, &nfd));

    pstrfree(&nfc);
    pstrfree(&nfd);
    pstrfree(&again);
}
#endif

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

/* The buffered reader returns the same lines as pstrgetline. */
static void fuzz_lines(pstring_t *src) {
    pf_stream_t one, many;
    pstrreader_t reader;
    pstring_t expected = { 0 }, line;

    CHECK(0 == pf_stream_pstring(&one, src));
    CHECK(0 == pf_stream_pstring(&many, src));
    CHECK(0 == pf_stream_seek(&one, 0, PSTR_SEEK_SET));
    CHECK(0 == pf_stream_seek(&many, 0, PSTR_SEEK_SET));
    CHECK(0 == pstrreader_init(&reader, &many, 0, NULL));

    int rc;
    while ((rc = pstrgetline(&expected, &one)) == PSTRING_OK) {
        CHECK(0 == pstrreader_getline(&reader, &line));
        CHECK(pstrequal(&line, &expected));
    }
    CHECK(rc == PSTRING_ENOENT);
    CHECK(PSTRING_ENOENT == pstrreader_getline(&reader, &line));

    pstrreader_free(&reader);
    pf_stream_close(&one);
    pf_stream_close(&many);
    pstrfree(&expected);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size == 0)
        return 0;

    pstring_t src = fuzz_input(data + 1, size - 1);
    fuzz_search(&src);
    fuzz_numbers(&src);
    fuzz_unicode(&src, data[0] % 32);
    fuzz_iterate(&src);
#ifndef PSTRING_NO_UNICODE_TABLES
    fuzz_normalize(&src);
#endif
    fuzz_transform(&src, data[0] % 8);
    fuzz_natural(&src);
    fuzz_lines(&src);
    return 0;
}
