/*  pstring - fully-featured string library for C

    Copyright 2025-2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include <cpolyfill/assert.h>
#include <cpolyfill/test.h>
#include <cpolyfill/unicode.h>

#include <pstring/pstring.h>

static const char *t_empty = "";
static const char *t_short = "hello";
static const char *t_str = "Hello, world!";
static const char *t_long
    = "Lorem ipsum dolor sit amet, consectetur adipiscing elit. Aenean non "
      "suscipit purus. Phasellus a malesuada odio, non pretium massa. Class "
      "aptent taciti sociosqu ad litora torquent per conubia nostra, per "
      "inceptos himenaeos. Nullam ut semper neque. Donec interdum venenatis "
      "metus, id lacinia elit. In sed gravida velit. Mauris euismod lectus in "
      "quam semper, non hendrerit tellus mollis. Suspendisse potenti. Fusce "
      "nisi nulla, vestibulum et dictum quis, scelerisque sit amet lectus. ";

static int test_pstring_new(int seed, int repetition) {
    pstring_t str = { 0 };

    PF_ASSERT_ALWAYS_EQ(pstrnew(&str, t_empty, 0, NULL), 0);
    PF_ASSERT_ALWAYS(pstrlen(&str) == 0);
    PF_ASSERT_ALWAYS(pstrsso(&str));
    PF_ASSERT_ALWAYS(pstrowned(&str));
    pstrfree(&str);

    PF_ASSERT_ALWAYS_EQ(pstrnew(&str, t_short, 0, NULL), 0);
    PF_ASSERT_ALWAYS_NOT_NULL(pstrbuf(&str));
    PF_ASSERT_ALWAYS(pstrlen(&str) == strlen(t_short));
    PF_ASSERT_ALWAYS(pstrcap(&str) >= strlen(t_short));
    PF_ASSERT_ALWAYS_MEM_EQ(pstrbuf(&str), t_short, strlen(t_short) + 1);
    PF_ASSERT_ALWAYS(pstrsso(&str));
    PF_ASSERT_ALWAYS(pstrowned(&str));
    pstrfree(&str);

    PF_ASSERT_ALWAYS_EQ(pstrnew(&str, t_str, 0, NULL), 0);
    PF_ASSERT_ALWAYS_NOT_NULL(pstrbuf(&str));
    PF_ASSERT_ALWAYS(pstrlen(&str) == strlen(t_str));
    PF_ASSERT_ALWAYS(pstrcap(&str) >= strlen(t_str));
    PF_ASSERT_ALWAYS_MEM_EQ(pstrbuf(&str), t_str, strlen(t_str) + 1);
    PF_ASSERT_ALWAYS(pstrsso(&str));
    PF_ASSERT_ALWAYS(pstrowned(&str));
    pstrfree(&str);

    PF_ASSERT_ALWAYS_EQ(pstrnew(&str, t_long, 0, NULL), 0);
    PF_ASSERT_ALWAYS_NOT_NULL(pstrbuf(&str));
    PF_ASSERT_ALWAYS(pstrlen(&str) == strlen(t_long));
    PF_ASSERT_ALWAYS(pstrcap(&str) >= strlen(t_long));
    PF_ASSERT_ALWAYS_MEM_EQ(pstrbuf(&str), t_long, strlen(t_long) + 1);
    PF_ASSERT_ALWAYS(!(pstrsso(&str)));
    PF_ASSERT_ALWAYS(pstrowned(&str));
    pstrfree(&str);

    return 0;
}

static int test_pstring_alloc(int seed, int repetition) {
    pstring_t str = { 0 };

    PF_ASSERT_ALWAYS_EQ(pstralloc(&str, 10, NULL), 0);
    PF_ASSERT_ALWAYS_NOT_NULL(pstrbuf(&str));
    PF_ASSERT_ALWAYS(pstrlen(&str) == 0);
    PF_ASSERT_ALWAYS(pstrcap(&str) >= 10);
    PF_ASSERT_ALWAYS(pstrsso(&str));
    PF_ASSERT_ALWAYS(pstrowned(&str));
    pstrfree(&str);

    return 0;
}

static int test_pstring_wrap_slice(int seed, int repetition) {
    pstring_t str = { 0 };
    pstring_t slice = { 0 };
    char buffer[1024] = "Hello, world!";

    PF_ASSERT_ALWAYS_EQ(pstrwrap(&str, buffer, strlen(buffer), 1024), 0);
    PF_ASSERT_ALWAYS(pstrlen(&str) == strlen(buffer));
    PF_ASSERT_ALWAYS(pstrcap(&str) == 1024);
    PF_ASSERT_ALWAYS(pstrbuf(&str) == buffer);
    PF_ASSERT_ALWAYS(!(pstrsso(&str)));
    PF_ASSERT_ALWAYS(!(pstrowned(&str)));
    PF_ASSERT_ALWAYS(PSTRING_EINVAL == pstrgrow(&str, 1));
    PF_ASSERT_ALWAYS(PSTRING_EINVAL == pstrshrink(&str));

    PF_ASSERT_ALWAYS_EQ(pstrslice(&slice, &str, 7, 12), 0);
    PF_ASSERT_ALWAYS(pstrlen(&slice) == 5);
    PF_ASSERT_ALWAYS(pstrcap(&slice) == 5);
    PF_ASSERT_ALWAYS_NOT_NULL(pstrbuf(&slice));
    PF_ASSERT_ALWAYS_MEM_EQ(pstrbuf(&slice), "world", 5);
    PF_ASSERT_ALWAYS(!(pstrsso(&str)));
    PF_ASSERT_ALWAYS(!(pstrowned(&str)));

    PF_ASSERT_ALWAYS_EQ(pstrrange(&slice, &str, &buffer[7], &buffer[12]), 0);
    PF_ASSERT_ALWAYS(pstrlen(&slice) == 5);
    PF_ASSERT_ALWAYS(pstrcap(&slice) == 5);
    PF_ASSERT_ALWAYS_NOT_NULL(pstrbuf(&slice));
    PF_ASSERT_ALWAYS_MEM_EQ(pstrbuf(&slice), "world", 5);
    PF_ASSERT_ALWAYS(!(pstrsso(&str)));
    PF_ASSERT_ALWAYS(!(pstrowned(&str)));

    /* NULL stands for the start and the end of the string. */
    PF_ASSERT_ALWAYS_EQ(pstrrange(&slice, &str, &buffer[7], NULL), 0);
    PF_ASSERT_ALWAYS(pstrbuf(&slice) == &buffer[7]);
    PF_ASSERT_ALWAYS(pstrend(&slice) == pstrend(&str));

    PF_ASSERT_ALWAYS_EQ(pstrrange(&slice, &str, NULL, &buffer[5]), 0);
    PF_ASSERT_ALWAYS(pstrbuf(&slice) == pstrbuf(&str));
    PF_ASSERT_ALWAYS(pstrlen(&slice) == 5);

    PF_ASSERT_ALWAYS_EQ(pstrrange(&slice, &str, NULL, NULL), 0);
    PF_ASSERT_ALWAYS(pstrlen(&slice) == pstrlen(&str));

    return 0;
}

static int test_pstring_resize(int seed, int repetition) {
    pstring_t str = { 0 };

    PF_ASSERT_ALWAYS_EQ(pstralloc(&str, 4, NULL), 0);
    PF_ASSERT_ALWAYS_EQ(pstrgrow(&str, 7), 0);
    PF_ASSERT_ALWAYS_NOT_NULL(pstrbuf(&str));
    PF_ASSERT_ALWAYS(pstrlen(&str) == 0);
    PF_ASSERT_ALWAYS(pstrcap(&str) >= 7);
    PF_ASSERT_ALWAYS(pstrbuf(&str)[0] == '\0');

    PF_ASSERT_ALWAYS_EQ(pstrreserve(&str, 1), 0);
    PF_ASSERT_ALWAYS_NOT_NULL(pstrbuf(&str));
    PF_ASSERT_ALWAYS(pstrlen(&str) == 0);
    PF_ASSERT_ALWAYS(pstrcap(&str) >= 8);
    PF_ASSERT_ALWAYS(!(pstrsso(&str)));

    PF_ASSERT_ALWAYS_EQ(pstrreserve(&str, 32), 0);
    PF_ASSERT_ALWAYS_NOT_NULL(pstrbuf(&str));
    PF_ASSERT_ALWAYS(pstrlen(&str) == 0);
    PF_ASSERT_ALWAYS(pstrcap(&str) >= 32);
    PF_ASSERT_ALWAYS(!(pstrsso(&str)));

    PF_ASSERT_ALWAYS_EQ(pstrshrink(&str), 0);
    PF_ASSERT_ALWAYS(pstrlen(&str) == 0);

    pstrfree(&str);
    return 0;
}

