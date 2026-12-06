/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include <cpolyfill/assert.h>
#include <cpolyfill/test.h>

#include <allocator.h>
#include <allocator_std.h>
#include <pstring/pstring.h>

#include <stdint.h>
#include <string.h>

#include "casing_hash.h"

typedef int(convert_fn)(pstring_t *str);

static void check(convert_fn *fn, const char *src, const char *expected) {
    pstring_t str = { 0 };
    PF_ASSERT_ALWAYS_EQ(pstrcatb(&str, src, strlen(src)), 0);
    PF_ASSERT_ALWAYS_EQ(fn(&str), PSTRING_OK);
    PF_ASSERT_ALWAYS_STR_EQ(pstrbuf(&str), expected);
    PF_ASSERT_ALWAYS(pstrlen(&str) == strlen(expected));
    pstrfree(&str);
}

int test_casing_lower(int seed, int rep) {
    check(pstrtolower, "", "");
    check(pstrtolower, "@AZ[`az{ 019", "@az[`az{ 019");
    check(pstrtolower, "ПРЕДРАГ Ђ Љ", "предраг ђ љ");
    check(pstrtolower, "ČĆŽŠĐ", "čćžšđ");
    check(pstrtolower, "İ", "i\xCC\x87");
    check(pstrtolower, "ẞ", "ß");
    check(pstrtolower, "\u212A", "k"); /* Kelvin sign, shrinks */
    check(pstrtolower, "\U00010400", "\U00010428");
    check(pstrtolower, "Ǆ ǅ ǆ", "ǆ ǆ ǆ");
    return 0;
}

int test_casing_upper(int seed, int rep) {
    check(pstrtoupper, "", "");
    check(pstrtoupper, "@AZ[`az{ 019", "@AZ[`AZ{ 019");
    check(pstrtoupper, "предраг ђ љ", "ПРЕДРАГ Ђ Љ");
    check(pstrtoupper, "straße", "STRASSE");
    check(pstrtoupper, "ŉ", "ʼN");
    check(pstrtoupper, "ﬃ", "FFI");
    check(pstrtoupper, "ΐ", "\u0399\u0308\u0301"); /* grows 3 times */
    check(pstrtoupper, "ı", "I");
    check(pstrtoupper, "ς σ", "Σ Σ");
    check(pstrtoupper, "ǆ ǅ", "Ǆ Ǆ");
    return 0;
}

int test_casing_capitalize(int seed, int rep) {
    check(pstrcapitalize, "", "");
    check(pstrcapitalize, "hELLO WORLD", "Hello world");
    check(pstrcapitalize, "ǆEP", "ǅep");
    check(pstrcapitalize, "ßA", "Ssa");
    check(pstrcapitalize, "1ABC", "1abc");
    check(pstrcapitalize, "ΟΔΟΣ", "Οδος");
    check(pstrcapitalize, "AΣ", "Aς");
    return 0;
}

int test_casing_fold(int seed, int rep) {
    check(pstrcasefold, "Straße", "strasse");
    check(pstrcasefold, "ẞ", "ss");
    check(pstrcasefold, "ΟΔΟΣ ς", "οδοσ σ");
    check(pstrcasefold, "Ꭰ ꭰ", "Ꭰ Ꭰ"); /* Cherokee */
    return 0;
}

int test_casing_sigma(int seed, int rep) {
    check(pstrtolower, "Σ", "σ");
    check(pstrtolower, "ΟΔΟΣ", "οδος");
    check(pstrtolower, "ΟΔΟΣ ΟΔΟΣ", "οδος οδος");
    check(pstrtolower, "ΣΣΣ", "σσς");
    check(pstrtolower, " Σ ", " σ ");

    /* case-ignorable characters are skipped on both sides */
    check(pstrtolower, "Α'Σ", "α'ς");
    check(pstrtolower, "ΑΣ'Α", "ασ'α");
    check(pstrtolower, "ΑΣ.", "ας.");
    check(pstrtolower, "1'Σ", "1'σ");
    check(pstrtolower, "ΑΣ\u0301Α", "ασ\u0301α");
    check(pstrtolower, "A\U000E0100Σ", "a\U000E0100ς");
    check(pstrtolower, "AΣB", "aσb");

    /* invalid bytes end a word */
    check(pstrtolower, "A\xFFΣ", "a\xFFσ");
    check(
        pstrtolower,
        "AΣ\xFF"
        "A",
        "aς\xFF"
        "a"
    );
    return 0;
}

