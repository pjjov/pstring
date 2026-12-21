/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include <cpolyfill/assert.h>
#include <cpolyfill/test.h>

#include <pstring/pstring.h>

#include <cpolyfill/unicode.h>

#include <stdint.h>
#include <string.h>

#ifndef PSTRING_NO_UNICODE_TABLES
    #include <ctype.h>

    #include "normal_data.h"
    #include "unicode_data.h"
#endif

#define FFFD "\xEF\xBF\xBD"

/* Invalid UTF-8 and the number of codepoints it's replaced with. */
static const struct {
    const char *src;
    const char *fixed;
    size_t count;
} g_invalid[] = {
    { "\xFF", FFFD, 1 },
    { "\x80\x80", FFFD FFFD, 2 },
    { "a\xC3", "a" FFFD, 2 },
    { "\xC3(", FFFD "(", 2 },
    { "\xC0\xAF", FFFD FFFD, 2 },             /* overlong */
    { "\xE0\x80\xAF", FFFD FFFD FFFD, 3 },    /* overlong */
    { "\xED\xA0\x80", FFFD FFFD FFFD, 3 },    /* surrogate */
    { "\xE2\x82", FFFD, 1 },                  /* truncated */
    { "\xE2\x82z", FFFD "z", 2 },             /* truncated */
    { "\xF0\x9F\x98", FFFD, 1 },              /* truncated */
    { "\xF0\x9F\x98\xF0\x9F", FFFD FFFD, 2 }, /* truncated */
    { "\xF4\x90\x80\x80", FFFD FFFD FFFD FFFD, 4 },
    { "\xC5\xBE\xFF\xC5\xBE", "\xC5\xBE" FFFD "\xC5\xBE", 3 },
};

#define INVALID_COUNT (sizeof(g_invalid) / sizeof(g_invalid[0]))

/* Checks `str` in chunks of `size` bytes. */
static int valid_in_chunks(const char *str, size_t length, size_t size) {
    pstrutf8_t state = { 0 };
    for (size_t i = 0; i < length; i += size) {
        size_t left = length - i;
        if (!pstrutf8_feedb(&state, &str[i], left < size ? left : size)) {
            PF_ASSERT_ALWAYS(!pstrutf8_done(&state));
            return 0;
        }
    }
    return pstrutf8_done(&state);
}

int test_unicode_feed(int seed, int rep) {
    static const char
        text[] = "abc ž € \U0001F600 a\0b\xED\x9F\xBF\xF4\x8F\xBF\xBF";

    for (size_t size = 1; size <= sizeof(text); size++) {
        PF_ASSERT_ALWAYS(valid_in_chunks(text, sizeof(text) - 1, size));
        for (size_t i = 0; i < INVALID_COUNT; i++) {
            const char *src = g_invalid[i].src;
            PF_ASSERT_ALWAYS(!valid_in_chunks(src, strlen(src), size));
        }
    }

    /* the same as `pstrisutf8` for all sequences of two bytes, and for a third
       one from each class of bytes */
    static const char third[] = "a\x80\x90\xA0\xBF\xC3\xFF";
    for (int i = 0; i < 0x10000; i++) {
        char bytes[3] = { (char)(i >> 8), (char)i, 0 };
        for (size_t j = 0; j < sizeof(third); j++) {
            pstring_t str;
            bytes[2] = third[j];
            for (size_t length = 2; length <= 3; length++) {
                PF_ASSERT_ALWAYS_EQ(pstrwrapb(&str, bytes, length, length), 0);
                int valid = pstrisutf8(&str);
                PF_ASSERT_ALWAYS_EQ(valid_in_chunks(bytes, length, 1), valid);
                PF_ASSERT_ALWAYS_EQ(valid_in_chunks(bytes, length, 2), valid);
            }
        }
    }

    /* invalid bytes are refused before their character is complete */
    pstrutf8_t state = { 0 };
    PF_ASSERT_ALWAYS(pstrutf8_done(&state));
    PF_ASSERT_ALWAYS(pstrutf8_feed(&state, PSTR("a\xED")));
    PF_ASSERT_ALWAYS(!pstrutf8_done(&state));
    PF_ASSERT_ALWAYS(pstrutf8_feedb(&state, NULL, 0));
    PF_ASSERT_ALWAYS(!pstrutf8_done(&state));
    PF_ASSERT_ALWAYS(!pstrutf8_feed(&state, PSTR("\xA0")));

    /* and nothing is valid after them */
    PF_ASSERT_ALWAYS(!pstrutf8_feed(&state, PSTR("a")));
    PF_ASSERT_ALWAYS(!pstrutf8_feed(&state, PSTR("")));
    PF_ASSERT_ALWAYS(!pstrutf8_done(&state));

    PF_ASSERT_ALWAYS(!pstrutf8_feed(NULL, PSTR("a")));
    PF_ASSERT_ALWAYS(!pstrutf8_feed(&(pstrutf8_t) { 0 }, NULL));
    PF_ASSERT_ALWAYS(!pstrutf8_feedb(&(pstrutf8_t) { 0 }, NULL, 1));
    PF_ASSERT_ALWAYS(!pstrutf8_done(NULL));
    return 0;
}