static int test_pstring_compare(int seed, int repetitition) {
    pstring_t a = { 0 }, b = { 0 };

    PF_ASSERT_ALWAYS_EQ(pstrwrap(&a, "Hello, world!", 0, 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrwrap(&b, "Hello, world!\0", 0, 0), 0);
    PF_ASSERT_ALWAYS(pstrequal(&a, &b));
    PF_ASSERT_ALWAYS(0 == pstrcmp(&a, &b));

    PF_ASSERT_ALWAYS(pstrprefix(&a, "Hello", 0));
    PF_ASSERT_ALWAYS(pstrsuffix(&a, "world!", 0));
    PF_ASSERT_ALWAYS(!(pstrprefix(&a, "Hello ", 0)));
    PF_ASSERT_ALWAYS(!(pstrsuffix(&a, "world", 0)));

    PF_ASSERT_ALWAYS(pstrprefixp(&a, PSTR("Hello")));
    PF_ASSERT_ALWAYS(pstrsuffixp(&a, PSTR("world!")));
    PF_ASSERT_ALWAYS(!pstrprefixp(&a, PSTR("Hello ")));
    PF_ASSERT_ALWAYS(!pstrsuffixp(&a, PSTR("world")));
    PF_ASSERT_ALWAYS(!pstrprefixp(PSTR("He"), PSTR("Hello")));
    PF_ASSERT_ALWAYS(!pstrsuffixp(PSTR("d!"), PSTR("world!")));

    /* an empty slice in the middle of other text */
    pstring_t empty;
    PF_ASSERT_ALWAYS_EQ(pstrslice(&empty, PSTR("xyz"), 1, 1), 0);
    PF_ASSERT_ALWAYS(pstrprefixp(&a, &empty));
    PF_ASSERT_ALWAYS(pstrsuffixp(&a, &empty));
    PF_ASSERT_ALWAYS(pstrprefixp(&empty, &empty));

    /* only `length` characters are compared, also when it's zero */
    PF_ASSERT_ALWAYS(pstrprefixb(&a, "Hello#", 5));
    PF_ASSERT_ALWAYS(pstrsuffixb(&a, "world!#", 6));
    PF_ASSERT_ALWAYS(!pstrprefixb(&a, "Hello#", 6));
    PF_ASSERT_ALWAYS(!pstrsuffixb(&a, "world!#", 7));
    PF_ASSERT_ALWAYS(pstrprefixb(&a, "#", 0));
    PF_ASSERT_ALWAYS(pstrsuffixb(&a, "#", 0));
    PF_ASSERT_ALWAYS(!pstrprefix(&a, "#", 0));
    PF_ASSERT_ALWAYS(!pstrsuffix(&a, "#", 0));
    PF_ASSERT_ALWAYS(!pstrprefixb(PSTR("He"), "Hello", 5));
    PF_ASSERT_ALWAYS(!pstrsuffixb(PSTR("d!"), "world!", 6));
    PF_ASSERT_ALWAYS_EQ(pstrprefixb(&a, NULL, 0), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrsuffixb(&a, NULL, 0), PSTRING_EINVAL);

    PF_ASSERT_ALWAYS_EQ(pstrwrap(&a, "foo", 0, 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrwrap(&b, "fo0", 0, 0), 0);
    PF_ASSERT_ALWAYS(!(pstrequal(&a, &b)));
    PF_ASSERT_ALWAYS(0 < pstrcmp(&a, &b));

    PF_ASSERT_ALWAYS_EQ(pstrwrap(&a, "bar", 0, 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrwrap(&b, "foo", 0, 0), 0);
    PF_ASSERT_ALWAYS(!(pstrequal(&a, &b)));
    PF_ASSERT_ALWAYS(0 > pstrcmp(&a, &b));

    PF_ASSERT_ALWAYS_EQ(pstrwrap(&a, "", 0, 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrwrap(&b, "\0", 0, 0), 0);
    PF_ASSERT_ALWAYS(pstrequal(&a, &b));
    PF_ASSERT_ALWAYS(0 == pstrcmp(&a, &b));

    return 0;
}

static int test_pstring_concat(int seed, int repetition) {
    pstring_t a = { 0 }, b = { 0 };
    PF_ASSERT_ALWAYS_EQ(pstralloc(&a, 32, NULL), 0);

    PF_ASSERT_ALWAYS_EQ(pstrwrap(&b, "Hello", 0, 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrcat(&a, &b), 0);
    PF_ASSERT_ALWAYS(pstrlen(&a) == 5);
    PF_ASSERT_ALWAYS_MEM_EQ(pstrbuf(&a), "Hello", 5);
    PF_ASSERT_ALWAYS(*pstrend(&a) == '\0');

    PF_ASSERT_ALWAYS_EQ(pstrwrap(&b, ", ", 0, 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrcat(&a, &b), 0);
    PF_ASSERT_ALWAYS(pstrlen(&a) == 7);
    PF_ASSERT_ALWAYS_MEM_EQ(pstrbuf(&a), "Hello, ", 7);
    PF_ASSERT_ALWAYS(*pstrend(&a) == '\0');

    PF_ASSERT_ALWAYS_EQ(pstrwrap(&b, "world", 0, 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrcat(&a, &b), 0);
    PF_ASSERT_ALWAYS(pstrlen(&a) == 12);
    PF_ASSERT_ALWAYS_MEM_EQ(pstrbuf(&a), "Hello, world", 12);
    PF_ASSERT_ALWAYS(*pstrend(&a) == '\0');

    PF_ASSERT_ALWAYS_EQ(pstrwrap(&b, "!", 0, 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrcat(&a, &b), 0);
    PF_ASSERT_ALWAYS(pstrlen(&a) == 13);
    PF_ASSERT_ALWAYS_MEM_EQ(pstrbuf(&a), "Hello, world!", 13);
    PF_ASSERT_ALWAYS(*pstrend(&a) == '\0');

    PF_ASSERT_ALWAYS_EQ(pstrwrap(&b, "", 0, 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrcat(&a, &b), 0);
    PF_ASSERT_ALWAYS(pstrlen(&a) == 13);
    PF_ASSERT_ALWAYS_MEM_EQ(pstrbuf(&a), "Hello, world!", 13);
    PF_ASSERT_ALWAYS(*pstrend(&a) == '\0');

    pstrclear(&a);

    PF_ASSERT_ALWAYS_EQ(pstrrcats(&a, "world!", 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrrcats(&a, "Hello, ", 0), 0);
    PF_ASSERT_ALWAYS(pstrequals(&a, "Hello, world!", 0));

    pstrfree(&a);
    return 0;
}

static int test_pstring_join(int seed, int repetition) {
    pstring_t src[5] = {
        PSTRWRAP("Hello"), PSTRWRAP(", "), PSTRWRAP("world"),
        PSTRWRAP(""),      PSTRWRAP("!"),
    };

    pstring_t out = { 0 };
    PF_ASSERT_ALWAYS_EQ(pstralloc(&out, 32, NULL), 0);

    PF_ASSERT_ALWAYS_EQ(pstrjoin(&out, src, 5), 0);
    PF_ASSERT_ALWAYS(pstrlen(&out) == 13);
    PF_ASSERT_ALWAYS_MEM_EQ(pstrbuf(&out), "Hello, world!", 13);
    PF_ASSERT_ALWAYS(*pstrend(&out) == '\0');

    pstrfree(&out);
    return 0;
}

static int test_pstring_copy(int seed, int repetition) {
    pstring_t dst = { 0 }, src = PSTRWRAP("Hello, world!");
    PF_ASSERT_ALWAYS_EQ(pstralloc(&dst, pstrlen(&src), NULL), 0);

    PF_ASSERT_ALWAYS_EQ(pstrcpy(&dst, &src), 0);
    PF_ASSERT_ALWAYS(pstrlen(&dst) == pstrlen(&src));
    PF_ASSERT_ALWAYS_MEM_EQ(pstrbuf(&dst), "Hello, world!", 13);
    PF_ASSERT_ALWAYS(*pstrend(&dst) == '\0');

    pstrfree(&dst);
    return 0;
}

static int test_pstring_chr(int seed, int repetition) {
    char str[] = "foo foo bar buzz";
    pstring_t pstr = PSTRWRAP(str);

    PF_ASSERT_ALWAYS(&str[0] == pstrchr(&pstr, 'f'));
    PF_ASSERT_ALWAYS(&str[1] == pstrchr(&pstr, 'o'));
    PF_ASSERT_ALWAYS(&str[8] == pstrchr(&pstr, 'b'));
    PF_ASSERT_ALWAYS(&str[14] == pstrchr(&pstr, 'z'));

    PF_ASSERT_ALWAYS(&str[4] == pstrrchr(&pstr, 'f'));
    PF_ASSERT_ALWAYS(&str[6] == pstrrchr(&pstr, 'o'));
    PF_ASSERT_ALWAYS(&str[12] == pstrrchr(&pstr, 'b'));
    PF_ASSERT_ALWAYS(&str[15] == pstrrchr(&pstr, 'z'));

    PF_ASSERT_ALWAYS_NULL(pstrchr(&pstr, 'A'));
    PF_ASSERT_ALWAYS_NULL(pstrrchr(&pstr, 'A'));

    return 0;
}

static int test_pstring_span(int seed, int repetition) {
    pstring_t str = PSTRWRAP("AbccDef%$a3145bcb");

    PF_ASSERT_ALWAYS(1 == pstrspn(&str, "AD%5"));
    PF_ASSERT_ALWAYS(4 == pstrspn(&str, "Abc"));
    PF_ASSERT_ALWAYS(0 == pstrspn(&str, "%$"));
    PF_ASSERT_ALWAYS(0 == pstrspn(&str, " "));
    PF_ASSERT_ALWAYS(0 == pstrspn(&str, "\0"));
    PF_ASSERT_ALWAYS(0 == pstrspn(NULL, NULL));

    PF_ASSERT_ALWAYS(0 == pstrcspn(&str, "AD%5"));
    PF_ASSERT_ALWAYS(0 == pstrcspn(&str, "Abc"));
    PF_ASSERT_ALWAYS(7 == pstrcspn(&str, "%$"));
    PF_ASSERT_ALWAYS(17 == pstrcspn(&str, " "));
    PF_ASSERT_ALWAYS(17 == pstrcspn(&str, "\0"));
    PF_ASSERT_ALWAYS(0 == pstrcspn(NULL, NULL));

    PF_ASSERT_ALWAYS(0 == pstrrspn(&str, "AD%5"));
    PF_ASSERT_ALWAYS(3 == pstrrspn(&str, "Abc"));
    PF_ASSERT_ALWAYS(0 == pstrrspn(&str, "%$"));
    PF_ASSERT_ALWAYS(0 == pstrrspn(&str, " "));
    PF_ASSERT_ALWAYS(0 == pstrrspn(&str, "\0"));
    PF_ASSERT_ALWAYS(0 == pstrrspn(NULL, NULL));

    PF_ASSERT_ALWAYS(3 == pstrrcspn(&str, "AD%5"));
    PF_ASSERT_ALWAYS(0 == pstrrcspn(&str, "Abc"));
    PF_ASSERT_ALWAYS(8 == pstrrcspn(&str, "%$"));
    PF_ASSERT_ALWAYS(17 == pstrrcspn(&str, " "));
    PF_ASSERT_ALWAYS(17 == pstrrcspn(&str, "\0"));
    PF_ASSERT_ALWAYS(0 == pstrrcspn(NULL, NULL));

    return 0;
}

int test_pstring_breakset(int seed, int repetition) {
    pstring_t str = PSTRWRAP("AbccDef%$a3145bcb");

    PF_ASSERT_ALWAYS(&pstrbuf(&str)[0] == pstrpbrk(&str, "AbcD"));
    PF_ASSERT_ALWAYS(&pstrbuf(&str)[10] == pstrpbrk(&str, "12345"));
    PF_ASSERT_ALWAYS(&pstrbuf(&str)[7] == pstrpbrk(&str, "%$"));
    PF_ASSERT_ALWAYS_NULL(pstrpbrk(&str, " "));
    PF_ASSERT_ALWAYS_NULL(pstrpbrk(&str, "\0"));
    PF_ASSERT_ALWAYS_NULL(pstrpbrk(NULL, NULL));

    PF_ASSERT_ALWAYS(&pstrbuf(&str)[5] == pstrcpbrk(&str, "AbcD"));
    PF_ASSERT_ALWAYS(&pstrbuf(&str)[9] == pstrcpbrk(&str, "AbcDef%$"));
    PF_ASSERT_ALWAYS(&pstrbuf(&str)[0] == pstrcpbrk(&str, "%$"));
    PF_ASSERT_ALWAYS_NULL(pstrcpbrk(&str, "AbccDef%$a3145bcb"));
    PF_ASSERT_ALWAYS_NOT_NULL(pstrcpbrk(&str, "\0"));
    PF_ASSERT_ALWAYS_NULL(pstrcpbrk(NULL, NULL));

    PF_ASSERT_ALWAYS(&pstrbuf(&str)[16] == pstrrpbrk(&str, "AbcD"));
    PF_ASSERT_ALWAYS(&pstrbuf(&str)[13] == pstrrpbrk(&str, "12345"));
    PF_ASSERT_ALWAYS(&pstrbuf(&str)[8] == pstrrpbrk(&str, "%$"));
    PF_ASSERT_ALWAYS_NULL(pstrrpbrk(&str, " "));
    PF_ASSERT_ALWAYS_NULL(pstrrpbrk(&str, "\0"));
    PF_ASSERT_ALWAYS_NULL(pstrrpbrk(NULL, NULL));

    PF_ASSERT_ALWAYS(&pstrbuf(&str)[13] == pstrrcpbrk(&str, "AbcD"));
    PF_ASSERT_ALWAYS(&pstrbuf(&str)[13] == pstrrcpbrk(&str, "AbcDef%$"));
    PF_ASSERT_ALWAYS(&pstrbuf(&str)[16] == pstrrcpbrk(&str, "%$"));
    PF_ASSERT_ALWAYS_NULL(pstrrcpbrk(&str, "AbccDef%$a3145bcb"));
    PF_ASSERT_ALWAYS_NOT_NULL(pstrrcpbrk(&str, "\0"));
    PF_ASSERT_ALWAYS_NULL(pstrrcpbrk(NULL, NULL));

    return 0;
}

int test_pstring_strip(int seed, int rep) {
    pstring_t str = PSTRWRAP("   Hello, world!   ");
    PF_ASSERT_ALWAYS_EQ(pstrlstrip(&str, NULL), 0);
    PF_ASSERT_ALWAYS(pstrequals(&str, "Hello, world!   ", 0));

    PF_ASSERT_ALWAYS_EQ(pstrrstrip(&str, NULL), 0);
    PF_ASSERT_ALWAYS(pstrequals(&str, "Hello, world!", 0));

    pstring_t other = PSTRWRAP("   Hello, world!   ");
    PF_ASSERT_ALWAYS_EQ(pstrstrip(&other, NULL), 0);
    PF_ASSERT_ALWAYS(pstrequal(&str, &other));
    PF_ASSERT_ALWAYS_EQ(pstrstrip(&str, NULL), 0);
    PF_ASSERT_ALWAYS(pstrequal(&str, &other));

    /* strings made only of stripped characters become empty */
    pstring_t blank = PSTRWRAP(" \n\t ");
    PF_ASSERT_ALWAYS_EQ(pstrlstrip(&blank, NULL), 0);
    PF_ASSERT_ALWAYS(pstrlen(&blank) == 0);
    blank = PSTRWRAP(" \n\t ");
    PF_ASSERT_ALWAYS_EQ(pstrrstrip(&blank, NULL), 0);
    PF_ASSERT_ALWAYS(pstrlen(&blank) == 0);
    blank = PSTRWRAP(" \n\t ");
    PF_ASSERT_ALWAYS_EQ(pstrstrip(&blank, NULL), 0);
    PF_ASSERT_ALWAYS(pstrlen(&blank) == 0);

    pstring_t owned = { 0 };
    pstrcats(&owned, "   ", 0);
    PF_ASSERT_ALWAYS_EQ(pstrstrip(&owned, NULL), 0);
    PF_ASSERT_ALWAYS(pstrlen(&owned) == 0);
    pstrfree(&owned);

    return 0;
}

static int is_blank_code(uint32_t code) {
    return code == ' ' || code == 0xA0 || code == 0x3000;
}

static int is_invalid_code(uint32_t code) { return code == 0xFFFD; }

int test_pstring_stripfn(int seed, int rep) {
    /* U+00A0 and U+3000 around text */
    char text[] = "\xC2\xA0 \xE3\x80\x80" "abc \xC2\xA0";
    pstring_t str = PSTRWRAP(text);
    PF_ASSERT_ALWAYS_EQ(pstrlstripfn(&str, is_blank_code), 0);
    PF_ASSERT_ALWAYS(pstrequals(&str, "abc \xC2\xA0", 0));
    PF_ASSERT_ALWAYS_EQ(pstrrstripfn(&str, is_blank_code), 0);
    PF_ASSERT_ALWAYS(pstrequals(&str, "abc", 0));

    str = PSTRWRAP(text);
    PF_ASSERT_ALWAYS_EQ(pstrstripfn(&str, is_blank_code), 0);
    PF_ASSERT_ALWAYS(pstrequals(&str, "abc", 0));
    PF_ASSERT_ALWAYS(pstrbuf(&str) == text + 6);

    /* every stripped character */
    str = PSTRWRAP("\xE3\x80\x80 \xC2\xA0");
    PF_ASSERT_ALWAYS_EQ(pstrstripfn(&str, is_blank_code), 0);
    PF_ASSERT_ALWAYS(pstrlen(&str) == 0);

    /* each invalid byte is U+FFFD, and the valid characters are kept */
    str = PSTRWRAP("\xFF\xE2\x82" "a\xC3\xA9\xC3");
    PF_ASSERT_ALWAYS_EQ(pstrstripfn(&str, is_invalid_code), 0);
    PF_ASSERT_ALWAYS(pstrequals(&str, "a\xC3\xA9", 0));

    /* owned strings move their contents */
    pstring_t owned = { 0 };
    PF_ASSERT_ALWAYS_EQ(pstrcats(&owned, text, 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrstripfn(&owned, is_blank_code), 0);
    PF_ASSERT_ALWAYS(pstrequals(&owned, "abc", 0));
    pstrfree(&owned);

#ifndef PSTRING_NO_UNICODE_TABLES
    str = PSTRWRAP(text);
    PF_ASSERT_ALWAYS_EQ(pstrstripfn(&str, pstrcode_isspace), 0);
    PF_ASSERT_ALWAYS(pstrequals(&str, "abc", 0));
#endif

    PF_ASSERT_ALWAYS_EQ(pstrstripfn(&str, NULL), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrstripfn(NULL, is_blank_code), PSTRING_EINVAL);
    return 0;
}

int test_pstring_substring(int seed, int repetition) {
    pstring_t str = PSTRWRAP("Hello, world!");

    PF_ASSERT_ALWAYS(pstrbuf(&str) == pstrstr(&str, &PSTRWRAP("")));
    PF_ASSERT_ALWAYS(pstrbuf(&str) == pstrstr(&str, &PSTRWRAP("Hello")));
    PF_ASSERT_ALWAYS(&pstrbuf(&str)[7] == pstrstr(&str, &PSTRWRAP("world")));
    PF_ASSERT_ALWAYS(&pstrbuf(&str)[12] == pstrstr(&str, &PSTRWRAP("!")));
    PF_ASSERT_ALWAYS(&pstrbuf(&str)[8] == pstrstr(&str, &PSTRWRAP("orld")));
    PF_ASSERT_ALWAYS_NULL(pstrstr(&str, &PSTRWRAP("\0")));
    PF_ASSERT_ALWAYS_NULL(pstrstr(&str, &PSTRWRAP("hello")));
    PF_ASSERT_ALWAYS_NULL(pstrstr(&str, &PSTRWRAP("!oveflow")));
    PF_ASSERT_ALWAYS_NULL(pstrstr(NULL, NULL));

    pstring_t slice;
    pstrslice(&slice, &str, 5, 6);
    PF_ASSERT_ALWAYS(pstrbuf(&slice) == pstrstr(&str, &slice));
    pstrslice(&slice, &PSTRWRAP("Hello, world!"), 5, 6);
    PF_ASSERT_ALWAYS(pstrbuf(&slice) == pstrstr(&str, &slice));

    return 0;
}

int test_pstring_replace(int seed, int rep) {

#define TEST_REPL(m_str, m_old, m_new, m_max, m_res)                          \
    PF_ASSERT_ALWAYS_EQ(                                                      \
        pstrrepl((m_str), &PSTRWRAP((m_old)), &PSTRWRAP((m_new)), (m_max)), 0 \
    );                                                                        \
    PF_ASSERT_ALWAYS(pstrequal((m_str), &PSTRWRAP(m_res)))

    pstring_t str;
    PF_ASSERT_ALWAYS_EQ(pstrnew(&str, "ABcABcABc", 0, NULL), 0);
    TEST_REPL(&str, "ABc", "ABC", 0, "ABCABCABC");
    TEST_REPL(&str, "ABC", "abc", 1, "abcABCABC");
    TEST_REPL(&str, "ABC", "abc", 2, "abcabcabc");
    TEST_REPL(&str, "abc", "ABC", 4, "ABCABCABC");
    TEST_REPL(&str, "ABC", "a", 3, "aaa");
    TEST_REPL(&str, "aa", "AAAA", 0, "AAAAa");
    TEST_REPL(&str, "A", "", 0, "a");

    PF_ASSERT_ALWAYS(PSTRING_EINVAL == pstrrepls(&str, "", "b", 0));
    PF_ASSERT_ALWAYS(PSTRING_EINVAL == pstrrepls(&str, "", "b", 1));
    PF_ASSERT_ALWAYS(pstrequals(&str, "a", 0));

    pstrfree(&str);
    return 0;
}

int test_pstring_split(int seed, int rep) {
    pstring_t src, token;

    src = PSTRWRAP("Hello, world!");
    PF_ASSERT_ALWAYS_EQ(pstrtok(&token, &src, NULL), 0);
    PF_ASSERT_ALWAYS_EQ(pstrtok(&token, &src, ", "), 0);
    PF_ASSERT_ALWAYS(pstrequals(&token, "Hello", 0));
    PF_ASSERT_ALWAYS_EQ(pstrtok(&token, &src, ", "), 0);
    PF_ASSERT_ALWAYS(pstrequals(&token, "world!", 0));
    PF_ASSERT_ALWAYS(PSTRING_ENOENT == pstrtok(&token, &src, ", "));

    src = PSTRWRAP("1<>2<>3");
    PF_ASSERT_ALWAYS_EQ(pstrsplits(&token, &src, NULL, 0), 0);

    PF_ASSERT_ALWAYS_EQ(pstrsplits(&token, &src, "<>", 0), 0);
    PF_ASSERT_ALWAYS(pstrequals(&token, "1", 0));
    PF_ASSERT_ALWAYS_EQ(pstrsplits(&token, &src, "<>", 0), 0);
    PF_ASSERT_ALWAYS(pstrequals(&token, "2", 0));
    PF_ASSERT_ALWAYS_EQ(pstrsplits(&token, &src, "<>", 0), 0);
    PF_ASSERT_ALWAYS(pstrequals(&token, "3", 0));
    PF_ASSERT_ALWAYS(PSTRING_ENOENT == pstrsplits(&token, &src, "<>", 0));

    src = PSTRWRAP("1,,2");
    PF_ASSERT_ALWAYS_EQ(pstrsplits(&token, &src, NULL, 0), 0);

    PF_ASSERT_ALWAYS_EQ(pstrsplits(&token, &src, ",", 0), 0);
    PF_ASSERT_ALWAYS(pstrequals(&token, "1", 0));
    PF_ASSERT_ALWAYS_EQ(pstrsplits(&token, &src, ",", 0), 0);
    PF_ASSERT_ALWAYS(pstrlen(&token) == 0);
    PF_ASSERT_ALWAYS_EQ(pstrsplits(&token, &src, ",", 0), 0);
    PF_ASSERT_ALWAYS(pstrequals(&token, "2", 0));
    PF_ASSERT_ALWAYS(PSTRING_ENOENT == pstrsplits(&token, &src, ",", 0));

    return 0;
}

int test_pstring_rsubstring(int seed, int rep) {
    pstring_t str = PSTRWRAP("abcabcab");
    const char *buf = pstrbuf(&str);

    PF_ASSERT_ALWAYS(&buf[3] == pstrrstr(&str, PSTR("abc")));
    PF_ASSERT_ALWAYS(&buf[6] == pstrrstr(&str, PSTR("ab")));
    PF_ASSERT_ALWAYS(&buf[7] == pstrrstr(&str, PSTR("b")));
    PF_ASSERT_ALWAYS(&buf[0] == pstrrstr(&str, &str));
    PF_ASSERT_ALWAYS(&buf[8] == pstrrstr(&str, PSTR("")));
    PF_ASSERT_ALWAYS_NULL(pstrrstr(&str, PSTR("abca ")));
    PF_ASSERT_ALWAYS_NULL(pstrrstr(&str, PSTR("abcabcabc")));
    PF_ASSERT_ALWAYS_NULL(pstrrstr(NULL, NULL));

    PF_ASSERT_ALWAYS(3 == pstrstrcount(&str, PSTR("ab")));
    PF_ASSERT_ALWAYS(2 == pstrstrcount(PSTR("aaaaa"), PSTR("aa")));
    PF_ASSERT_ALWAYS(0 == pstrstrcount(&str, PSTR("")));
    PF_ASSERT_ALWAYS(0 == pstrstrcount(PSTR(""), PSTR("a")));
    PF_ASSERT_ALWAYS(0 == pstrstrcount(NULL, NULL));
    return 0;
}

int test_pstring_joinsep(int seed, int rep) {
    pstring_t src[3] = { PSTRWRAP("a"), PSTRWRAP(""), PSTRWRAP("c") };
    pstring_t out = { 0 };

    PF_ASSERT_ALWAYS_EQ(pstrjoinsep(&out, NULL, 0, PSTR(", ")), 0);
    PF_ASSERT_ALWAYS(pstrlen(&out) == 0);
    PF_ASSERT_ALWAYS_EQ(pstrjoinsep(&out, src, 1, PSTR(", ")), 0);
    PF_ASSERT_ALWAYS_STR_EQ(pstrbuf(&out), "a");
    PF_ASSERT_ALWAYS_EQ(pstrjoinsep(&out, src, 3, PSTR(", ")), 0);
    PF_ASSERT_ALWAYS_STR_EQ(pstrbuf(&out), "aa, , c");
    PF_ASSERT_ALWAYS_EQ(pstrjoinsep(&out, src, 3, PSTR("")), 0);
    PF_ASSERT_ALWAYS_STR_EQ(pstrbuf(&out), "aa, , cac");
    PF_ASSERT_ALWAYS_EQ(pstrjoinsep(&out, src, 3, NULL), PSTRING_EINVAL);

    pstrfree(&out);
    return 0;
}

int test_pstring_repeat(int seed, int rep) {
    pstring_t out = { 0 };

    PF_ASSERT_ALWAYS_EQ(pstrrepeat(&out, PSTR("ab"), 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrrepeat(&out, PSTR(""), SIZE_MAX), 0);
    PF_ASSERT_ALWAYS(pstrlen(&out) == 0);
    PF_ASSERT_ALWAYS_EQ(pstrrepeat(&out, PSTR("ab"), 3), 0);
    PF_ASSERT_ALWAYS_STR_EQ(pstrbuf(&out), "ababab");
    PF_ASSERT_ALWAYS_EQ(pstrrepeat(&out, &out, 9), 0);
    PF_ASSERT_ALWAYS(pstrlen(&out) == 60);
    PF_ASSERT_ALWAYS(pstrstrcount(&out, PSTR("ab")) == 30);
    PF_ASSERT_ALWAYS_EQ(pstrrepeat(&out, PSTR("ab"), SIZE_MAX), PSTRING_ENOMEM);
    PF_ASSERT_ALWAYS(pstrlen(&out) == 60);

    pstrfree(&out);
    return 0;
}

/* Splits `text` by "::" and writes the tokens to `out` as "[a][b]". */
static void split_all(pstring_t *out, const char *text) {
    pstring_t src, token = { 0 };
    int count = 0;

    pstrclear(out);
    PF_ASSERT_ALWAYS_EQ(pstrwrap(&src, (char *)text, 0, 0), 0);

    while (pstrsplits(&token, &src, "::", 0) == PSTRING_OK) {
        PF_ASSERT_ALWAYS(++count < 10);
        PF_ASSERT_ALWAYS_EQ(pstrfmt(out, "[%P]", &token), 0);
    }
}

int test_pstring_split_empty(int seed, int rep) {
    static const char *const cases[][2] = {
        { "", "[]" },         { "a", "[a]" },         { "::", "[][]" },
        { "::a", "[][a]" },   { "a::", "[a][]" },     { "a::::b", "[a][][b]" },
        { "::::", "[][][]" }, { ":::a:", "[][:a:]" }, { "a::b::", "[a][b][]" },
    };
    pstring_t out = { 0 };

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        split_all(&out, cases[i][0]);
        PF_ASSERT_ALWAYS_STR_EQ(pstrbuf(&out), cases[i][1]);
    }

    pstring_t token = { 0 };
    PF_ASSERT_ALWAYS(
        PSTRING_EINVAL == pstrsplit(&token, PSTR("abc"), PSTR(""))
    );

    /* short strings store their text in the structure */
    pstring_t sso = { 0 };
    PF_ASSERT_ALWAYS_EQ(pstrcats(&sso, ",a", 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrsplits(&token, &sso, ",", 0), 0);
    PF_ASSERT_ALWAYS(pstrlen(&token) == 0);
    PF_ASSERT_ALWAYS_EQ(pstrsplits(&token, &sso, ",", 0), 0);
    PF_ASSERT_ALWAYS(pstrequals(&token, "a", 0));
    PF_ASSERT_ALWAYS(PSTRING_ENOENT == pstrsplits(&token, &sso, ",", 0));
    PF_ASSERT_ALWAYS(pstrequals(&token, "a", 0));

    /* pstrtok skips empty tokens */
    token = (pstring_t) { 0 };
    PF_ASSERT_ALWAYS_EQ(pstrtok(&token, &sso, ","), 0);
    PF_ASSERT_ALWAYS(pstrequals(&token, "a", 0));
    PF_ASSERT_ALWAYS(PSTRING_ENOENT == pstrtok(&token, &sso, ","));

    pstrfree(&out);
    pstrfree(&sso);
    return 0;
}

int test_pstring_insert_remove(int seed, int rep) {
    pstring_t str;

    PF_ASSERT_ALWAYS_EQ(pstrnew(&str, "Hello!", 0, NULL), 0);
    PF_ASSERT_ALWAYS_EQ(pstrinserts(&str, 5, ", world", 0), 0);
    PF_ASSERT_ALWAYS(pstrequals(&str, "Hello, world!", 0));
    PF_ASSERT_ALWAYS_EQ(pstrremove(&str, 5, 12), 0);
    PF_ASSERT_ALWAYS(pstrequals(&str, "Hello!", 0));
    PF_ASSERT_ALWAYS_EQ(pstrinsertc(&str, 5, 3, 'o'), 0);
    PF_ASSERT_ALWAYS(pstrequals(&str, "Helloooo!", 0));

    pstrfree(&str);
    return 0;
}

/* Reference versions of the functions that take sets of characters. Their
   characters are valid UTF-8 sequences, as cpolyfill decodes them, or single
   bytes. */

static size_t ref_len(const char *s, size_t n) {
    uint32_t code;
    int size = pf_utf8_decode(s, n, &code);
    return size > 0 ? (size_t)size : 1;
}

static int ref_member(const char *set, const char *chr, size_t size) {
    /* ASCII bytes are characters of their own, also in `set` */
    if (size == 1 && (unsigned char)*chr < 0x80)
        return *chr != '\0' && strchr(set, *chr) != NULL;

    size_t n = strlen(set);
    for (size_t i = 0; i < n;) {
        size_t k = ref_len(set + i, n - i);
        if (k == size && memcmp(set + i, chr, size) == 0)
            return 1;
        i += k;
    }
    return 0;
}

/* Where the characters of `s` with each membership are, in one pass: the
   first and last one that is (`wanted` 1) or isn't (0) a member, or n. */
typedef struct ref_result {
    size_t first[2], last[2], last_end[2];
} ref_result_t;

static ref_result_t ref_scan(const char *s, size_t n, const char *set) {
    ref_result_t r = { { n, n }, { n, n }, { 0, 0 } };
    for (size_t i = 0; i < n;) {
        size_t k = ref_len(s + i, n - i);
        int member = ref_member(set, s + i, k);
        if (r.first[member] == n)
            r.first[member] = i;
        r.last[member] = i;
        r.last_end[member] = i + k;
        i += k;
    }
    return r;
}

static size_t offset_of(const pstring_t *str, const char *at) {
    return at ? (size_t)(at - pstrbuf(str)) : pstrlen(str);
}

/* Checks every function that takes a set against the reference. */
static void check_set(const char *buf, size_t n, const char *set) {
    pstring_t str;
    PF_ASSERT_ALWAYS_EQ(pstrwrapb(&str, (char *)buf, n, n), 0);
    ref_result_t r = ref_scan(buf, n, set);
    size_t at;

    at = r.first[0];
    PF_ASSERT_ALWAYS(pstrspn(&str, set) == at);
    PF_ASSERT_ALWAYS(offset_of(&str, pstrcpbrk(&str, set)) == at);
    size_t left = at;

    at = r.first[1];
    PF_ASSERT_ALWAYS(pstrcspn(&str, set) == at);
    PF_ASSERT_ALWAYS(offset_of(&str, pstrpbrk(&str, set)) == at);

    at = r.last[0];
    PF_ASSERT_ALWAYS(pstrrspn(&str, set) == (at == n ? n : n - r.last_end[0]));
    PF_ASSERT_ALWAYS(offset_of(&str, pstrrcpbrk(&str, set)) == at);
    size_t right = at == n ? 0 : r.last_end[0];

    at = r.last[1];
    PF_ASSERT_ALWAYS(pstrrcspn(&str, set) == (at == n ? n : n - r.last_end[1]));
    PF_ASSERT_ALWAYS(offset_of(&str, pstrrpbrk(&str, set)) == at);

    pstring_t stripped = str;
    PF_ASSERT_ALWAYS_EQ(pstrlstrip(&stripped, set), 0);
    PF_ASSERT_ALWAYS(pstrbuf(&stripped) == buf + left);
    PF_ASSERT_ALWAYS(pstrlen(&stripped) == n - left);

    stripped = str;
    PF_ASSERT_ALWAYS_EQ(pstrrstrip(&stripped, set), 0);
    PF_ASSERT_ALWAYS(pstrbuf(&stripped) == buf);
    PF_ASSERT_ALWAYS(pstrlen(&stripped) == right);

    stripped = str;
    PF_ASSERT_ALWAYS_EQ(pstrstrip(&stripped, set), 0);
    PF_ASSERT_ALWAYS(pstrbuf(&stripped) == buf + left);
    PF_ASSERT_ALWAYS(pstrlen(&stripped) == (left < right ? right - left : 0));
}

/* Every byte in every position of a vector, against sets of one byte. A byte
   is only found where it is a character of its own. */
int test_pstring_set_bytes(int seed, int rep) {
    char buffer[67];
    pstring_t str;

    PF_ASSERT_ALWAYS_EQ(pstrwrapb(&str, buffer, 67, 67), 0);

    for (int member = 1; member < 256; member++) {
        char set[] = { (char)member, '\0' };

        for (int other = 0; other < 256; other++) {
            size_t at = (size_t)(member + other) % 67;

            if (other == member)
                continue;

            memset(buffer, other, sizeof(buffer));
            PF_ASSERT_ALWAYS_NULL(pstrpbrk(&str, set));
            PF_ASSERT_ALWAYS_NULL(pstrrpbrk(&str, set));

            buffer[at] = (char)member;
            ref_result_t r = ref_scan(buffer, 67, set);
            size_t first = r.first[1], last = r.last[1];
            PF_ASSERT_ALWAYS(offset_of(&str, pstrpbrk(&str, set)) == first);
            PF_ASSERT_ALWAYS(offset_of(&str, pstrrpbrk(&str, set)) == last);
            if (member < 0x80)
                PF_ASSERT_ALWAYS(first == at && last == at);
        }
    }

    return 0;
}

/* Random text made of characters, broken sequences and stray bytes, against
   random sets of the same pieces. */
int test_pstring_set_utf8(int seed, int rep) {
    static const char *pieces[] = {
        "a",
        "b",
        "#",
        " ",
        "\t",
        "\xC3\xA9",
        "\xC3\xA8",
        "\xE2\x82\xAC",
        "\xE2\x80\xA6",
        "\xF0\x9F\x98\x80",
        "\xD0\xB6",
        "\x80",
        "\xA9",
        "\xC3",
        "\xE2\x82",
        "\xF0\x9F\x98",
        "\xFF",
        "\xED\xA0\x80",
    };
    const size_t count = sizeof(pieces) / sizeof(pieces[0]);
    uint32_t state = (uint32_t)seed * 2654435761u + 1;
    char text[512], set[64];

    for (int iteration = 0; iteration < 4000; iteration++) {
        size_t n = 0, s = 0;

        state = state * 1103515245u + 12345u;
        size_t pieces_in_text = (state >> 16) % 120;
        for (size_t i = 0; i < pieces_in_text; i++) {
            state = state * 1103515245u + 12345u;
            const char *piece = pieces[(state >> 16) % count];
            memcpy(text + n, piece, strlen(piece));
            n += strlen(piece);
        }

        state = state * 1103515245u + 12345u;
        size_t pieces_in_set = (state >> 16) % 5;
        for (size_t i = 0; i < pieces_in_set; i++) {
            state = state * 1103515245u + 12345u;
            const char *piece = pieces[(state >> 16) % count];
            memcpy(set + s, piece, strlen(piece));
            s += strlen(piece);
        }
        set[s] = '\0';

        check_set(text, n, set);
    }

    /* a large set, which is cached */
    const char *large = "abcdefghij\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80";
    const char *line = "\xF0\x9F\x98\x80"
                       "abc\xC3\xA8\xC3\xA9#\xE2\x82\xAC";
    check_set(line, strlen(line), large);
    return 0;
}

int test_pstring_set_examples(int seed, int rep) {
    /* parts of characters are not members */
    pstring_t cyrillic = PSTRWRAP(
        "\xD0\x91\xD1\x80\xD0\xB7\xD0\xB0 \xE2\x80\xA6"
    );
    PF_ASSERT_ALWAYS(pstrcspn(&cyrillic, "#\xE2\x80\xA6") == 9);
    PF_ASSERT_ALWAYS(pstrcspn(&cyrillic, "\x80") == pstrlen(&cyrillic));

    /* strip whole characters */
    pstring_t quoted = PSTRWRAP("\xE2\x80\x9E\xC3\xA9\xE2\x80\x9C");
    PF_ASSERT_ALWAYS_EQ(pstrstrip(&quoted, "\xE2\x80\x9E\xE2\x80\x9C"), 0);
    PF_ASSERT_ALWAYS(pstrequals(&quoted, "\xC3\xA9", 0));

    /* a set of ASCII characters never ends inside of a character */
    pstring_t padded = PSTRWRAP(" \xC3\xA9 ");
    PF_ASSERT_ALWAYS(pstrrcpbrk(&padded, " ") == pstrbuf(&padded) + 1);
    PF_ASSERT_ALWAYS(pstrrspn(&padded, " ") == 1);

    /* tokens split at a character outside of ASCII */
    pstring_t src = PSTRWRAP(
        "a\xE2\x80\xA2"
        "b\xE2\x80\xA2\xE2\x80\xA2"
        "c"
    );
    pstring_t token = { 0 };
    const char *expected[] = { "a", "b", "c" };
    for (int i = 0; i < 3; i++) {
        PF_ASSERT_ALWAYS_EQ(pstrtok(&token, &src, "\xE2\x80\xA2"), 0);
        PF_ASSERT_ALWAYS(pstrequals(&token, expected[i], 0));
    }
    PF_ASSERT_ALWAYS_EQ(pstrtok(&token, &src, "\xE2\x80\xA2"), PSTRING_ENOENT);
    return 0;
}

int test_pstring_indent(int seed, int rep) {
    const char *base = "\tHello\n    world!\n\t \n \n    ";
    const char *indent = "  \tHello\n      world!\n  \t \n   \n      ";
    const char *dedent = "Hello\n   world!\n \n\n   ";
    const char *last = "Hello\nworld!\n\n\n";
    pstring_t str;

    PF_ASSERT_ALWAYS_EQ(pstrnew(&str, base, 0, NULL), 0);
    PF_ASSERT_ALWAYS(1 == pstrindent(&str, 0, 2));
    PF_ASSERT_ALWAYS_EQ(pstrindent(&str, 2, 2), 0);
    PF_ASSERT_ALWAYS(pstrequals(&str, indent, 0));
    PF_ASSERT_ALWAYS_EQ(pstrdedent(&str, 3, 2), 0);
    PF_ASSERT_ALWAYS(pstrequals(&str, dedent, 0));
    PF_ASSERT_ALWAYS_EQ(pstrdedent(&str, 0, 2), 0);
    PF_ASSERT_ALWAYS(pstrequals(&str, last, 0));

    pstrclear(&str);
    PF_ASSERT_ALWAYS_EQ(pstrdedent(&str, 0, 2), 0);
    PF_ASSERT_ALWAYS(0 == pstrlen(&str));
    pstrfree(&str);

    /* only blanks and tabs are indentation, so line breaks are kept */
    PF_ASSERT_ALWAYS_EQ(pstrnew(&str, "  a\r\n\r\n \f b", 0, NULL), 0);
    PF_ASSERT_ALWAYS_EQ(pstrdedent(&str, 0, 2), 0);
    PF_ASSERT_ALWAYS(pstrequals(&str, "a\r\n\r\n\f b", 0));
    pstrfree(&str);

    /* the character after a slice isn't touched */
    char buffer[] = "  a\n  b#";
    pstring_t slice;
    PF_ASSERT_ALWAYS_EQ(pstrwrapb(&slice, buffer, 7, 7), 0);
    PF_ASSERT_ALWAYS_EQ(pstrdedent(&slice, 0, 2), 0);
    PF_ASSERT_ALWAYS(pstrequals(&slice, "a\nb", 0));
    PF_ASSERT_ALWAYS('#' == buffer[7] && 'b' == buffer[6]);

    return 0;
}

int test_pstring_distance(int seed, int rep) {
    PF_ASSERT_ALWAYS(3 == pstrdistance(PSTR("ca"), PSTR("abc")));
    PF_ASSERT_ALWAYS(0 == pstrdistance(PSTR("abc"), PSTR("abc")));
    PF_ASSERT_ALWAYS(3 == pstrdistance(PSTR("kitten"), PSTR("sitting")));
    PF_ASSERT_ALWAYS(1 == pstrdistance(PSTR("ab"), PSTR("ba")));
    PF_ASSERT_ALWAYS(1 == pstrdistance(PSTR("abc"), PSTR("acb")));
    PF_ASSERT_ALWAYS(3 == pstrdistance(PSTR("saturday"), PSTR("sunday")));

    /* characters, not bytes */
    PF_ASSERT_ALWAYS(1 == pstrdistance(PSTR("\xC4\x8D" "aj"), PSTR("caj")));
    PF_ASSERT_ALWAYS(1 == pstrdistance(PSTR("\xC4\x8D"), PSTR("\xC4\x87")));
    PF_ASSERT_ALWAYS(
        1 == pstrdistance(PSTR("\xE6\x97\xA5\xE6\x9C\xAC"), PSTR("\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E"))
    );
    PF_ASSERT_ALWAYS(1 == pstrdistance(PSTR("\xC3\xA9" "a"), PSTR("a\xC3\xA9")));
    PF_ASSERT_ALWAYS(2 == pstrdistance(PSTR(""), PSTR("\xF0\x9F\x98\x80\xC3\xA9")));

    /* invalid bytes are characters of their own */
    PF_ASSERT_ALWAYS(1 == pstrdistance(PSTR("\xFF"), PSTR("\xFE")));
    PF_ASSERT_ALWAYS(2 == pstrdistance(PSTR("\xE2\x82"), PSTR("")));

    /* long strings are measured on the heap */
    pstring_t a = { 0 }, b = { 0 };
    for (int i = 0; i < 300; i++) {
        PF_ASSERT_ALWAYS_EQ(pstrcats(&a, "\xD0\xB6", 0), 0);
        PF_ASSERT_ALWAYS_EQ(pstrcats(&b, i == 150 ? "x" : "\xD0\xB6", 0), 0);
    }
    PF_ASSERT_ALWAYS(1 == pstrdistance(&a, &b));
    PF_ASSERT_ALWAYS(300 == pstrdistance(&a, PSTR("")));
    pstrfree(&a);
    pstrfree(&b);
    PF_ASSERT_ALWAYS_EQ(pstrdistance(NULL, &a), PSTRING_EINVAL);

    return 0;
}

/* Ignores everything except for the first character. */
static int compare_first(const pstring_t *left, const pstring_t *right) {
    return pstrget(left, 0) - pstrget(right, 0);
}

int test_pstring_array(int seed, int rep) {
    pstrarray_t array = { 0 };
    pstring_t owned = { 0 }, joined = { 0 };

    PF_ASSERT_ALWAYS_EQ(pstrcats(&owned, t_long, 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrarray_push(&array, &owned), 0);
    PF_ASSERT_ALWAYS(pstrbuf(&array.items[0]) == pstrbuf(&owned));
    PF_ASSERT_ALWAYS_EQ(pstrarray_push(&array, PSTR("slice")), 0);
    PF_ASSERT_ALWAYS(!pstrowned(&array.items[1]));

    PF_ASSERT_ALWAYS_EQ(pstrarray_adds(&array, "copy", 0), 0);
    PF_ASSERT_ALWAYS(pstrowned(&array.items[2]));
    for (int i = 0; i < 20; i++)
        PF_ASSERT_ALWAYS_EQ(pstrarray_add(&array, &array.items[2]), 0);
    PF_ASSERT_ALWAYS(array.length == 23);
    PF_ASSERT_ALWAYS(pstrequals(&array.items[22], "copy", 0));

    PF_ASSERT_ALWAYS(&array.items[2] == pstrarray_find(&array, PSTR("copy")));
    PF_ASSERT_ALWAYS_NULL(pstrarray_find(&array, PSTR("missing")));
    pstrarray_free(&array);

    PF_ASSERT_ALWAYS_EQ(
        pstrarray_split(&array, PSTR("b2,a1,,b1,c,a2,"), PSTR(",")), 0
    );
    PF_ASSERT_ALWAYS(array.length == 7);
    PF_ASSERT_ALWAYS_EQ(pstrarray_sort(&array, compare_first), 0);
    PF_ASSERT_ALWAYS_EQ(
        pstrjoinsep(&joined, array.items, array.length, PSTR(",")), 0
    );
    PF_ASSERT_ALWAYS_STR_EQ(pstrbuf(&joined), ",,a1,a2,b2,b1,c");

    pstrclear(&joined);
    PF_ASSERT_ALWAYS_EQ(pstrarray_sort(&array, NULL), 0);
    PF_ASSERT_ALWAYS_EQ(
        pstrjoinsep(&joined, array.items, array.length, PSTR(",")), 0
    );
    PF_ASSERT_ALWAYS_STR_EQ(pstrbuf(&joined), ",,a1,a2,b1,b2,c");
    pstrarray_free(&array);

    /* a buffer that can't grow */
    pstring_t items[2];
    pstrarray_t fixed = { .items = items, .capacity = 2 };
    PF_ASSERT_ALWAYS_EQ(
        pstrarray_split(&fixed, PSTR("a,b,c"), PSTR(",")), PSTRING_ERANGE
    );
    PF_ASSERT_ALWAYS(fixed.length == 0);
    PF_ASSERT_ALWAYS_EQ(pstrarray_split(&fixed, PSTR("a,b"), PSTR(",")), 0);
    PF_ASSERT_ALWAYS_EQ(pstrarray_push(&fixed, PSTR("c")), PSTRING_ERANGE);
    PF_ASSERT_ALWAYS(fixed.length == 2);
    pstrarray_free(&fixed);

    PF_ASSERT_ALWAYS_EQ(pstrarray_reserve(NULL, 1), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrarray_reserve(&array, SIZE_MAX), PSTRING_ENOMEM);

    pstrfree(&joined);
    return 0;
}

/* Joins `array` with commas into a buffer that the next call reuses. */
static const char *joined_items(const pstrarray_t *array) {
    static pstring_t joined;
    pstrclear(&joined);
    PF_ASSERT_ALWAYS_EQ(
        pstrjoinsep(&joined, array->items, array->length, PSTR(",")), 0
    );
    return pstrbuf(&joined);
}

int test_pstring_array_edit(int seed, int rep) {
    pstrarray_t array = { 0 };
    pstring_t owned = { 0 }, str;

    /* insert at the end, the start and the middle */
    PF_ASSERT_ALWAYS_EQ(pstrarray_insert(&array, 0, PSTR("c")), 0);
    PF_ASSERT_ALWAYS_EQ(pstrarray_insert(&array, 1, PSTR("e")), 0);
    PF_ASSERT_ALWAYS_EQ(pstrarray_insert(&array, 0, PSTR("a")), 0);
    PF_ASSERT_ALWAYS_EQ(pstrcats(&owned, "d", 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrarray_insert(&array, 2, &owned), 0);
    PF_ASSERT_ALWAYS(pstrowned(&array.items[2]));
    PF_ASSERT_ALWAYS_STR_EQ(joined_items(&array), "a,c,d,e");
    PF_ASSERT_ALWAYS_EQ(pstrarray_insert(&array, 5, PSTR("x")), PSTRING_EINVAL);

    /* an item of the array itself, while the array grows */
    for (int i = 0; i < 20; i++)
        PF_ASSERT_ALWAYS_EQ(pstrarray_insert(&array, 1, &array.items[0]), 0);
    PF_ASSERT_ALWAYS(array.length == 24);
    PF_ASSERT_ALWAYS_EQ(pstrarray_remove(&array, 1, 20), 0);
    PF_ASSERT_ALWAYS_STR_EQ(joined_items(&array), "a,c,d,e");

    /* frees the owned string */
    PF_ASSERT_ALWAYS_EQ(pstrarray_remove(&array, 2, 1), 0);
    PF_ASSERT_ALWAYS_STR_EQ(joined_items(&array), "a,c,e");
    PF_ASSERT_ALWAYS_EQ(pstrarray_remove(&array, 3, 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrarray_remove(&array, 2, 2), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrarray_remove(&array, 4, 0), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrarray_remove(&array, 1, SIZE_MAX), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(array.length == 3);

    PF_ASSERT_ALWAYS_EQ(pstrarray_adds(&array, "f", 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrarray_pop(&array, &str), 0);
    PF_ASSERT_ALWAYS(pstrowned(&str) && pstrequals(&str, "f", 0));
    pstrfree(&str);
    PF_ASSERT_ALWAYS_EQ(pstrarray_pop(&array, NULL), 0);
    PF_ASSERT_ALWAYS_EQ(pstrarray_pop(&array, &str), 0);
    PF_ASSERT_ALWAYS(pstrequals(&str, "c", 0));
    PF_ASSERT_ALWAYS_EQ(pstrarray_pop(&array, &str), 0);
    PF_ASSERT_ALWAYS_EQ(pstrarray_pop(&array, &str), PSTRING_ENOENT);
    PF_ASSERT_ALWAYS_EQ(pstrarray_pop(NULL, &str), PSTRING_EINVAL);
    pstrarray_free(&array);

    /* a buffer that can't grow */
    pstring_t items[2];
    pstrarray_t fixed = { .items = items, .capacity = 2 };
    PF_ASSERT_ALWAYS_EQ(pstrarray_insert(&fixed, 0, PSTR("b")), 0);
    PF_ASSERT_ALWAYS_EQ(pstrarray_insert(&fixed, 0, PSTR("a")), 0);
    PF_ASSERT_ALWAYS_EQ(pstrarray_insert(&fixed, 0, PSTR("c")), PSTRING_ERANGE);
    PF_ASSERT_ALWAYS_STR_EQ(joined_items(&fixed), "a,b");
    pstrarray_free(&fixed);

    PF_ASSERT_ALWAYS_EQ(pstrarray_insert(NULL, 0, PSTR("a")), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrarray_insert(&array, 0, NULL), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrarray_remove(NULL, 0, 0), PSTRING_EINVAL);
    return 0;
}

int test_pstring_array_bsearch(int seed, int rep) {
    pstrarray_t array = { 0 };
    size_t index = SIZE_MAX;

    PF_ASSERT_ALWAYS_EQ(
        pstrarray_bsearch(&array, PSTR("a"), NULL, &index), PSTRING_FALSE
    );
    PF_ASSERT_ALWAYS(index == 0);

    PF_ASSERT_ALWAYS_EQ(
        pstrarray_split(&array, PSTR("b,d,d,d,f"), PSTR(",")), 0
    );

    static const struct {
        const char *str;
        int found;
        size_t index;
    } cases[] = {
        { "a", PSTRING_FALSE, 0 }, { "b", PSTRING_TRUE, 0 },
        { "c", PSTRING_FALSE, 1 }, { "d", PSTRING_TRUE, 1 },
        { "e", PSTRING_FALSE, 4 }, { "f", PSTRING_TRUE, 4 },
        { "g", PSTRING_FALSE, 5 },
    };

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        pstring_t str;
        pstrwrap(&str, (char *)cases[i].str, 0, 0);
        PF_ASSERT_ALWAYS_EQ(
            pstrarray_bsearch(&array, &str, NULL, &index), cases[i].found
        );
        PF_ASSERT_ALWAYS(index == cases[i].index);
    }

    PF_ASSERT_ALWAYS_EQ(
        pstrarray_bsearch(&array, PSTR("d"), NULL, NULL), PSTRING_TRUE
    );
    pstrarray_free(&array);

    /* with a comparison function, inserting the names that aren't there */
    const char *names[] = { "b1", "a1", "c1", "d1", "a2" };
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        pstring_t name;
        pstrwrap(&name, (char *)names[i], 0, 0);
        if (pstrarray_bsearch(&array, &name, compare_first, &index)
            == PSTRING_FALSE)
            PF_ASSERT_ALWAYS_EQ(pstrarray_insert(&array, index, &name), 0);
    }
    PF_ASSERT_ALWAYS_STR_EQ(joined_items(&array), "a1,b1,c1,d1");
    pstrarray_free(&array);

    PF_ASSERT_ALWAYS_EQ(
        pstrarray_bsearch(NULL, PSTR("a"), NULL, NULL), PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS_EQ(
        pstrarray_bsearch(&array, NULL, NULL, NULL), PSTRING_EINVAL
    );
    return 0;
}

/* The version in the header has to be changed together with meson.build. */
int test_pstring_version(int seed, int rep) {
    int major = 0, minor = 0, patch = 0;
    sscanf(PSTRING_TEST_VERSION, "%d.%d.%d", &major, &minor, &patch);

    PF_ASSERT_ALWAYS_EQ(PSTRING_VERSION_MAJOR, major);
    PF_ASSERT_ALWAYS_EQ(PSTRING_VERSION_MINOR, minor);
    PF_ASSERT_ALWAYS_EQ(PSTRING_VERSION_PATCH, patch);
    PF_ASSERT_ALWAYS_EQ(pstrversion(), major * 10000 + minor * 100 + patch);
    return 0;
}

/* Leaves freed blocks filled with something other than zeros. */
static void dirty_heap(void) {
    pstring_t blocks[8];
    for (size_t i = 0; i < 8; i++) {
        PF_ASSERT_ALWAYS_EQ(pstralloc(&blocks[i], 32 * (i + 1), NULL), 0);
        memset(pstrbuf(&blocks[i]), 'Z', pstrcap(&blocks[i]));
    }
    for (size_t i = 0; i < 8; i++)
        pstrfree(&blocks[i]);
}

int test_pstring_terminated(int seed, int rep) {
    pstring_t str;

    /* both inline and allocated */
    for (size_t size = 0; size <= 256; size += 32) {
        dirty_heap();
        memset(&str, 'Z', sizeof(str));
        PF_ASSERT_ALWAYS_EQ(pstralloc(&str, size, NULL), 0);
        PF_ASSERT_ALWAYS_EQ(strlen(pstrbuf(&str)), 0);
        pstrfree(&str);
    }

    /* a full inline string moves to the heap */
    str = (pstring_t) { 0 };
    PF_ASSERT_ALWAYS_EQ(pstrinsertc(&str, 0, PSTRING_SSO_SIZE, 'a'), 0);
    PF_ASSERT_ALWAYS(pstrsso(&str));
    dirty_heap();
    PF_ASSERT_ALWAYS_EQ(pstrreserve(&str, 1), 0);
    PF_ASSERT_ALWAYS(!pstrsso(&str));
    PF_ASSERT_ALWAYS_EQ(strlen(pstrbuf(&str)), PSTRING_SSO_SIZE);
    pstrfree(&str);
    return 0;
}

int test_pstring_buffers(int seed, int rep) {
    static const char raw[] = { 'a', 'b', '\0', 'c' };
    pstring_t str = { 0 };

    PF_ASSERT_ALWAYS_EQ(pstrnewb(&str, raw, 4, NULL), 0);
    PF_ASSERT_ALWAYS(pstrlen(&str) == 4 && 0 == pstrcmpb(&str, raw, 4));
    PF_ASSERT_ALWAYS(pstrcmpb(&str, raw, 2) > 0);
    PF_ASSERT_ALWAYS(pstrcmpb(&str, raw, 0) > 0);
    PF_ASSERT_ALWAYS(0 == pstrcmpb(PSTR(""), raw, 0));
    PF_ASSERT_ALWAYS(0 == pstrcmpb(PSTR(""), NULL, 0));
    pstrfree(&str);

    /* zero means empty, instead of using `strlen` */
    PF_ASSERT_ALWAYS_EQ(pstrnewb(&str, raw, 0, NULL), 0);
    PF_ASSERT_ALWAYS(pstrlen(&str) == 0 && pstrowned(&str));
    PF_ASSERT_ALWAYS_EQ(pstrnewb(&str, NULL, 0, NULL), 0);
    PF_ASSERT_ALWAYS_EQ(pstrrcatb(&str, raw, 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrrcatb(&str, NULL, 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrinsertb(&str, 0, raw, 0), 0);
    PF_ASSERT_ALWAYS(pstrlen(&str) == 0);

    PF_ASSERT_ALWAYS_EQ(pstrrcatb(&str, "yz", 1), 0);
    PF_ASSERT_ALWAYS_EQ(pstrrcatb(&str, "xy", 1), 0);
    PF_ASSERT_ALWAYS_EQ(pstrinsertb(&str, 1, raw, 2), 0);
    PF_ASSERT_ALWAYS(pstrequals(&str, "xaby", 0));

    PF_ASSERT_ALWAYS_EQ(pstrnewb(&str, NULL, 1, NULL), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrrcatb(&str, NULL, 1), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrinsertb(&str, 0, NULL, 1), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrinsertb(&str, 9, raw, 0), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrequals(&str, "xaby", 0));
    pstrfree(&str);
    return 0;
}

int test_pstring_null(int seed, int rep) {
    pstring_t str = { 0 };

    PF_ASSERT_ALWAYS_EQ(pstrcats(&str, "text", 0), 0);
    PF_ASSERT_ALWAYS(!pstrequals(&str, NULL, 0));
    PF_ASSERT_ALWAYS(!pstrequalb(&str, NULL, 0));
    PF_ASSERT_ALWAYS(pstrequalb(PSTR(""), NULL, 0));
    PF_ASSERT_ALWAYS_EQ(pstrcmps(&str, NULL, 0), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrcats(&str, NULL, 0), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrrcats(&str, NULL, 0), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrinserts(&str, 1, NULL, 0), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrequals(&str, "text", 0));
    pstrfree(&str);
    return 0;
}

int test_pstring_drop(int seed, int rep) {
    pstring_t str = PSTRWRAP("[text];");
    pstring_t owned = { 0 };

    PF_ASSERT_ALWAYS_EQ(pstrdrop(&str, 1, 2), 0);
    PF_ASSERT_ALWAYS(pstrequals(&str, "text", 0));
    PF_ASSERT_ALWAYS_EQ(pstrldrop(&str, 1), 0);
    PF_ASSERT_ALWAYS(pstrequals(&str, "ext", 0));
    PF_ASSERT_ALWAYS_EQ(pstrrdrop(&str, 1), 0);
    PF_ASSERT_ALWAYS(pstrequals(&str, "ex", 0));
    PF_ASSERT_ALWAYS_EQ(pstrdrop(&str, 0, 0), 0);
    PF_ASSERT_ALWAYS(pstrequals(&str, "ex", 0));

    /* more than there is */
    pstring_t copy = str;
    PF_ASSERT_ALWAYS_EQ(pstrdrop(&copy, 1, 2), 0);
    PF_ASSERT_ALWAYS(pstrlen(&copy) == 0);
    copy = str;
    PF_ASSERT_ALWAYS_EQ(pstrldrop(&copy, (size_t)-1), 0);
    PF_ASSERT_ALWAYS(pstrlen(&copy) == 0 && pstrbuf(&copy) == pstrend(&str));
    copy = str;
    PF_ASSERT_ALWAYS_EQ(pstrrdrop(&copy, (size_t)-1), 0);
    PF_ASSERT_ALWAYS(pstrlen(&copy) == 0 && pstrbuf(&copy) == pstrbuf(&str));

    /* only for slices */
    PF_ASSERT_ALWAYS_EQ(pstrcats(&owned, "text", 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrldrop(&owned, 1), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrequals(&owned, "text", 0));
    pstrfree(&owned);
    return 0;
}

static int nat_sign(int value) { return (value > 0) - (value < 0); }

#define NAT(fn, a, b) nat_sign(fn(PSTR(a), PSTR(b)))

int test_pstring_caseequal_ascii(int seed, int rep) {
    PF_ASSERT_ALWAYS(pstrcaseequal_ascii(PSTR("Host"), PSTR("hOST")));
    PF_ASSERT_ALWAYS(!pstrcaseequal_ascii(PSTR("Host"), PSTR("Hosts")));
    PF_ASSERT_ALWAYS(!pstrcaseequal_ascii(PSTR("Host"), PSTR("Most")));
    PF_ASSERT_ALWAYS(pstrcaseequal_ascii(PSTR(""), PSTR("")));

    /* null characters don't end the comparison */
    PF_ASSERT_ALWAYS(pstrcaseequal_ascii(PSTR("a\0B"), PSTR("A\0b")));
    PF_ASSERT_ALWAYS(!pstrcaseequal_ascii(PSTR("a\0b"), PSTR("a\0c")));

    /* the Kelvin sign and other letters are not folded */
    PF_ASSERT_ALWAYS(!pstrcaseequals_ascii(PSTR("\xE2\x84\xAA"), "k", 0));
    PF_ASSERT_ALWAYS(!pstrcaseequals_ascii(PSTR("Ž"), "ž", 0));

    /* exactly the letters are folded */
    for (int i = 0; i < 256; i++) {
        for (int j = 0; j < 256; j++) {
            char l = (char)i, r = (char)j;
            int li = i >= 'A' && i <= 'Z' ? i + 32 : i;
            int ri = j >= 'A' && j <= 'Z' ? j + 32 : j;
            pstring_t left;
            PF_ASSERT_ALWAYS_EQ(pstrwrapb(&left, &l, 1, 1), 0);
            PF_ASSERT_ALWAYS_EQ(pstrcaseequalb_ascii(&left, &r, 1), li == ri);
        }
    }

    PF_ASSERT_ALWAYS(pstrcaseequals_ascii(PSTR("GZIP"), "gzip", 0));
    PF_ASSERT_ALWAYS(pstrcaseequals_ascii(PSTR("GZIP"), "gzip, br", 4));
    PF_ASSERT_ALWAYS(pstrcaseequalb_ascii(PSTR("GZIP"), "gzip, br", 4));
    PF_ASSERT_ALWAYS(!pstrcaseequalb_ascii(PSTR("GZIP"), "gzip", 0));
    PF_ASSERT_ALWAYS(pstrcaseequalb_ascii(PSTR(""), "gzip", 0));
    PF_ASSERT_ALWAYS(pstrcaseequalb_ascii(PSTR(""), NULL, 0));
    PF_ASSERT_ALWAYS(!pstrcaseequals_ascii(PSTR("a"), NULL, 0));
    PF_ASSERT_ALWAYS(!pstrcaseequalb_ascii(PSTR("a"), NULL, 1));
    return 0;
}

int test_pstring_natcmp(int seed, int rep) {
    PF_ASSERT_ALWAYS(NAT(pstrnatcmp, "file2", "file10") < 0);
    PF_ASSERT_ALWAYS(NAT(pstrnatcmp, "file10", "file2") > 0);
    PF_ASSERT_ALWAYS(NAT(pstrnatcmp, "file10", "file10") == 0);
    PF_ASSERT_ALWAYS(NAT(pstrnatcmp, "a1b2", "a1b10") < 0);
    PF_ASSERT_ALWAYS(NAT(pstrnatcmp, "x9y", "x10") < 0);
    PF_ASSERT_ALWAYS(NAT(pstrnatcmp, "", "") == 0);
    PF_ASSERT_ALWAYS(NAT(pstrnatcmp, "", "a") < 0);
    PF_ASSERT_ALWAYS(NAT(pstrnatcmp, "a", "a1") < 0);
    PF_ASSERT_ALWAYS(NAT(pstrnatcmp, "1", "a") < 0);
    PF_ASSERT_ALWAYS(NAT(pstrnatcmp, "B", "a") < 0);

    /* longer than any integer type */
    PF_ASSERT_ALWAYS(
        NAT(pstrnatcmp, "v99999999999999999999999", "v100000000000000000000000")
        < 0
    );

    /* leading zeros only break ties, so the order stays total */
    PF_ASSERT_ALWAYS(NAT(pstrnatcmp, "a007b", "a7c") < 0);
    PF_ASSERT_ALWAYS(NAT(pstrnatcmp, "a007", "a8") < 0);
    PF_ASSERT_ALWAYS(NAT(pstrnatcmp, "a007", "a7") != 0);
    PF_ASSERT_ALWAYS(
        NAT(pstrnatcmp, "a007", "a7") == -NAT(pstrnatcmp, "a7", "a007")
    );
    PF_ASSERT_ALWAYS(NAT(pstrnatcmp, "0", "00") != 0);
    PF_ASSERT_ALWAYS(NAT(pstrnatcmp, "x0", "x") > 0);

    /* case */
    PF_ASSERT_ALWAYS(NAT(pstrnatcasecmp, "B", "a") > 0);
    PF_ASSERT_ALWAYS(NAT(pstrnatcasecmp, "File2", "file10") < 0);
    PF_ASSERT_ALWAYS(NAT(pstrnatcasecmp, "FILE", "file") != 0);
    PF_ASSERT_ALWAYS(NAT(pstrnatcasecmp, "abc", "abc") == 0);
    PF_ASSERT_ALWAYS(
        NAT(pstrnatcasecmp, "FILE", "file")
        == -NAT(pstrnatcasecmp, "file", "FILE")
    );

    /* sorting */
    const char *names[] = { "a10", "b", "a2", "A1", "a1" };
    const char *sorted[] = { "A1", "a1", "a2", "a10", "b" };
    pstrarray_t array = { 0 };
    for (size_t i = 0; i < 5; i++)
        PF_ASSERT_ALWAYS_EQ(pstrarray_adds(&array, names[i], 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrarray_sort(&array, pstrnatcasecmp), 0);
    for (size_t i = 0; i < 5; i++)
        PF_ASSERT_ALWAYS(pstrequals(&array.items[i], sorted[i], 0));
    pstrarray_free(&array);
    return 0;
}

static size_t ref_chr(const char *s, size_t n, char c, int back) {
    for (size_t k = 0; k < n; k++) {
        size_t i = back ? n - 1 - k : k;
        if (s[i] == c)
            return i;
    }
    return n;
}

/* Each length goes through the 4-vector loops, single vectors, the vector
   that overlaps the end and the scalar code, and each position of the
   interesting byte lands in all of them. */
static void check_simd(
    char *buf, size_t n, const char *small, const char *big
) {
    pstring_t str;
    pstrwrapb(&str, buf, n, n);
    const char *sets[] = {
        small,
        big,
        "#\xE2\x82\xAC\xC3\xA9",
        "#\xE2\x82\xAC\xC3\xA9"
        "abcdefghijklmnopqrstuvwxyz0123456789",
    };

    for (int k = 0; k < 4; k++)
        check_set(buf, n, sets[k]);

    PF_ASSERT_ALWAYS(
        offset_of(&str, pstrchr(&str, '#')) == ref_chr(buf, n, '#', 0)
    );
    PF_ASSERT_ALWAYS(
        offset_of(&str, pstrrchr(&str, '#')) == ref_chr(buf, n, '#', 1)
    );
    PF_ASSERT_ALWAYS(
        offset_of(&str, pstrrchr(&str, '\xE9')) == ref_chr(buf, n, '\xE9', 1)
    );

    size_t codes = 0;
    for (size_t i = 0; i < n; i++)
        codes += ((unsigned char)buf[i] & 0xC0) != 0x80;
    if (pstrisutf8(&str))
        PF_ASSERT_ALWAYS(pstrcount(&str) == codes);
}

static int test_pstring_simd(int seed, int rep) {
    static char buf[256], copy[256];
    const char *small = "#\xE9";
    const char *big = "#\xE9" "abcdefghijklmnopqrstuvwxyz0123456789";

    for (size_t n = 0; n <= 200; n++) {
        /* letters, with one '#', one 2-byte or one 3-byte character at each
           position */
        for (size_t at = 0; at <= n; at++) {
            for (size_t i = 0; i < n; i++)
                buf[i] = (char)('a' + i % 26);
            if (at < n)
                buf[at] = '#';
            check_simd(buf, n, small, big);

            if (at + 1 < n) {
                buf[at] = '\xC3';
                buf[at + 1] = '\xA9';
                check_simd(buf, n, small, big);
            }

            if (at + 2 < n) {
                buf[at] = '\xE2';
                buf[at + 1] = '\x82';
                buf[at + 2] = '\xAC';
                check_simd(buf, n, small, big);
            }
        }

        /* comparisons that differ at each position */
        for (size_t i = 0; i < n; i++)
            buf[i] = copy[i] = (char)('a' + i % 26);
        pstring_t a, b;
        pstrwrapb(&a, buf, n, n);
        pstrwrapb(&b, copy, n, n);
        PF_ASSERT_ALWAYS(pstrequal(&a, &b) && pstrcmp(&a, &b) == 0);
        for (size_t at = 0; at < n; at++) {
            copy[at] = '\xF0';
            PF_ASSERT_ALWAYS(!pstrequal(&a, &b) && pstrcmp(&a, &b) < 0 && pstrcmp(&b, &a) > 0);
            copy[at] = buf[at];
        }
        if (n > 0) {
            pstring_t shorter;
            pstrwrapb(&shorter, buf, n - 1, n - 1);
            PF_ASSERT_ALWAYS(pstrcmp(&shorter, &a) < 0 && pstrcmp(&a, &shorter) > 0);
        }

#ifndef PSTRING_NO_UNICODE_TABLES
        /* case conversion of every length */
        pstring_t owned = { 0 };
        for (size_t i = 0; i < n; i++)
            buf[i] = (char)((i & 1 ? 'A' : 'a') + i % 26);
        PF_ASSERT_ALWAYS_EQ(pstrnewb(&owned, buf, n, NULL), 0);
        PF_ASSERT_ALWAYS_EQ(pstrtoupper(&owned), 0);
        for (size_t i = 0; i < n; i++)
            PF_ASSERT_ALWAYS(pstrget(&owned, i) == (char)('A' + i % 26));
        PF_ASSERT_ALWAYS_EQ(pstrtolower(&owned), 0);
        for (size_t i = 0; i < n; i++)
            PF_ASSERT_ALWAYS(pstrget(&owned, i) == (char)('a' + i % 26));
        pstrfree(&owned);
#endif
    }

    /* the cache of large sets must notice a different set of the same length */
    pstring_t text = PSTRWRAP("abcdefghij#");
    PF_ASSERT_ALWAYS(pstrspn(&text, "abcdefghijklmnop") == 10);
    PF_ASSERT_ALWAYS(pstrspn(&text, "abcdefghijklmnoq") == 10);
    PF_ASSERT_ALWAYS(pstrspn(&text, "bcdefghijklmnopq") == 0);
    char mutable_set[] = "abcdefghijklmnop";
    PF_ASSERT_ALWAYS(pstrspn(&text, mutable_set) == 10);
    mutable_set[0] = 'z';
    PF_ASSERT_ALWAYS(pstrspn(&text, mutable_set) == 0);
    return 0;
}

const pf_test_t suite_pstring[] = {
    { test_pstring_new, "/pstring/new" },
    { test_pstring_alloc, "/pstring/alloc" },
    { test_pstring_wrap_slice, "/pstring/wrap_slice" },
    { test_pstring_buffers, "/pstring/buffers" },
    { test_pstring_null, "/pstring/null" },
    { test_pstring_drop, "/pstring/drop" },
    { test_pstring_resize, "/pstring/resize" },
    { test_pstring_compare, "/pstring/compare" },
    { test_pstring_caseequal_ascii, "/pstring/caseequal_ascii" },
    { test_pstring_natcmp, "/pstring/natcmp" },
    { test_pstring_concat, "/pstring/concat" },
    { test_pstring_join, "/pstring/join" },
    { test_pstring_copy, "/pstring/copy" },
    { test_pstring_chr, "/pstring/chr" },
    { test_pstring_span, "/pstring/span" },
    { test_pstring_simd, "/pstring/simd" },
    { test_pstring_breakset, "/pstring/breakset" },
    { test_pstring_strip, "/pstring/strip" },
    { test_pstring_stripfn, "/pstring/stripfn" },
    { test_pstring_substring, "/pstring/substring" },
    { test_pstring_rsubstring, "/pstring/rsubstring" },
    { test_pstring_joinsep, "/pstring/joinsep" },
    { test_pstring_repeat, "/pstring/repeat" },
    { test_pstring_replace, "/pstring/replace" },
    { test_pstring_split, "/pstring/split" },
    { test_pstring_split_empty, "/pstring/split_empty" },
    { test_pstring_insert_remove, "/pstring/insert_remove" },
    { test_pstring_set_bytes, "/pstring/set_bytes" },
    { test_pstring_set_utf8, "/pstring/set_utf8" },
    { test_pstring_set_examples, "/pstring/set_examples" },
    { test_pstring_indent, "/pstring/indent" },
    { test_pstring_distance, "/pstring/distance" },
    { test_pstring_array, "/pstring/array" },
    { test_pstring_array_edit, "/pstring/array_edit" },
    { test_pstring_array_bsearch, "/pstring/array_bsearch" },
    { test_pstring_terminated, "/pstring/terminated" },
    { test_pstring_version, "/pstring/version" },
    { 0 },
};