int test_casing_invalid(int seed, int rep) {
    check(pstrtoupper, "a\xFF\xC3z", "A\xFF\xC3Z");
    check(
        pstrtoupper,
        "\xED\xA0\x80"
        "a",
        "\xED\xA0\x80"
        "A"
    );
    check(
        pstrtoupper,
        "\xF4\x90\x80\x80"
        "a",
        "\xF4\x90\x80\x80"
        "A"
    );
    check(pstrtoupper, "\xC1\xA1", "\xC1\xA1"); /* overlong 'a' */
    check(pstrtoupper, "ß\xE1\xBA", "SS\xE1\xBA");

    PF_ASSERT_ALWAYS(pstrcaseequals(PSTR("A\xFF"), "a\xFF", 0));
    PF_ASSERT_ALWAYS(!pstrcaseequals(PSTR("\xFF"), "\xFE", 0));
    PF_ASSERT_ALWAYS(!pstrcaseequals(PSTR("\xFF"), "�", 0));
    PF_ASSERT_ALWAYS(pstrcasecmps(PSTR("\x80"), "\U0010FFFF", 0) > 0);

    PF_ASSERT_ALWAYS_EQ(pstrtolower(NULL), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrtoupper(NULL), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrcapitalize(NULL), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrcasefold(NULL), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrislower(NULL), PSTRING_FALSE);
    return 0;
}

/* Conversions of every length and offset match a byte-by-byte one. */
int test_casing_ascii(int seed, int rep) {
    char src[101], lower[101], upper[101];

    for (int start = 0; start < 128; start++) {
        for (int i = 0; i < 100; i++) {
            int c = (start + i) % 127 + 1;
            src[i] = (char)c;
            lower[i] = (char)(c >= 'A' && c <= 'Z' ? c + 32 : c);
            upper[i] = (char)(c >= 'a' && c <= 'z' ? c - 32 : c);
        }

        size_t length = (size_t)start % 101;
        src[length] = lower[length] = upper[length] = '\0';
        check(pstrtolower, src, lower);
        check(pstrtoupper, src, upper);
        check(pstrcasefold, src, lower);
    }

    /* the rest of a string moves when its start shrinks or grows */
    const char *tail = "abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz";
    const char *TAIL = "ABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZ";
    char from[80], to[80];

    strcat(strcpy(from, "\u212A"), TAIL);
    strcat(strcpy(to, "k"), tail);
    check(pstrtolower, from, to);

    strcat(strcpy(from, "ΐ"), tail);
    strcat(strcpy(to, "\u0399\u0308\u0301"), TAIL);
    check(pstrtoupper, from, to);

    return 0;
}

static int g_allocations = 0;

static void *limited_call(
    allocator_t *self, void *ptr, size_t old, size_t size, size_t align
) {
    (void)self;
    if (size > 0 && g_allocations-- <= 0)
        return NULL;
    return allocator_call(&standard_allocator, ptr, old, size, align);
}

