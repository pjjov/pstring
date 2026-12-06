/*  pstring - fully-featured string library for C

    Copyright 2025-2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include <cpolyfill/assert.h>
#include <cpolyfill/test.h>
#include <limits.h>

#include <pstring/encoding.h>
#include <pstring/pstring.h>

#define TEST_ENCODING(fn, from, to)                             \
    pstr__setlen(&dst, 0);                                      \
    PF_ASSERT_ALWAYS_EQ(fn(&dst, &PSTRWRAP(from)), 0);          \
    PF_ASSERT_ALWAYS(pstrlen(&dst) == sizeof(to) - 1);          \
    PF_ASSERT_ALWAYS_MEM_EQ(pstrbuf(&dst), to, sizeof(to) - 1);

int test_encoding_hex(int seed, int rep) {
    pstring_t dst = { 0 };

    TEST_ENCODING(pstrenc_hex, "abcdefg!", "6162636465666721");
    TEST_ENCODING(pstrdec_hex, "6162636465666721", "abcdefg!");
    TEST_ENCODING(pstrenc_hex, "", "");
    TEST_ENCODING(pstrdec_hex, "", "");

    PF_ASSERT_ALWAYS(PSTRING_EDECODE == pstrdec_hex(&dst, &PSTRWRAP("ABCDE")));
    PF_ASSERT_ALWAYS(PSTRING_EINVAL == pstrenc_hex(NULL, NULL));
    PF_ASSERT_ALWAYS(PSTRING_EINVAL == pstrdec_hex(NULL, NULL));

    pstrfree(&dst);
    return 0;
}

int test_encoding_url(int seed, int rep) {
    pstring_t dst = { 0 };

    TEST_ENCODING(pstrenc_url, "abcd $-hello_'", "abcd%20%24-hello_%27");
    TEST_ENCODING(pstrenc_url, "\x00\x01\x21\x7F", "%00%01%21%7F");
    TEST_ENCODING(pstrenc_url, "", "");
    TEST_ENCODING(pstrdec_url, "abcd%20%24-hello_%27", "abcd $-hello_'");
    TEST_ENCODING(pstrdec_url, "%00%01%21%7F%61", "\x00\x01\x21\x7F\x61");
    TEST_ENCODING(pstrdec_url, "abcd%20%24-hello_%27%a", "abcd $-hello_'%a");
    TEST_ENCODING(pstrdec_url, "%20", " ");
    TEST_ENCODING(pstrdec_url, "", "");

    PF_ASSERT_ALWAYS(PSTRING_EDECODE == pstrdec_url(&dst, &PSTRWRAP("%ZY")));
    PF_ASSERT_ALWAYS(PSTRING_EINVAL == pstrenc_url(NULL, NULL));
    PF_ASSERT_ALWAYS(PSTRING_EINVAL == pstrdec_url(NULL, NULL));

    pstrfree(&dst);
    return 0;
}

int test_encoding_base64(int seed, int rep) {
    pstring_t dst = { 0 };

    TEST_ENCODING(pstrenc_base64, "abcd $-hello_'", "YWJjZCAkLWhlbGxvXyc=");
    TEST_ENCODING(pstrdec_base64, "YWJjZCAkLWhlbGxvXyc=", "abcd $-hello_'");
    TEST_ENCODING(pstrenc_base64, "~~~", "fn5+");
    TEST_ENCODING(pstrdec_base64, "fn5+", "~~~");
    TEST_ENCODING(pstrenc_base64, "", "");
    TEST_ENCODING(pstrdec_base64, "", "");

    TEST_ENCODING(pstrenc_base64url, "abcd $-hello_'", "YWJjZCAkLWhlbGxvXyc=");
    TEST_ENCODING(pstrdec_base64url, "YWJjZCAkLWhlbGxvXyc=", "abcd $-hello_'");
    TEST_ENCODING(pstrenc_base64url, "~~~", "fn5-");
    TEST_ENCODING(pstrdec_base64url, "fn5-", "~~~");
    TEST_ENCODING(pstrenc_base64url, "", "");
    TEST_ENCODING(pstrdec_base64url, "", "");

    PF_ASSERT_ALWAYS(PSTRING_EINVAL == pstrenc_base64(NULL, NULL));
    PF_ASSERT_ALWAYS(PSTRING_EINVAL == pstrdec_base64(NULL, NULL));
    PF_ASSERT_ALWAYS(PSTRING_EINVAL == pstrenc_base64url(NULL, NULL));
    PF_ASSERT_ALWAYS(PSTRING_EINVAL == pstrdec_base64url(NULL, NULL));
    PF_ASSERT_ALWAYS(PSTRING_EINVAL == pstrenc_base64table(NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(PSTRING_EINVAL == pstrdec_base64table(NULL, NULL, NULL));

    PF_ASSERT_ALWAYS(
        PSTRING_EINVAL
        == pstrenc_base64table(&PSTRWRAP(""), &PSTRWRAP(""), &PSTRWRAP(""))
    );

    pstrfree(&dst);
    return 0;
}

int test_encoding_cstring(int seed, int rep) {
    pstring_t dst = { 0 };

    TEST_ENCODING(pstrenc_cstring, "abcd\tefg\0h\nj", "abcd\\tefg\\000h\\nj");
    TEST_ENCODING(pstrenc_cstring, "", "");

    TEST_ENCODING(pstrdec_cstring, "abcd\\tefg\\000h\\nj", "abcd\tefg\0h\nj");
    TEST_ENCODING(pstrdec_cstring, "\\xabz", "\xabz");
    TEST_ENCODING(pstrdec_cstring, "\\xab", "\xab");
    TEST_ENCODING(pstrdec_cstring, "\\xaz", "\xaz");
    TEST_ENCODING(pstrdec_cstring, "\\xa", "\xa");
    TEST_ENCODING(pstrdec_cstring, "\\u0024", "$");
    TEST_ENCODING(pstrdec_cstring, "\\u0040", "@");
    TEST_ENCODING(pstrdec_cstring, "\\u0060", "`");
    TEST_ENCODING(pstrdec_cstring, "\\u1234", "\u1234");
    TEST_ENCODING(pstrdec_cstring, "\\u12341234", "\u12341234");
    TEST_ENCODING(pstrdec_cstring, "\\U00101234", "\U00101234");
    TEST_ENCODING(pstrdec_cstring, "", "");

    PF_ASSERT_ALWAYS(PSTRING_EINVAL == pstrenc_cstring(NULL, NULL));
    PF_ASSERT_ALWAYS(PSTRING_EINVAL == pstrdec_cstring(NULL, NULL));
    PF_ASSERT_ALWAYS(
        PSTRING_EDECODE == pstrdec_cstring(&dst, &PSTRWRAP("\\xaaa"))
    );
    PF_ASSERT_ALWAYS(
        PSTRING_EDECODE == pstrdec_cstring(&dst, &PSTRWRAP("\\xz"))
    );
    PF_ASSERT_ALWAYS(
        PSTRING_EDECODE == pstrdec_cstring(&dst, &PSTRWRAP("\\x"))
    );
    PF_ASSERT_ALWAYS(
        PSTRING_EDECODE == pstrdec_cstring(&dst, &PSTRWRAP("\\u"))
    );
    PF_ASSERT_ALWAYS(
        PSTRING_EDECODE == pstrdec_cstring(&dst, &PSTRWRAP("\\U"))
    );
    PF_ASSERT_ALWAYS(
        PSTRING_EDECODE == pstrdec_cstring(&dst, &PSTRWRAP("\\u123z"))
    );
    PF_ASSERT_ALWAYS(
        PSTRING_EDECODE == pstrdec_cstring(&dst, &PSTRWRAP("\\U1234567"))
    );
    PF_ASSERT_ALWAYS(
        PSTRING_EDECODE == pstrdec_cstring(&dst, &PSTRWRAP("\\uD800"))
    );
    PF_ASSERT_ALWAYS(
        PSTRING_EDECODE == pstrdec_cstring(&dst, &PSTRWRAP("\\uDFFF"))
    );
    PF_ASSERT_ALWAYS(
        PSTRING_EDECODE == pstrdec_cstring(&dst, &PSTRWRAP("\\U00110000"))
    );
    PF_ASSERT_ALWAYS(
        PSTRING_EDECODE == pstrdec_cstring(&dst, &PSTRWRAP("\\u09F"))
    );

    pstrfree(&dst);
    return 0;
}

int test_encoding_utf8(int seed, int rep) {
    pstring_t dst = { 0 };
    uint32_t src[5] = {
        0x24, 0x40, 0x60, 0x1234, 0x0010FFFF,
    };

    const char result[] = "\u0024\u0040\u0060\u1234\U0010FFFF";
    PF_ASSERT_ALWAYS_EQ(pstrenc_utf8(&dst, src, 5), 0);
    PF_ASSERT_ALWAYS(pstrlen(&dst) == sizeof(result) - 1);
    PF_ASSERT_ALWAYS_MEM_EQ(pstrbuf(&dst), result, sizeof(result) - 1);

#define TEST_ENC_UTF8(value, str)                                 \
    code = (value);                                               \
    pstr__setlen(&dst, 0);                                        \
    PF_ASSERT_ALWAYS_EQ(pstrenc_utf8(&dst, &code, 1), 0);         \
    PF_ASSERT_ALWAYS(pstrlen(&dst) == sizeof(str) - 1);           \
    PF_ASSERT_ALWAYS_MEM_EQ(pstrbuf(&dst), str, sizeof(str) - 1);

#define TEST_DEC_UTF8(str, value)                                         \
    PF_ASSERT_ALWAYS_EQ(pstrdec_utf8(&code, &length, &PSTRWRAP(str)), 0); \
    PF_ASSERT_ALWAYS(length == 1);                                        \
    PF_ASSERT_ALWAYS(code == (value))

    size_t length = 1;
    uint32_t code;
    TEST_ENC_UTF8(0x0024, "\u0024");
    TEST_ENC_UTF8(0x0040, "\u0040");
    TEST_ENC_UTF8(0x0060, "\u0060");
    TEST_ENC_UTF8(0x1234, "\u1234");
    TEST_ENC_UTF8(0x0392, "\u0392");
    TEST_ENC_UTF8(0xC704, "\uC704");
    TEST_ENC_UTF8(0x0010FFFF, "\U0010FFFF");
    TEST_ENC_UTF8(0x00010345, "\U00010345");
    TEST_DEC_UTF8("\u0024", 0x0024);
    TEST_DEC_UTF8("\u0040", 0x0040);
    TEST_DEC_UTF8("\u0060", 0x0060);
    TEST_DEC_UTF8("\u1234", 0x1234);
    TEST_DEC_UTF8("\u0392", 0x0392);
    TEST_DEC_UTF8("\uC704", 0xC704);
    TEST_DEC_UTF8("\U0010FFFF", 0x0010FFFF);
    TEST_DEC_UTF8("\U00010345", 0x00010345);

    /* surrogates and values above U+10FFFF are not valid */
    TEST_ENC_UTF8(0xD7FF, "\xED\x9F\xBF");
    TEST_ENC_UTF8(0xD800, "\xEF\xBF\xBD");
    TEST_ENC_UTF8(0xDFFF, "\xEF\xBF\xBD");
    TEST_ENC_UTF8(0xE000, "\xEE\x80\x80");
    TEST_ENC_UTF8(0x110000, "\xEF\xBF\xBD");
    TEST_ENC_UTF8(0xFFFFFFFF, "\xEF\xBF\xBD");
    TEST_DEC_UTF8("\xED\x9F\xBF", 0xD7FF);
    TEST_DEC_UTF8("\xED\xA0\x80", 0xFFFD);
    TEST_DEC_UTF8("\xED\xBF\xBF", 0xFFFD);
    TEST_DEC_UTF8("\xEE\x80\x80", 0xE000);
    TEST_DEC_UTF8("\xF4\x90\x80\x80", 0xFFFD);

    /* an invalid codepoint doesn't affect the ones around it */
    uint32_t mixed[3] = { 'a', 0x110000, 'b' };
    pstr__setlen(&dst, 0);
    PF_ASSERT_ALWAYS_EQ(pstrenc_utf8(&dst, mixed, 3), 0);
    PF_ASSERT_ALWAYS(pstrequals(
        &dst,
        "a\xEF\xBF\xBD"
        "b",
        0
    ));

    pstrfree(&dst);
    return 0;
}