int test_unicode_validate(int seed, int rep) {
    PF_ASSERT_ALWAYS(pstrisutf8(PSTR("")));
    PF_ASSERT_ALWAYS(pstrisutf8(PSTR("abc ž € \U0001F600")));
    PF_ASSERT_ALWAYS(pstrisutf8(PSTR("a\0b")));
    PF_ASSERT_ALWAYS(!pstrisutf8(NULL));

    for (size_t i = 0; i < INVALID_COUNT; i++) {
        pstring_t str = { 0 };
        PF_ASSERT_ALWAYS_EQ(pstrcats(&str, g_invalid[i].src, 0), 0);
        PF_ASSERT_ALWAYS(!pstrisutf8(&str));
        PF_ASSERT_ALWAYS(pstrcount(&str) == g_invalid[i].count);
        PF_ASSERT_ALWAYS_EQ(pstrfixutf8(&str), PSTRING_OK);
        PF_ASSERT_ALWAYS_STR_EQ(pstrbuf(&str), g_invalid[i].fixed);
        PF_ASSERT_ALWAYS(pstrisutf8(&str));
        PF_ASSERT_ALWAYS(pstrcount(&str) == g_invalid[i].count);
        pstrfree(&str);
    }

    /* growing out of the SSO buffer */
    pstring_t str = { 0 };
    for (int i = 0; i < 20; i++)
        PF_ASSERT_ALWAYS_EQ(pstrcatc(&str, '\xFF'), 0);
    PF_ASSERT_ALWAYS_EQ(pstrfixutf8(&str), PSTRING_OK);
    PF_ASSERT_ALWAYS(pstrlen(&str) == 60);
    PF_ASSERT_ALWAYS(pstrsuffix(&str, FFFD, 0));
    pstrfree(&str);

    /* slices are limited to their capacity */
    char buffer[8] = "\xFFz_____";
    pstring_t slice;
    PF_ASSERT_ALWAYS_EQ(pstrwrapb(&slice, buffer, 2, 3), 0);
    PF_ASSERT_ALWAYS_EQ(pstrfixutf8(&slice), PSTRING_ENOMEM);
    PF_ASSERT_ALWAYS_STR_EQ(buffer, "\xFFz_____");
    PF_ASSERT_ALWAYS_EQ(pstrwrapb(&slice, buffer, 2, 4), 0);
    PF_ASSERT_ALWAYS_EQ(pstrfixutf8(&slice), PSTRING_OK);
    PF_ASSERT_ALWAYS_STR_EQ(buffer, FFFD "z___");
    PF_ASSERT_ALWAYS(pstrlen(&slice) == 4);

    PF_ASSERT_ALWAYS_EQ(pstrfixutf8(NULL), PSTRING_EINVAL);
    return 0;
}

int test_unicode_count(int seed, int rep) {
    PF_ASSERT_ALWAYS(pstrcount(PSTR("")) == 0);
    PF_ASSERT_ALWAYS(pstrcount(NULL) == 0);
    PF_ASSERT_ALWAYS(pstrcount(PSTR("a\0b")) == 3);
    PF_ASSERT_ALWAYS(pstrcount(PSTR("ž€\U0001F600")) == 3);
    PF_ASSERT_ALWAYS(
        pstrcount(PSTR("ž0123456789012345678901234567890123456789ž0")) == 43
    );
    return 0;
}