int test_casing_memory(int seed, int rep) {
    /* a slice can use its spare capacity, but not more */
    char buffer[8] = "ΐ__";
    pstring_t slice;
    PF_ASSERT_ALWAYS_EQ(pstrwrapb(&slice, buffer, 2, 5), 0);
    PF_ASSERT_ALWAYS_EQ(pstrtoupper(&slice), PSTRING_ENOMEM);
    PF_ASSERT_ALWAYS(pstrequals(&slice, "ΐ", 0));
    PF_ASSERT_ALWAYS_MEM_EQ(buffer, "ΐ__", 5);

    PF_ASSERT_ALWAYS_EQ(pstrwrapb(&slice, buffer, 2, 6), 0);
    PF_ASSERT_ALWAYS_EQ(pstrtoupper(&slice), PSTRING_OK);
    PF_ASSERT_ALWAYS(pstrequals(&slice, "\u0399\u0308\u0301", 0));
    PF_ASSERT_ALWAYS(pstrbuf(&slice) == buffer);
    PF_ASSERT_ALWAYS(!pstrowned(&slice));

    /* only the sliced part of a string is converted */
    char text[] = "abcdef";
    PF_ASSERT_ALWAYS_EQ(pstrwrapb(&slice, &text[2], 2, 2), 0);
    PF_ASSERT_ALWAYS_EQ(pstrtoupper(&slice), PSTRING_OK);
    PF_ASSERT_ALWAYS_STR_EQ(text, "abCDef");

    /* the result fits, but grows before it shrinks */
    char mixed[] = "\u0250\u0131"; /* 2 -> 3 and 2 -> 1 bytes */
    PF_ASSERT_ALWAYS_EQ(pstrwrapb(&slice, mixed, 4, 4), 0);
    PF_ASSERT_ALWAYS_EQ(pstrtoupper(&slice), PSTRING_OK);
    PF_ASSERT_ALWAYS_STR_EQ(mixed, "\u2C6FI");

    /* growing out of the SSO buffer */
    pstring_t str = { 0 };
    for (size_t i = 0; i < PSTRING_SSO_SIZE / 2; i++)
        PF_ASSERT_ALWAYS_EQ(pstrcats(&str, "ΐ", 0), 0);
    PF_ASSERT_ALWAYS(pstrsso(&str));
    PF_ASSERT_ALWAYS_EQ(pstrtoupper(&str), PSTRING_OK);
    PF_ASSERT_ALWAYS(pstrlen(&str) == PSTRING_SSO_SIZE / 2 * 6);
    PF_ASSERT_ALWAYS(*pstrend(&str) == '\0');
    pstrfree(&str);

    /* a custom allocator is kept, and the string survives its failure */
    allocator_t limited = { limited_call };
    g_allocations = 1;
    PF_ASSERT_ALWAYS_EQ(pstralloc(&str, 20, &limited), 0);
    while (pstrlen(&str) + 2 <= pstrcap(&str))
        PF_ASSERT_ALWAYS_EQ(pstrcats(&str, "ΐ", 0), 0);

    size_t length = pstrlen(&str);
    PF_ASSERT_ALWAYS_EQ(pstrtoupper(&str), PSTRING_ENOMEM);
    PF_ASSERT_ALWAYS(pstrlen(&str) == length);
    PF_ASSERT_ALWAYS(pstrprefix(&str, "ΐ", 0));

    g_allocations = 1;
    PF_ASSERT_ALWAYS_EQ(pstrtoupper(&str), PSTRING_OK);
    PF_ASSERT_ALWAYS(pstrlen(&str) == length * 3);
    PF_ASSERT_ALWAYS(pstrallocator(&str) == &limited);
    pstrfree(&str);
    return 0;
}

int test_casing_predicates(int seed, int rep) {
    PF_ASSERT_ALWAYS(pstrislower(PSTR("abc 1, љ")));
    PF_ASSERT_ALWAYS(!pstrislower(PSTR("abC")));
    PF_ASSERT_ALWAYS(!pstrislower(PSTR("123")));
    PF_ASSERT_ALWAYS(!pstrislower(PSTR("")));
    PF_ASSERT_ALWAYS(!pstrislower(PSTR("aǅ")));

    PF_ASSERT_ALWAYS(pstrisupper(PSTR("ABC 1, Љ")));
    PF_ASSERT_ALWAYS(!pstrisupper(PSTR("ABc")));
    PF_ASSERT_ALWAYS(!pstrisupper(PSTR("123")));
    PF_ASSERT_ALWAYS(!pstrisupper(PSTR("")));
    PF_ASSERT_ALWAYS(!pstrisupper(PSTR("Aǅ")));
    return 0;
}