int test_encoding_json(int seed, int rep) {
    pstring_t dst = { 0 };

    TEST_ENCODING(pstrenc_json, "\"hello\"", "\\\"hello\\\"");
    TEST_ENCODING(pstrenc_json, "\"\"", "\\\"\\\"");
    TEST_ENCODING(pstrenc_json, "\\\\", "\\\\\\\\");
    TEST_ENCODING(pstrenc_json, "/\b\f\n\r\t", "\\/\\b\\f\\n\\r\\t");
    TEST_ENCODING(pstrenc_json, "\"caf\303\251\"", "\\\"caf\303\251\\\"");
    TEST_ENCODING(pstrenc_json, "\001\037", "\\u0001\\u001F");
    TEST_ENCODING(
        pstrenc_json, "{\"key\":\"value\"}", "{\\\"key\\\":\\\"value\\\"}"
    );

    TEST_ENCODING(pstrdec_json, "\\\"hello\\\"", "\"hello\"");
    TEST_ENCODING(pstrdec_json, "\\\"\\\"", "\"\"");
    TEST_ENCODING(pstrdec_json, "\\\\\\\\", "\\\\");
    TEST_ENCODING(pstrdec_json, "\\/\\b\\f\\n\\r\\t", "/\b\f\n\r\t");
    TEST_ENCODING(pstrdec_json, "\\\"caf\\u0010\\\"", "\"caf\020\"");

    /* surrogate pairs */
    TEST_ENCODING(pstrdec_json, "a\\uD83D\\uDE00b", "a\U0001F600b");
    TEST_ENCODING(pstrdec_json, "\\ud800\\udc00", "\U00010000");
    TEST_ENCODING(pstrdec_json, "\\uDBFF\\uDFFF", "\U0010FFFF");
    TEST_ENCODING(pstrdec_json, "\\uD7FF\\uE000", "\xED\x9F\xBF\xEE\x80\x80");

    /* unpaired surrogates */
    TEST_ENCODING(pstrdec_json, "\\uD83D", "\uFFFD");
    TEST_ENCODING(pstrdec_json, "\\uDE00!", "\uFFFD!");
    TEST_ENCODING(pstrdec_json, "\\uD83D\\n", "\uFFFD\n");
    TEST_ENCODING(pstrdec_json, "\\uD83D\\u0041", "\uFFFDA");
    TEST_ENCODING(pstrdec_json, "\\uDE00\\uD83D", "\uFFFD\uFFFD");
    TEST_ENCODING(pstrdec_json, "\\uD83D\\uD83D\\uDE00", "\uFFFD\U0001F600");

    const char *invalid[] = { "\\u", "\\u12", "\\u12G4", "\\uD83D\\uDE0" };
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
        pstring_t src;
        pstrwrap(&src, (char *)invalid[i], 0, 0);
        pstr__setlen(&dst, 0);
        PF_ASSERT_ALWAYS_EQ(pstrdec_json(&dst, &src), PSTRING_EDECODE);
    }

    TEST_ENCODING(
        pstrdec_json, "{\\\"key\\\":\\\"value\\\"}", "{\"key\":\"value\"}"
    );

    pstrfree(&dst);
    return 0;
}