int test_unicode_truncate(int seed, int rep) {
    const char text[] = "až€\U0001F600"; /* 1 + 2 + 3 + 4 bytes */
    const size_t expected[] = { 0, 1, 1, 3, 3, 3, 6, 6, 6, 6, 10, 10 };
    pstring_t str;

    for (size_t max = 0; max < 12; max++) {
        PF_ASSERT_ALWAYS_EQ(pstrwrap(&str, (char *)text, 0, 0), 0);
        PF_ASSERT_ALWAYS_EQ(pstrtruncate(&str, max), PSTRING_OK);
        PF_ASSERT_ALWAYS(pstrlen(&str) == expected[max]);
    }

    /* invalid bytes can be separated */
    str = PSTRWRAP("\x80\x80\x80\x80\x80");
    PF_ASSERT_ALWAYS_EQ(pstrtruncate(&str, 4), PSTRING_OK);
    PF_ASSERT_ALWAYS(pstrlen(&str) == 4);
    str = PSTRWRAP("\xE2\x82");
    PF_ASSERT_ALWAYS_EQ(pstrtruncate(&str, 1), PSTRING_OK);
    PF_ASSERT_ALWAYS(pstrlen(&str) == 1);

    pstring_t owned = { 0 };
    PF_ASSERT_ALWAYS_EQ(pstrcats(&owned, text, 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrtruncate(&owned, 5), PSTRING_OK);
    PF_ASSERT_ALWAYS_STR_EQ(pstrbuf(&owned), "až");
    pstrfree(&owned);

    PF_ASSERT_ALWAYS_EQ(pstrtruncate(NULL, 1), PSTRING_EINVAL);
    return 0;
}

int test_unicode_codes(int seed, int rep) {
    const uint32_t expected[] = { 'a', 0x17E, 0xFFFD, 0x1F600, 0 };
    const size_t sizes[] = { 1, 2, 1, 4, 1 };
    pstring_t str = PSTRWRAP("až\xFF\U0001F600\0");
    pstring_t chr = { 0 };
    uint32_t code;
    size_t at = 0;

    for (int i = 0; i < 5; i++) {
        PF_ASSERT_ALWAYS_EQ(pstrnextcode(&chr, &str, &code), PSTRING_OK);
        PF_ASSERT_ALWAYS(code == expected[i]);
        PF_ASSERT_ALWAYS(pstrbuf(&chr) == pstrbuf(&str) + at);
        PF_ASSERT_ALWAYS(pstrlen(&chr) == sizes[i]);
        at += sizes[i];
    }

    /* the end is reported repeatedly */
    PF_ASSERT_ALWAYS_EQ(pstrnextcode(&chr, &str, &code), PSTRING_ENOENT);
    PF_ASSERT_ALWAYS_EQ(pstrnextcode(&chr, &str, &code), PSTRING_ENOENT);
    PF_ASSERT_ALWAYS(pstrend(&chr) == pstrend(&str));

    /* starting from a slice, without the codepoint */
    PF_ASSERT_ALWAYS_EQ(pstrslice(&chr, &str, 0, 1), 0);
    PF_ASSERT_ALWAYS_EQ(pstrnextcode(&chr, &str, NULL), PSTRING_OK);
    PF_ASSERT_ALWAYS(pstrequals(&chr, "ž", 0));

    /* a string inside of its own structure */
    pstring_t sso = { 0 };
    chr = (pstring_t) { 0 };
    PF_ASSERT_ALWAYS_EQ(pstrnextcode(&chr, &sso, &code), PSTRING_ENOENT);
    PF_ASSERT_ALWAYS_EQ(pstrcats(&sso, "žа", 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrnextcode(&chr, &sso, &code), PSTRING_OK);
    PF_ASSERT_ALWAYS_EQ(pstrnextcode(&chr, &sso, &code), PSTRING_OK);
    PF_ASSERT_ALWAYS(code == 0x430);
    PF_ASSERT_ALWAYS_EQ(pstrnextcode(&chr, &sso, &code), PSTRING_ENOENT);

    /* slices of other strings are rejected */
    PF_ASSERT_ALWAYS_EQ(pstrnextcode(&chr, &str, &code), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrnextcode(NULL, &str, &code), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrnextcode(&chr, NULL, &code), PSTRING_EINVAL);
    return 0;
}

/* Checks that `pstrprevcode` finds the codepoints of `pstrnextcode`. */
static void check_prev_codes(const pstring_t *str) {
    pstring_t next = { 0 }, prev = { 0 };
    uint32_t codes[64], code;
    size_t count = 0;

    while (pstrnextcode(&next, str, &codes[count]) == PSTRING_OK)
        PF_ASSERT_ALWAYS(++count < 64);

    while (pstrprevcode(&prev, str, &code) == PSTRING_OK) {
        PF_ASSERT_ALWAYS(count > 0);
        PF_ASSERT_ALWAYS(code == codes[--count]);
    }
    PF_ASSERT_ALWAYS(count == 0);
    PF_ASSERT_ALWAYS(pstrlen(str) == 0 || pstrbuf(&prev) == pstrbuf(str));
}

int test_unicode_prevcodes(int seed, int rep) {
    const uint32_t expected[] = { 0, 0x1F600, 0xFFFD, 0x17E, 'a' };
    const size_t sizes[] = { 1, 4, 1, 2, 1 };
    pstring_t str = PSTRWRAP("až\xFF\U0001F600\0");
    pstring_t chr = { 0 };
    uint32_t code;
    size_t at = pstrlen(&str);

    for (int i = 0; i < 5; i++) {
        PF_ASSERT_ALWAYS_EQ(pstrprevcode(&chr, &str, &code), PSTRING_OK);
        PF_ASSERT_ALWAYS(code == expected[i]);
        at -= sizes[i];
        PF_ASSERT_ALWAYS(pstrbuf(&chr) == pstrbuf(&str) + at);
        PF_ASSERT_ALWAYS(pstrlen(&chr) == sizes[i]);
    }

    /* the start is reported repeatedly */
    PF_ASSERT_ALWAYS_EQ(pstrprevcode(&chr, &str, &code), PSTRING_ENOENT);
    PF_ASSERT_ALWAYS_EQ(pstrprevcode(&chr, &str, &code), PSTRING_ENOENT);
    PF_ASSERT_ALWAYS(pstrbuf(&chr) == pstrbuf(&str));

    /* starting from a slice, without the codepoint */
    PF_ASSERT_ALWAYS_EQ(pstrslice(&chr, &str, 3, 4), 0);
    PF_ASSERT_ALWAYS_EQ(pstrprevcode(&chr, &str, NULL), PSTRING_OK);
    PF_ASSERT_ALWAYS(pstrequals(&chr, "ž", 0));

    /* invalid bytes are split as when reading forward */
    for (size_t i = 0; i < INVALID_COUNT; i++) {
        size_t length = strlen(g_invalid[i].src);
        pstring_t src;
        pstrwrapb(&src, (char *)g_invalid[i].src, length, length);
        check_prev_codes(&src);
    }
    check_prev_codes(PSTR("\x80\x80\x80\x80\x80z\xC5\xBE\x80\xE2\x82\xAC"));
    check_prev_codes(PSTR("\xF0\x9F\x98\x80\x80\xF0\x9F\x98"));
    check_prev_codes(PSTR(""));

    /* a string inside of its own structure */
    pstring_t sso = { 0 };
    chr = (pstring_t) { 0 };
    PF_ASSERT_ALWAYS_EQ(pstrprevcode(&chr, &sso, &code), PSTRING_ENOENT);
    PF_ASSERT_ALWAYS_EQ(pstrcats(&sso, "žа", 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrprevcode(&chr, &sso, &code), PSTRING_OK);
    PF_ASSERT_ALWAYS(code == 0x430);
    PF_ASSERT_ALWAYS_EQ(pstrprevcode(&chr, &sso, &code), PSTRING_OK);
    PF_ASSERT_ALWAYS(code == 0x17E);
    PF_ASSERT_ALWAYS_EQ(pstrprevcode(&chr, &sso, &code), PSTRING_ENOENT);

    /* slices of other strings are rejected */
    PF_ASSERT_ALWAYS_EQ(pstrprevcode(&chr, &str, &code), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrprevcode(NULL, &str, &code), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrprevcode(&chr, NULL, &code), PSTRING_EINVAL);
    return 0;
}

#ifndef PSTRING_NO_UNICODE_TABLES

/* Joins the clusters of `str`, adding a '|' after each one. */
static void split_clusters(pstring_t *out, const pstring_t *str) {
    pstring_t chr = { 0 };
    int res;

    pstrclear(out);
    while ((res = pstrnextgrapheme(&chr, str)) == PSTRING_OK) {
        PF_ASSERT_ALWAYS(pstrlen(&chr) > 0);
        PF_ASSERT_ALWAYS_EQ(pstrcat(out, &chr), 0);
        PF_ASSERT_ALWAYS_EQ(pstrcatc(out, '|'), 0);
    }
    PF_ASSERT_ALWAYS_EQ(res, PSTRING_ENOENT);
}

int test_unicode_graphemes(int seed, int rep) {
    pstring_t str = { 0 }, out = { 0 };

    for (size_t i = 0; i < sizeof(g_clusters) / sizeof(g_clusters[0]); i++) {
        pstrclear(&str);
        for (const char *chr = g_clusters[i]; *chr; chr++)
            if (*chr != '|')
                PF_ASSERT_ALWAYS_EQ(pstrcatc(&str, *chr), 0);

        split_clusters(&out, &str);
        PF_ASSERT_ALWAYS_STR_EQ(pstrbuf(&out), g_clusters[i]);
    }

    split_clusters(&out, PSTR(""));
    PF_ASSERT_ALWAYS(pstrlen(&out) == 0);
    split_clusters(
        &out,
        PSTR(
            "a\xFF\xFF\u0301"
            "b"
        )
    );
    PF_ASSERT_ALWAYS(pstrequals(&out, "a|\xFF|\xFF\u0301|b|", 0));

    PF_ASSERT_ALWAYS_EQ(pstrnextgrapheme(NULL, &str), PSTRING_EINVAL);
    pstrfree(&str);
    pstrfree(&out);
    return 0;
}

/* Joins the clusters of `str` like `split_clusters`, reading backwards. */
static void split_clusters_back(pstring_t *out, const pstring_t *str) {
    pstring_t chr = { 0 }, tmp = { 0 };
    int res;

    pstrclear(out);
    while ((res = pstrprevgrapheme(&chr, str)) == PSTRING_OK) {
        PF_ASSERT_ALWAYS(pstrlen(&chr) > 0);
        PF_ASSERT_ALWAYS_EQ(pstrcpy(&tmp, &chr), 0);
        PF_ASSERT_ALWAYS_EQ(pstrcatc(&tmp, '|'), 0);
        PF_ASSERT_ALWAYS_EQ(pstrcat(&tmp, out), 0);
        PF_ASSERT_ALWAYS_EQ(pstrcpy(out, &tmp), 0);
    }
    PF_ASSERT_ALWAYS_EQ(res, PSTRING_ENOENT);
    pstrfree(&tmp);
}

/* Pieces of text for the rules that look past two codepoints, and for
   invalid UTF-8. */
static const char *const g_pieces[] = {
    "a",      "\u0301", "\u200D", "\U0001F600", "\U0001F1E6", "\U0001F1FA",
    "\u0915", "\u094D", "\u093C", "\u0924",     "\r",         "\n",
    "\u0600", "\u1100", "\u1161", "\u11A8",     "\uAC00",     "\U0001F3FB",
    "\uFE0F", "\xFF",   "\x80",   "\xE2\x82",   "\xF0\x9F",   "\u0903",
};

int test_unicode_prevgraphemes(int seed, int rep) {
    pstring_t str = { 0 }, forward = { 0 }, backward = { 0 };

    for (size_t i = 0; i < sizeof(g_clusters) / sizeof(g_clusters[0]); i++) {
        pstrclear(&str);
        for (const char *chr = g_clusters[i]; *chr; chr++)
            if (*chr != '|')
                PF_ASSERT_ALWAYS_EQ(pstrcatc(&str, *chr), 0);

        split_clusters_back(&backward, &str);
        PF_ASSERT_ALWAYS_STR_EQ(pstrbuf(&backward), g_clusters[i]);
    }

    /* random text, from a fixed sequence */
    uint32_t state = 12345;
    size_t count = sizeof(g_pieces) / sizeof(g_pieces[0]);
    for (int i = 0; i < 20000; i++) {
        pstrclear(&str);
        for (int length = i % 12; length > 0; length--) {
            state = state * 1103515245u + 12345u;
            PF_ASSERT_ALWAYS_EQ(
                pstrcats(&str, g_pieces[(state >> 16) % count], 0), 0
            );
        }

        split_clusters(&forward, &str);
        split_clusters_back(&backward, &str);
        PF_ASSERT_ALWAYS(pstrequal(&forward, &backward));
    }

    /* starting from a slice that starts between two clusters */
    pstring_t chr;
    pstring_t text = PSTRWRAP("e\u0301\U0001F1E6\U0001F1FA\U0001F1E6x");
    PF_ASSERT_ALWAYS_EQ(pstrslice(&chr, &text, 15, 16), 0);
    PF_ASSERT_ALWAYS_EQ(pstrprevgrapheme(&chr, &text), PSTRING_OK);
    PF_ASSERT_ALWAYS(pstrequals(&chr, "\U0001F1E6", 0));
    PF_ASSERT_ALWAYS_EQ(pstrprevgrapheme(&chr, &text), PSTRING_OK);
    PF_ASSERT_ALWAYS(pstrequals(&chr, "\U0001F1E6\U0001F1FA", 0));
    PF_ASSERT_ALWAYS_EQ(pstrprevgrapheme(&chr, &text), PSTRING_OK);
    PF_ASSERT_ALWAYS(pstrequals(&chr, "e\u0301", 0));
    PF_ASSERT_ALWAYS_EQ(pstrprevgrapheme(&chr, &text), PSTRING_ENOENT);

    PF_ASSERT_ALWAYS_EQ(pstrprevgrapheme(NULL, &str), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrprevgrapheme(&chr, NULL), PSTRING_EINVAL);
    pstrfree(&str);
    pstrfree(&forward);
    pstrfree(&backward);
    return 0;
}

int test_unicode_width(int seed, int rep) {
    static const struct {
        const char *str;
        size_t width;
    } cases[] = {
        { "", 0 },
        { "abc", 3 },
        { "a\tb\r\n\x7F", 2 },
        { "0123456789012345678901234567890123456789\n", 40 },
        { "žљ", 2 },
        { "e\u0301", 1 },
        { "日本", 4 },
        { "\uFF76\uFF9E", 2 },       /* halfwidth katakana */
        { "\u1112\u1161\u11AB", 2 }, /* decomposed Hangul */
        { "กำ", 2 },                 /* Thai */
        { "a\u200Bb", 2 },
        { "a\u3164b", 2 }, /* Hangul filler */
        { "\xFF", 1 },
        /* emoji */
        { "\U0001F600", 2 },
        { "\U0001F44D\U0001F3FD", 2 }, /* with a skin tone */
        { "☝", 1 },
        { "☝\U0001F3FD", 2 },
        { "❤", 1 },
        { "❤\uFE0F", 2 },
        { "❤\uFE0F\u200D\U0001F525", 2 },
        { "❤\u200D\U0001F525", 2 },
        { "\U0001F468\u200D\U0001F469\u200D\U0001F467", 2 },
        { "\U0001F469\u200D❤\uFE0F\u200D\U0001F468", 2 },
        { "\U0001F1F7\U0001F1F8", 2 }, /* flag */
        { "1\uFE0F\u20E3", 2 },        /* keycap */
        { "x1\uFE0F\u20E3y", 4 },
        { "a\uFE0F", 1 },     /* not an emoji */
        { "a\U0001F3FD", 3 }, /* a separate skin tone */
    };

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        pstring_t str = { 0 };
        PF_ASSERT_ALWAYS_EQ(pstrcats(&str, cases[i].str, 0), 0);
        PF_ASSERT_ALWAYS_EQ((int)pstrwidth(&str), (int)cases[i].width);
        pstrfree(&str);
    }

    PF_ASSERT_ALWAYS(pstrwidth(NULL) == 0);
    return 0;
}

typedef int(pad_fn)(pstring_t *str, size_t width, char chr);

static void check_pad(
    pad_fn *fn, const char *src, size_t width, const char *expected
) {
    pstring_t str = { 0 };
    PF_ASSERT_ALWAYS_EQ(pstrcats(&str, src, 0), 0);
    PF_ASSERT_ALWAYS_EQ(fn(&str, width, '.'), PSTRING_OK);
    PF_ASSERT_ALWAYS_STR_EQ(pstrbuf(&str), expected);
    pstrfree(&str);
}

int test_unicode_pad(int seed, int rep) {
    check_pad(pstrlpad, "ž", 4, "...ž");
    check_pad(pstrrpad, "ž", 4, "ž...");
    check_pad(pstrpad, "ž", 4, ".ž..");
    check_pad(pstrpad, "ž", 5, "..ž..");
    check_pad(pstrrpad, "日本", 5, "日本.");
    check_pad(pstrrpad, "日本", 4, "日本");
    check_pad(pstrrpad, "日本", 1, "日本");
    check_pad(pstrpad, "", 3, "...");
    check_pad(
        pstrlpad,
        "a",
        50,
        "................................................."
        "a"
    );

    char buffer[8] = "ab_____";
    pstring_t slice;
    PF_ASSERT_ALWAYS_EQ(pstrwrapb(&slice, buffer, 2, 4), 0);
    PF_ASSERT_ALWAYS_EQ(pstrpad(&slice, 5, ' '), PSTRING_ENOMEM);
    PF_ASSERT_ALWAYS_EQ(pstrpad(&slice, SIZE_MAX, ' '), PSTRING_ENOMEM);
    PF_ASSERT_ALWAYS_STR_EQ(buffer, "ab_____");
    PF_ASSERT_ALWAYS_EQ(pstrpad(&slice, 4, ' '), PSTRING_OK);
    PF_ASSERT_ALWAYS_STR_EQ(buffer, " ab ___");

    pstring_t str = { 0 };
    PF_ASSERT_ALWAYS_EQ(pstrlpad(&str, SIZE_MAX, ' '), PSTRING_ENOMEM);
    PF_ASSERT_ALWAYS_EQ(pstrlpad(&str, 3, '\n'), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrlpad(&str, 3, '\xC5'), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrlpad(NULL, 3, ' '), PSTRING_EINVAL);
    return 0;
}

int test_unicode_classes(int seed, int rep) {
    for (int c = 0; c < 128; c++) {
        uint32_t code = (uint32_t)c;
        PF_ASSERT_ALWAYS_EQ(pstrcode_isalpha(code), isalpha(c) != 0);
        PF_ASSERT_ALWAYS_EQ(pstrcode_isdigit(code), isdigit(c) != 0);
        PF_ASSERT_ALWAYS_EQ(pstrcode_isalnum(code), isalnum(c) != 0);
        PF_ASSERT_ALWAYS_EQ(pstrcode_isspace(code), isspace(c) != 0);
        PF_ASSERT_ALWAYS_EQ(pstrcode_ispunct(code), ispunct(c) != 0);
        PF_ASSERT_ALWAYS_EQ(pstrcode_width(code), isprint(c) != 0);
    }

    PF_ASSERT_ALWAYS(pstrcode_isalpha(0x459));   /* љ */
    PF_ASSERT_ALWAYS(pstrcode_isalpha(0x65E5));  /* 日 */
    PF_ASSERT_ALWAYS(pstrcode_isdigit(0x663));   /* Arabic three */
    PF_ASSERT_ALWAYS(!pstrcode_isdigit(0xB2));   /* superscript two */
    PF_ASSERT_ALWAYS(pstrcode_isspace(0xA0));    /* no-break space */
    PF_ASSERT_ALWAYS(pstrcode_isspace(0x3000));  /* ideographic space */
    PF_ASSERT_ALWAYS(!pstrcode_isspace(0x200B)); /* zero width space */
    PF_ASSERT_ALWAYS(pstrcode_ispunct(0x201E));  /* „ */
    PF_ASSERT_ALWAYS(pstrcode_ispunct(0x20AC));  /* € */

    /* compared with a hash of the Unicode data, from tools/unicode.py */
    uint64_t hash = 0xCBF29CE484222325ull;
    for (uint32_t code = 0; code <= 0x10FFFF; code++) {
        if (code >= 0xD800 && code <= 0xDFFF)
            continue;

        int value = pstrcode_width(code) | pstrcode_isalpha(code) << 2
            | pstrcode_isdigit(code) << 3 | pstrcode_isspace(code) << 4
            | pstrcode_ispunct(code) << 5;
        hash = (hash ^ (uint64_t)value) * 0x100000001B3ull;
    }
    PF_ASSERT_ALWAYS(hash == UNICODE_HASH);

    PF_ASSERT_ALWAYS(!pstrcode_isalnum(UINT32_MAX));
    PF_ASSERT_ALWAYS(!pstrcode_ispunct(0x110000));
    return 0;
}

#endif /* PSTRING_NO_UNICODE_TABLES */

#ifndef PSTRING_NO_UNICODE_TABLES

/* Checks that `src` is `expected` in the normalization form `form`. */
static void check_normal(const char *src, const char *expected, int form) {
    pstring_t str = { 0 };
    PF_ASSERT_ALWAYS_EQ(pstrcats(&str, src, 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrnormalize(&str, form), PSTRING_OK);
    PF_ASSERT_ALWAYS_STR_EQ(pstrbuf(&str), expected);
    PF_ASSERT_ALWAYS(pstrisnormalized(&str, form));
    PF_ASSERT_ALWAYS(
        pstrisnormalized(PSTR(""), form) && !pstrisnormalized(NULL, form)
    );

    pstring_t tmp = { 0 };
    PF_ASSERT_ALWAYS_EQ(pstrcats(&tmp, src, 0), 0);
    PF_ASSERT_ALWAYS_EQ(
        pstrisnormalized(&tmp, form), strcmp(src, expected) == 0
    );
    pstrfree(&tmp);
    pstrfree(&str);
}

int test_unicode_normalize(int seed, int rep) {
    for (size_t i = 0; i < sizeof(g_normal) / sizeof(g_normal[0]); i++) {
        const char *forms[] = { g_normal[i].source,
                                g_normal[i].nfc,
                                g_normal[i].nfd };
        for (int j = 0; j < 3; j++) {
            check_normal(forms[j], g_normal[i].nfc, PSTR_NFC);
            check_normal(forms[j], g_normal[i].nfd, PSTR_NFD);
        }
    }

    /* compared with a hash of NormalizationTest.txt, from tools/normal.py */
    uint64_t hash = 0xCBF29CE484222325ull;
    pstring_t str = { 0 };
    for (uint32_t code = 0; code <= 0x10FFFF; code++) {
        if (code >= 0xD800 && code <= 0xDFFF)
            continue;

        for (int form = PSTR_NFC; form <= PSTR_NFD; form++) {
            char buffer[4];
            pstrclear(&str);
            PF_ASSERT_ALWAYS_EQ(
                pstrcatb(&str, buffer, (size_t)pf_utf8_encode(code, buffer)), 0
            );
            PF_ASSERT_ALWAYS_EQ(pstrnormalize(&str, form), PSTRING_OK);

            for (size_t i = 0; i <= pstrlen(&str); i++) {
                unsigned char byte = i < pstrlen(&str)
                    ? (unsigned char)pstrbuf(&str)[i]
                    : 0xFF;
                hash = (hash ^ byte) * 0x100000001B3ull;
            }
        }
    }
    PF_ASSERT_ALWAYS(hash == NORMAL_HASH);

    /* Hangul syllables and their jamo */
    check_normal("\u1100\u1161\u11A8\u1100\u1161", "\uAC01\uAC00", PSTR_NFC);
    check_normal("\uAC01\uAC00", "\u1100\u1161\u11A8\u1100\u1161", PSTR_NFD);
    check_normal("\uAC00\u11A8", "\uAC01", PSTR_NFC);
    check_normal("\uAC01\u0301", "\uAC01\u0301", PSTR_NFC);

    /* invalid bytes are kept, and keep characters apart */
    check_normal("e\xFF\u0301", "e\xFF\u0301", PSTR_NFC);
    check_normal(
        "\xFF"
        "e\u0301\xE2\x82",
        "\xFF\u00E9\xE2\x82",
        PSTR_NFC
    );
    check_normal(
        "\xFF\u00E9\xE2\x82",
        "\xFF"
        "e\u0301\xE2\x82",
        PSTR_NFD
    );

    /* marks are sorted by combining class, more than fit on the stack */
    pstring_t marks = { 0 }, nfd = { 0 }, nfc = { 0 };
    PF_ASSERT_ALWAYS_EQ(pstrcats(&marks, "a", 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrcats(&nfd, "a", 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrcats(&nfc, "\u00E1", 0), 0);
    for (int i = 0; i < 40; i++) {
        /* classes 220 and 230 */
        PF_ASSERT_ALWAYS_EQ(pstrcats(&marks, "\u0316\u0301", 0), 0);
        PF_ASSERT_ALWAYS_EQ(pstrcats(&nfd, "\u0316", 0), 0);
        PF_ASSERT_ALWAYS_EQ(pstrcats(&nfc, "\u0316", 0), 0);
    }
    for (int i = 0; i < 40; i++)
        PF_ASSERT_ALWAYS_EQ(pstrcats(&nfd, "\u0301", 0), 0);
    /* only the first acute accent is composed, the others are blocked */
    for (int i = 1; i < 40; i++)
        PF_ASSERT_ALWAYS_EQ(pstrcats(&nfc, "\u0301", 0), 0);

    PF_ASSERT_ALWAYS(!pstrisnormalized(&marks, PSTR_NFD));
    PF_ASSERT_ALWAYS(!pstrisnormalized(&marks, PSTR_NFC));
    PF_ASSERT_ALWAYS_EQ(pstrnormalize(&marks, PSTR_NFD), PSTRING_OK);
    PF_ASSERT_ALWAYS(pstrequal(&marks, &nfd));
    PF_ASSERT_ALWAYS(pstrisnormalized(&marks, PSTR_NFD));
    PF_ASSERT_ALWAYS_EQ(pstrnormalize(&marks, PSTR_NFC), PSTRING_OK);
    PF_ASSERT_ALWAYS(pstrequal(&marks, &nfc));
    PF_ASSERT_ALWAYS(pstrisnormalized(&marks, PSTR_NFC));
    pstrfree(&marks);
    pstrfree(&nfd);
    pstrfree(&nfc);

    /* a slice is changed in place, if the result fits */
    char buffer[4] = "A\u030A";
    pstring_t slice;
    PF_ASSERT_ALWAYS_EQ(pstrwrapb(&slice, buffer, 3, 4), 0);
    PF_ASSERT_ALWAYS_EQ(pstrnormalize(&slice, PSTR_NFC), PSTRING_OK);
    PF_ASSERT_ALWAYS(pstrequals(&slice, "\u00C5", 0));
    PF_ASSERT_ALWAYS(pstrbuf(&slice) == buffer);
    PF_ASSERT_ALWAYS_EQ(pstrnormalize(&slice, PSTR_NFD), PSTRING_OK);
    PF_ASSERT_ALWAYS(pstrequals(&slice, "A\u030A", 0));

    /* U+1E69 has two marks, which take five bytes */
    memcpy(buffer, "\u1E69", 3);
    PF_ASSERT_ALWAYS_EQ(pstrwrapb(&slice, buffer, 3, 4), 0);
    PF_ASSERT_ALWAYS_EQ(pstrnormalize(&slice, PSTR_NFD), PSTRING_ENOMEM);
    PF_ASSERT_ALWAYS(pstrequals(&slice, "\u1E69", 0));

    /* already normalized strings are not written to */
    PF_ASSERT_ALWAYS_EQ(pstrnormalize(PSTR("\u00E9 abc"), PSTR_NFC), 0);
    PF_ASSERT_ALWAYS_EQ(pstrnormalize(PSTR("e\u0301 abc"), PSTR_NFD), 0);
    PF_ASSERT_ALWAYS_EQ(pstrnormalize(PSTR("x\u0316\u0300"), PSTR_NFC), 0);

    PF_ASSERT_ALWAYS_EQ(pstrnormalize(NULL, PSTR_NFC), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrnormalize(&str, 2), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(!pstrisnormalized(&str, -1));
    pstrfree(&str);
    return 0;
}

int test_unicode_truncwidth(int seed, int rep) {
    static const struct {
        const char *text;
        size_t width;
        const char *suffix;
        const char *expected;
    } cases[] = {
        { "Hello, world!", 10, "…", "Hello, wo…" },
        { "Hello, world!", 13, "…", "Hello, world!" },
        { "Hello, world!", 5, NULL, "Hello" },
        { "Hello, world!", 5, "", "Hello" },
        { "Hello, world!", 3, "...", "..." },
        { "Hello, world!", 2, "...", "He" },
        { "Hello, world!", 0, "…", "" },
        { "日本語", 5, NULL, "日本" },
        { "日本語", 5, "…", "日本…" },
        { "日本語", 4, "…", "日…" },
        { "e\u0301e\u0301", 1, NULL, "e\u0301" },
        { "👨‍👩‍👧a", 2, NULL, "👨‍👩‍👧" },
        { "👨‍👩‍👧a", 1, NULL, "" },
        { "", 0, "…", "" },
    };

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        pstring_t str = { 0 };
        PF_ASSERT_ALWAYS_EQ(pstrnew(&str, cases[i].text, 0, NULL), 0);
        PF_ASSERT_ALWAYS_EQ(
            pstrtruncwidth(&str, cases[i].width, cases[i].suffix), 0
        );
        PF_ASSERT_ALWAYS_STR_EQ(pstrbuf(&str), cases[i].expected);
        pstrfree(&str);
    }

    /* slices */
    char buffer[] = "abcd";
    pstring_t slice;
    PF_ASSERT_ALWAYS_EQ(pstrwrap(&slice, buffer, 0, 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrtruncwidth(&slice, 3, "…"), PSTRING_ENOMEM);
    PF_ASSERT_ALWAYS(pstrequals(&slice, "abcd", 0));
    PF_ASSERT_ALWAYS_EQ(pstrtruncwidth(&slice, 2, "…"), 0);
    PF_ASSERT_ALWAYS(pstrequals(&slice, "a…", 0));
    PF_ASSERT_ALWAYS_EQ(pstrtruncwidth(NULL, 2, NULL), PSTRING_EINVAL);
    return 0;
}

int test_unicode_wordwrap(int seed, int rep) {
    static const struct {
        const char *text;
        size_t width;
        const char *expected;
    } cases[] = {
        { "", 5, "" },
        { "one two three", 7, "one two\nthree" },
        { "one two three", 6, "one\ntwo\nthree" },
        { "one two three", 1, "one\ntwo\nthree" },
        { "one two three", 80, "one two three" },
        { "one   two", 5, "one\ntwo" },
        { "one   two", 9, "one   two" },
        { "  one two", 5, "  one\ntwo" },
        { "a\n\nb c d", 3, "a\n\nb c\nd" },
        { "one two\nthree four", 7, "one two\nthree\nfour" },
        { "a incomprehensible b", 5, "a\nincomprehensible\nb" },
        { "one two  ", 7, "one two  " },
        { "日本 語", 5, "日本\n語" },
        { "日本 語", 7, "日本 語" },
        { "ž š č", 3, "ž š\nč" },
    };

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        pstring_t str = { 0 };
        PF_ASSERT_ALWAYS_EQ(pstrnew(&str, cases[i].text, 0, NULL), 0);
        PF_ASSERT_ALWAYS_EQ(pstrwordwrap(&str, cases[i].width), 0);
        PF_ASSERT_ALWAYS_STR_EQ(pstrbuf(&str), cases[i].expected);
        pstrfree(&str);
    }

    PF_ASSERT_ALWAYS_EQ(pstrwordwrap(NULL, 1), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrwordwrap(PSTR("a"), 0), PSTRING_EINVAL);
    return 0;
}

#endif

const pf_test_t suite_unicode[] = {
    { test_unicode_validate, "/pstring/unicode/validate" },
    { test_unicode_feed, "/pstring/unicode/feed" },
    { test_unicode_count, "/pstring/unicode/count" },
    { test_unicode_truncate, "/pstring/unicode/truncate" },
    { test_unicode_codes, "/pstring/unicode/codes" },
    { test_unicode_prevcodes, "/pstring/unicode/prevcodes" },
#ifndef PSTRING_NO_UNICODE_TABLES
    { test_unicode_graphemes, "/pstring/unicode/graphemes" },
    { test_unicode_prevgraphemes, "/pstring/unicode/prevgraphemes" },
    { test_unicode_width, "/pstring/unicode/width" },
    { test_unicode_pad, "/pstring/unicode/pad" },
    { test_unicode_classes, "/pstring/unicode/classes" },
    { test_unicode_normalize, "/pstring/unicode/normalize" },
    { test_unicode_truncwidth, "/pstring/unicode/truncwidth" },
    { test_unicode_wordwrap, "/pstring/unicode/wordwrap" },
#endif
    { 0 },
};