int test_casing_compare(int seed, int rep) {
    PF_ASSERT_ALWAYS(pstrcaseequal(PSTR("Straße"), PSTR("STRASSE")));
    PF_ASSERT_ALWAYS(pstrcaseequal(PSTR("ΟΔΟΣ"), PSTR("οδος")));
    PF_ASSERT_ALWAYS(pstrcaseequal(PSTR(""), PSTR("")));
    PF_ASSERT_ALWAYS(!pstrcaseequal(PSTR("ß"), PSTR("s")));
    PF_ASSERT_ALWAYS(!pstrcaseequal(PSTR("s"), PSTR("ß")));
    PF_ASSERT_ALWAYS(pstrcaseequals(PSTR("Љубав"), "љУБАВ", 0));
    PF_ASSERT_ALWAYS(pstrcaseequals(PSTR("ab"), "ABC", 2));

    PF_ASSERT_ALWAYS_EQ(pstrcasecmp(PSTR("ABC"), PSTR("abc")), 0);
    PF_ASSERT_ALWAYS(pstrcasecmp(PSTR("a"), PSTR("B")) < 0);
    PF_ASSERT_ALWAYS(pstrcasecmp(PSTR("B"), PSTR("a")) > 0);
    PF_ASSERT_ALWAYS(pstrcasecmps(PSTR("ab"), "ABC", 0) < 0);
    PF_ASSERT_ALWAYS(pstrcasecmps(PSTR("ABC"), "ab", 0) > 0);
    PF_ASSERT_ALWAYS(pstrcasecmps(PSTR("ß"), "S", 0) > 0);
    return 0;
}

int test_casing_search(int seed, int rep) {
    pstring_t str = PSTRWRAP("Die Straße ist lang");
    pstring_t out = { 0 };

    PF_ASSERT_ALWAYS_EQ(pstrcasestr(&out, &str, PSTR("STRASSE")), 0);
    PF_ASSERT_ALWAYS(pstrbuf(&out) == pstrbuf(&str) + 4);
    PF_ASSERT_ALWAYS(pstrequals(&out, "Straße", 0));

    PF_ASSERT_ALWAYS_EQ(pstrcasestr(&out, &str, PSTR("LANG")), 0);
    PF_ASSERT_ALWAYS(pstrend(&out) == pstrend(&str));

    PF_ASSERT_ALWAYS_EQ(pstrcasestr(&out, &str, PSTR("")), 0);
    PF_ASSERT_ALWAYS(pstrbuf(&out) == pstrbuf(&str) && pstrlen(&out) == 0);

    /* `out` is kept if nothing is found */
    PF_ASSERT_ALWAYS_EQ(
        pstrcasestr(&out, &str, PSTR("langer")), PSTRING_ENOENT
    );
    PF_ASSERT_ALWAYS(pstrbuf(&out) == pstrbuf(&str) && pstrlen(&out) == 0);

    /* parts of a character don't match */
    PF_ASSERT_ALWAYS_EQ(
        pstrcasestr(&out, PSTR("aß"), PSTR("as")), PSTRING_ENOENT
    );
    PF_ASSERT_ALWAYS_EQ(
        pstrcasestr(&out, PSTR("ßa"), PSTR("sa")), PSTRING_ENOENT
    );
    PF_ASSERT_ALWAYS_EQ(pstrcasestr(&out, PSTR(""), PSTR("a")), PSTRING_ENOENT);
    PF_ASSERT_ALWAYS_EQ(
        pstrcasestr(&out, PSTR("ß"), PSTR("\x9F")), PSTRING_ENOENT
    );

    PF_ASSERT_ALWAYS_EQ(pstrcasestr(NULL, &str, &str), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrcasestr(&out, NULL, &str), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrcasestr(&out, &str, NULL), PSTRING_EINVAL);
    return 0;
}