int test_encoding_xml(int seed, int rep) {
    pstring_t dst = { 0 };

    TEST_ENCODING(pstrenc_xml, "Hello, world!", "Hello, world!");
    TEST_ENCODING(pstrenc_xml, "5 > 3", "5 &gt; 3");
    TEST_ENCODING(pstrenc_xml, "&lt;script&gt;", "&amp;lt;script&amp;gt;");
    TEST_ENCODING(
        pstrenc_xml, "Hello <b>World</b>", "Hello &lt;b&gt;World&lt;/b&gt;"
    );

    TEST_ENCODING(pstrdec_xml, "Hello, world!", "Hello, world!");
    TEST_ENCODING(pstrdec_xml, "5 &gt; 3", "5 > 3");
    TEST_ENCODING(pstrdec_xml, "&amp;lt;script&amp;gt;", "&lt;script&gt;");
    TEST_ENCODING(
        pstrdec_xml, "Hello &lt;b&gt;World&lt;/b&gt;", "Hello <b>World</b>"
    );

    TEST_ENCODING(
        pstrenc_xml,
        "<div class=\"box\">Text</div>",
        "&lt;div class=&quot;box&quot;&gt;Text&lt;/div&gt;"
    );

    TEST_ENCODING(
        pstrdec_xml,
        "&lt;div class=&quot;box&quot;&gt;Text&lt;/div&gt;",
        "<div class=\"box\">Text</div>"
    );

    TEST_ENCODING(pstrenc_xml, "it's", "it&#39;s");
    TEST_ENCODING(pstrdec_xml, "it&#39;s &apos;x&apos;", "it's 'x'");
    TEST_ENCODING(pstrdec_xml, "&#65;&#x42;&#X43;", "ABC");
    TEST_ENCODING(pstrdec_xml, "&#x10FFFF;", "\xF4\x8F\xBF\xBF");
    TEST_ENCODING(pstrdec_xml, "&#20013;", "\xE4\xB8\xAD");

    const char *invalid[] = {
        "&bogus;", "&#;",      "&#x;",       "&#12a;",
        "&#0;",    "&#xD800;", "&#x110000;", "&amp",
    };
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
        pstring_t src;
        pstrwrap(&src, (char *)invalid[i], 0, 0);
        pstr__setlen(&dst, 0);
        PF_ASSERT_ALWAYS_EQ(pstrdec_xml(&dst, &src), PSTRING_EDECODE);
    }

    pstrfree(&dst);
    return 0;
}

const pf_test_t suite_encoding[] = {
    { test_encoding_hex, "/pstring/encoding/hex" },
    { test_encoding_url, "/pstring/encoding/url" },
    { test_encoding_base64, "/pstring/encoding/base64" },
    { test_encoding_cstring, "/pstring/encoding/cstring" },
    { test_encoding_utf8, "/pstring/encoding/utf8" },
    { test_encoding_json, "/pstring/encoding/json" },
    { test_encoding_xml, "/pstring/encoding/xml" },
    { 0 },
};