static uint64_t hash_bytes(uint64_t hash, const void *data, size_t size) {
    const unsigned char *bytes = data;
    for (size_t i = 0; i < size; i++)
        hash = (hash ^ bytes[i]) * 0x100000001B3ull;
    return hash;
}

static uint64_t hash_code(uint64_t hash, uint32_t code) {
    unsigned char bytes[4] = {
        (unsigned char)code,
        (unsigned char)(code >> 8),
        (unsigned char)(code >> 16),
        (unsigned char)(code >> 24),
    };
    return hash_bytes(hash, bytes, sizeof(bytes));
}

/* Compares all mappings with the Unicode data, using a hash that
   tools/casing.py calculates independently of the library's tables. */
int test_casing_unicode(int seed, int rep) {
    static convert_fn *const full[4] = {
        pstrtolower, pstrtoupper, pstrcapitalize, pstrcasefold
    };
    uint64_t hash = 0xCBF29CE484222325ull;

    for (uint32_t code = 0; code <= 0x10FFFF; code++) {
        if (code >= 0xD800 && code <= 0xDFFF)
            continue;

        uint32_t simple[4] = {
            pstrcode_tolower(code),
            pstrcode_toupper(code),
            pstrcode_totitle(code),
            pstrcode_casefold(code),
        };
        unsigned char flags = (unsigned char)(pstrcode_islower(code)
                                              | pstrcode_isupper(code) << 1
                                              | pstrcode_istitle(code) << 2);

        char src[4];
        size_t length = (size_t)(pstr_write_utf8(src, code) - src);
        char buffers[4][16];
        pstring_t out[4];
        int used = flags != 0;

        for (int i = 0; i < 4; i++) {
            memcpy(buffers[i], src, length);
            pstrwrapb(&out[i], buffers[i], length, sizeof(buffers[i]));
            PF_ASSERT_ALWAYS_EQ(full[i](&out[i]), PSTRING_OK);
            used |= simple[i] != code || !pstrequalb(&out[i], src, length);
        }

        if (!used)
            continue;

        hash = hash_code(hash, code);
        hash = hash_bytes(hash, &flags, 1);
        for (int i = 0; i < 4; i++) {
            hash = hash_code(hash, simple[i]);
            hash = hash_bytes(hash, pstrbuf(&out[i]), pstrlen(&out[i]));
        }
    }

    PF_ASSERT_ALWAYS(hash == CASING_HASH);

    /* values that are not characters are returned as is */
    PF_ASSERT_ALWAYS(pstrcode_tolower(0xD800) == 0xD800);
    PF_ASSERT_ALWAYS(pstrcode_toupper(0x110000) == 0x110000);
    PF_ASSERT_ALWAYS(pstrcode_toupper(UINT32_MAX) == UINT32_MAX);
    PF_ASSERT_ALWAYS(!pstrcode_islower(UINT32_MAX));
    return 0;
}

const pf_test_t suite_casing[] = {
    { test_casing_lower, "/pstring/casing/lower" },
    { test_casing_upper, "/pstring/casing/upper" },
    { test_casing_capitalize, "/pstring/casing/capitalize" },
    { test_casing_fold, "/pstring/casing/fold" },
    { test_casing_sigma, "/pstring/casing/sigma" },
    { test_casing_invalid, "/pstring/casing/invalid" },
    { test_casing_ascii, "/pstring/casing/ascii" },
    { test_casing_memory, "/pstring/casing/memory" },
    { test_casing_predicates, "/pstring/casing/predicates" },
    { test_casing_compare, "/pstring/casing/compare" },
    { test_casing_search, "/pstring/casing/search" },
    { test_casing_unicode, "/pstring/casing/unicode" },
    { 0 },
};
