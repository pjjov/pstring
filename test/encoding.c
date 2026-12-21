/*  pstring - fully-featured string library for C

    Copyright 2025-2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include <cpolyfill/assert.h>
#include <cpolyfill/exception.h>
#include <cpolyfill/test.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include <pstring/encoding.h>
#include <pstring/pstring.h>

#include <allocator.h>
#include <allocator_std.h>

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

#define PATH_SAFE "/-._~!$&'()*+,;=:@"

static int enc_path(pstring_t *dst, const pstring_t *src) {
    return pstrenc_url_safe(dst, src, PATH_SAFE);
}

static int enc_alnum(pstring_t *dst, const pstring_t *src) {
    return pstrenc_url_safe(dst, src, "");
}

static int enc_bytes(pstring_t *dst, const pstring_t *src) {
    return pstrenc_url_safe(dst, src, "\xC5");
}

int test_encoding_url_safe(int seed, int rep) {
    pstring_t dst = { 0 };

    TEST_ENCODING(enc_path, "/a b/c;d=1/ž?#", "/a%20b/c;d=1/%C5%BE%3F%23");
    TEST_ENCODING(enc_path, PATH_SAFE, PATH_SAFE);
    TEST_ENCODING(enc_path, "a\0%", "a%00%25");
    TEST_ENCODING(enc_path, "", "");
    TEST_ENCODING(enc_alnum, "azAZ09-._~", "azAZ09%2D%2E%5F%7E");
    TEST_ENCODING(enc_bytes, "\xC5\xBE", "\xC5%BE");

    PF_ASSERT_ALWAYS_EQ(pstrenc_url_safe(NULL, PSTR("a"), ""), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrenc_url_safe(&dst, NULL, ""), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(
        pstrenc_url_safe(&dst, PSTR("a"), NULL), PSTRING_EINVAL
    );
    pstrfree(&dst);

    /* appending to a buffer of known size, without allocating */
    char buffer[8] = "";
    PF_ASSERT_ALWAYS_EQ(pstrwrapb(&dst, buffer, 0, sizeof(buffer) - 1), 0);
    PF_ASSERT_ALWAYS_EQ(enc_path(&dst, PSTR("/a")), 0);
    PF_ASSERT_ALWAYS_EQ(enc_path(&dst, PSTR("/ b")), 0);
    PF_ASSERT_ALWAYS(pstrbuf(&dst) == buffer);
    PF_ASSERT_ALWAYS(pstrequals(&dst, "/a/%20b", 0));
    PF_ASSERT_ALWAYS_EQ(enc_path(&dst, PSTR("c")), PSTRING_ENOMEM);
    PF_ASSERT_ALWAYS(pstrequals(&dst, "/a/%20b", 0));
    return 0;
}

int test_encoding_base64_strict(int seed, int rep) {
    pstring_t dst = { 0 };

    TEST_ENCODING(pstrdec_base64_strict, "", "");
    TEST_ENCODING(pstrdec_base64_strict, "fg==", "~");
    TEST_ENCODING(pstrdec_base64_strict, "fn4=", "~~");
    TEST_ENCODING(pstrdec_base64_strict, "fn5+", "~~~");
    TEST_ENCODING(
        pstrdec_base64_strict, "dGhlIHNhbXBsZSBub25jZQ==", "the sample nonce"
    );

    /* the lenient decoder ignores the unused bits */
    TEST_ENCODING(pstrdec_base64, "fh==", "~");
    TEST_ENCODING(pstrdec_base64, "fn5=", "~~");

    PF_ASSERT_ALWAYS_EQ(pstrdec_base64_strict(NULL, NULL), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrdec_base64_strict(&dst, NULL), PSTRING_EINVAL);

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

    TEST_ENCODING(pstrenc_base64url_nopad, "", "");
    TEST_ENCODING(pstrenc_base64url_nopad, "~", "fg");
    TEST_ENCODING(pstrenc_base64url_nopad, "~~", "fn4");
    TEST_ENCODING(pstrenc_base64url_nopad, "~~~", "fn5-");
    TEST_ENCODING(pstrdec_base64url_nopad, "", "");
    TEST_ENCODING(pstrdec_base64url_nopad, "fg", "~");
    TEST_ENCODING(pstrdec_base64url_nopad, "fn4", "~~");
    TEST_ENCODING(pstrdec_base64url, "fg", "~");
    TEST_ENCODING(pstrdec_base64url, "fg==", "~");

    /* chunks of 3 bytes can be joined */
    pstrclear(&dst);
    PF_ASSERT_ALWAYS_EQ(pstrenc_base64(&dst, PSTR("abcdef")), 0);
    PF_ASSERT_ALWAYS_EQ(pstrenc_base64(&dst, PSTR("gh")), 0);
    PF_ASSERT_ALWAYS(pstrequals(&dst, "YWJjZGVmZ2g=", 0));

    PF_ASSERT_ALWAYS(PSTRING_EINVAL == pstrenc_base64url_nopad(NULL, NULL));
    PF_ASSERT_ALWAYS(PSTRING_EINVAL == pstrdec_base64url_nopad(NULL, NULL));
    PF_ASSERT_ALWAYS(PSTRING_EINVAL == pstrdec_base64url_nopad(&dst, NULL));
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
    TEST_ENCODING(pstrenc_json, "/\b\f\n\r\t", "/\\b\\f\\n\\r\\t");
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

int test_encoding_html(int seed, int rep) {
    pstring_t dst = { 0 };

    TEST_ENCODING(
        pstrenc_html, "<a href=\"x\">", "&lt;a href=&quot;x&quot;&gt;"
    );
    TEST_ENCODING(pstrdec_html, "&lt;&gt;&amp;&quot;&apos;&#39;", "<>&\"''");
    TEST_ENCODING(
        pstrdec_html,
        "a&nbsp;b",
        "a\xC2\xA0"
        "b"
    );
    TEST_ENCODING(pstrdec_html, "caf&eacute; &copy;", "café ©");
    TEST_ENCODING(pstrdec_html, "&Dagger;&dagger;&Mu;&mu;", "‡†Μμ");
    TEST_ENCODING(pstrdec_html, "&ne;&ne;&ne;", "≠≠≠");
    /* the first, last and longest ones */
    TEST_ENCODING(pstrdec_html, "&AElig;&zwnj;&thetasym;", "Æ\xE2\x80\x8Cϑ");

    /* they are not a part of XML */
    PF_ASSERT_ALWAYS_EQ(pstrdec_xml(&dst, PSTR("&nbsp;")), PSTRING_EDECODE);

    const char *invalid[] = {
        "&;", "&nbs;", "&nbspp;", "&NBSP;", "&nbsp", "&A;", "&zzz;", "& ;",
    };
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
        pstring_t src;
        pstrwrap(&src, (char *)invalid[i], 0, 0);
        PF_ASSERT_ALWAYS_EQ(pstrdec_html(&dst, &src), PSTRING_EDECODE);
    }

    pstrfree(&dst);
    return 0;
}

/* Encodes and decodes `length` bytes from `data` in buffers that are exactly as
   large as their contents, so that sanitizers notice every invalid access. */
static void check_roundtrip(
    pstrenc_fn *enc, pstrenc_fn *dec, const char *data, size_t length
) {
    size_t original = length;
    char *exact = malloc(length ? length : 1);
    pstring_t src, encoded = { 0 }, decoded = { 0 };

    PF_ASSERT_ALWAYS_NOT_NULL(exact);
    memcpy(exact, data, length);
    PF_ASSERT_ALWAYS_EQ(pstrwrapb(&src, exact, length, length), 0);

    /* results are added to the end */
    PF_ASSERT_ALWAYS_EQ(pstrcatc(&encoded, '>'), 0);
    PF_ASSERT_ALWAYS_EQ(enc(&encoded, &src), 0);
    PF_ASSERT_ALWAYS(pstrget(&encoded, 0) == '>');
    free(exact);

    length = pstrlen(&encoded) - 1;
    exact = malloc(length ? length : 1);
    PF_ASSERT_ALWAYS_NOT_NULL(exact);
    memcpy(exact, pstrbuf(&encoded) + 1, length);
    PF_ASSERT_ALWAYS_EQ(pstrwrapb(&src, exact, length, length), 0);

    PF_ASSERT_ALWAYS_EQ(pstrcatc(&decoded, '<'), 0);
    PF_ASSERT_ALWAYS_EQ(dec(&decoded, &src), 0);
    PF_ASSERT_ALWAYS(pstrget(&decoded, 0) == '<');
    free(exact);

    PF_ASSERT_ALWAYS_EQ(pstrslice(&src, &decoded, 1, pstrlen(&decoded)), 0);
    PF_ASSERT_ALWAYS(pstrequalb(&src, data, original));

    pstrfree(&encoded);
    pstrfree(&decoded);
}

int test_encoding_roundtrip(int seed, int rep) {
    static const struct {
        pstrenc_fn *enc;
        pstrenc_fn *dec;
    } codecs[] = {
        { pstrenc_base32, pstrdec_base32 },
        { pstrenc_base64, pstrdec_base64 },
        { pstrenc_base64, pstrdec_base64_strict },
        { pstrenc_base64url, pstrdec_base64url },
        { pstrenc_base64url_nopad, pstrdec_base64url_nopad },
        { pstrenc_cstring, pstrdec_cstring },
        { pstrenc_hex, pstrdec_hex },
        { pstrenc_json, pstrdec_json },
        { pstrenc_url, pstrdec_url },
        { enc_path, pstrdec_url },
        { pstrenc_xml, pstrdec_xml },
        { pstrenc_html, pstrdec_html },
    };
    char bytes[256], text[256];

    for (int i = 0; i < 256; i++) {
        bytes[i] = (char)i;
        /* special characters followed by longer and longer plain text */
        text[i] = "&%\\'"[i % 4];
    }

    for (size_t c = 0; c < sizeof(codecs) / sizeof(codecs[0]); c++) {
        for (size_t i = 0; i < 256; i++)
            check_roundtrip(codecs[c].enc, codecs[c].dec, &bytes[i], 256 - i);

        for (size_t i = 0; i < 80; i++)
            check_roundtrip(codecs[c].enc, codecs[c].dec, &bytes[128], i);

        for (size_t length = 0; length < 80; length++) {
            for (size_t i = 0; i < length; i++) {
                char copy[80];
                memcpy(copy, text, i);
                memset(&copy[i], 'a', length - i);
                check_roundtrip(codecs[c].enc, codecs[c].dec, copy, length);
            }
        }
    }

    return 0;
}

int test_encoding_invalid(int seed, int rep) {
    static const struct {
        pstrenc_fn *dec;
        const char *text;
    } cases[] = {
        { pstrdec_base32, "!!!!!!!!" },
        { pstrdec_base32, "A" },
        { pstrdec_base64, "a!b*" },
        { pstrdec_base64, "abcde" },
        { pstrdec_base64, "ab-_" },
        { pstrdec_base64, "a===" },
        { pstrdec_base64_strict, "fg" },
        { pstrdec_base64_strict, "fg=" },
        { pstrdec_base64_strict, "fn4" },
        { pstrdec_base64_strict, "fh==" },
        { pstrdec_base64_strict, "fn5=" },
        { pstrdec_base64_strict, "f===" },
        { pstrdec_base64_strict, "====" },
        { pstrdec_base64_strict, "fg==fg==" },
        { pstrdec_base64_strict, "fn5+====" },
        { pstrdec_base64_strict, "fn5-" },
        { pstrdec_base64_strict, "fg==\n" },
        { pstrdec_base64url, "ab+/" },
        { pstrdec_hex, "zz" },
        { pstrdec_base64url_nopad, "fg==" },
        { pstrdec_base64url_nopad, "fn4=" },
        { pstrdec_hex, "abc" },
        { pstrdec_url, "%zz" },
        { pstrdec_url, "%4z" },
        { pstrdec_cstring, "\\xzz" },
        { pstrdec_cstring, "\\uzzzz" },
        { pstrdec_cstring, "abc\\" },
        { pstrdec_cstring, "\\777" },
        { pstrdec_cstring, "\\u12" },
        { pstrdec_cstring, "\\x" },
        { pstrdec_json, "\\" },
        { pstrdec_json, "\\u12" },
        { pstrdec_base32, "MFRGGZDF!" },
        { pstrdec_base64, "YWJjZGVm!!" },
        { pstrdec_hex, "6162zz" },
        { pstrdec_url, "abc%zz" },
        { pstrdec_cstring, "abc\\q" },
        { pstrdec_json, "abc\\q" },
        { pstrdec_shell, "abc $" },
        { pstrdec_xml, "abc&zz;" },
        { pstrdec_xml, "abc&amp" },
    };
    pstring_t dst = { 0 };
    PF_ASSERT_ALWAYS_EQ(pstrcats(&dst, "kept", 0), 0);

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        pstring_t src;
        PF_ASSERT_ALWAYS_EQ(pstrwrap(&src, (char *)cases[i].text, 0, 0), 0);
        PF_ASSERT_ALWAYS_EQ(cases[i].dec(&dst, &src), PSTRING_EDECODE);
        PF_ASSERT_ALWAYS(pstrequals(&dst, "kept", 0));
        PF_ASSERT_ALWAYS_EQ(strlen(pstrbuf(&dst)), 4);
    }

    pstrfree(&dst);
    return 0;
}

int test_encoding_shell(int seed, int rep) {
    pstring_t dst = { 0 };

    TEST_ENCODING(pstrenc_shell, "", "''");
    TEST_ENCODING(pstrenc_shell, "src/a-b_c.txt", "src/a-b_c.txt");
    TEST_ENCODING(pstrenc_shell, "a b", "'a b'");
    TEST_ENCODING(pstrenc_shell, "~", "'~'");
    TEST_ENCODING(pstrenc_shell, "A=b", "'A=b'");
    TEST_ENCODING(pstrenc_shell, "it's", "'it'\\''s'");
    TEST_ENCODING(pstrenc_shell, "$(rm *)\n", "'$(rm *)\n'");
    TEST_ENCODING(pstrenc_shell, "é", "'é'");
    PF_ASSERT_ALWAYS_EQ(pstrenc_shell(&dst, PSTR("a\0b")), PSTRING_EENCODE);

    TEST_ENCODING(pstrdec_shell, "", "");
    TEST_ENCODING(pstrdec_shell, "abc", "abc");
    TEST_ENCODING(pstrdec_shell, "'it'\\''s'", "it's");
    TEST_ENCODING(pstrdec_shell, "a\"b c\"'d e'\\ f", "ab cd e f");
    TEST_ENCODING(pstrdec_shell, "\"\\$\\a\\\"\"", "$\\a\"");
    TEST_ENCODING(pstrdec_shell, "a\\\nb", "ab");
    TEST_ENCODING(pstrdec_shell, "A=é", "A=é");

    static const char *const invalid[] = {
        "a b", "$HOME", "\"$HOME\"", "`ls`", "a;b", "*.c",
        "'a",  "\"a",   "a\\",       "~",    "a|b", "\"a\\",
    };

    pstrclear(&dst);
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
        pstring_t src;
        PF_ASSERT_ALWAYS_EQ(pstrwrap(&src, (char *)invalid[i], 0, 0), 0);
        PF_ASSERT_ALWAYS_EQ(pstrdec_shell(&dst, &src), PSTRING_EDECODE);
        PF_ASSERT_ALWAYS(pstrlen(&dst) == 0);
    }

    /* every byte except for null */
    char bytes[255];
    for (int i = 0; i < 255; i++)
        bytes[i] = (char)(i + 1);
    for (size_t i = 0; i <= 255; i++) {
        check_roundtrip(pstrenc_shell, pstrdec_shell, bytes, i);
        check_roundtrip(pstrenc_shell, pstrdec_shell, &bytes[i], 255 - i);
    }

    pstrfree(&dst);
    return 0;
}

static int enc_reverse(pstring_t *dst, const pstring_t *src) {
    for (size_t i = pstrlen(src); i-- > 0;)
        if (pstrcatc(dst, pstrget(src, i)))
            return PSTRING_ENOMEM;
    return PSTRING_OK;
}

int test_encoding_register(int seed, int rep) {
    pstring_t dst = { 0 };

    PF_ASSERT_ALWAYS_EQ(pstrenc(&dst, PSTR("a?>"), "base64url"), 0);
    PF_ASSERT_ALWAYS(pstrequals(&dst, "YT8-", 0));
    pstrclear(&dst);
    PF_ASSERT_ALWAYS_EQ(pstrdec(&dst, PSTR("YT8-"), "base64url"), 0);
    PF_ASSERT_ALWAYS(pstrequals(&dst, "a?>", 0));
    pstrclear(&dst);

    PF_ASSERT_ALWAYS_EQ(pstrenc(&dst, PSTR("x"), "reverse"), PSTRING_ENOSYS);
    PF_ASSERT_ALWAYS_EQ(
        pstrenc_register(NULL, enc_reverse, NULL), PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS_EQ(
        pstrenc_register("reverse", NULL, NULL), PSTRING_EINVAL
    );

    PF_ASSERT_ALWAYS_EQ(pstrenc_register("reverse", enc_reverse, NULL), 0);
    PF_ASSERT_ALWAYS_EQ(pstrfmt(&dst, "%!reverse%s!", "abc"), 0);
    PF_ASSERT_ALWAYS(pstrequals(&dst, "cba!", 0));
    PF_ASSERT_ALWAYS_EQ(pstrdec(&dst, PSTR("x"), "reverse"), PSTRING_ENOSYS);

    /* registering again replaces it, also for built-in encodings */
    PF_ASSERT_ALWAYS_EQ(
        pstrenc_register("reverse", enc_reverse, enc_reverse), 0
    );
    PF_ASSERT_ALWAYS_EQ(pstrdec(&dst, PSTR("yx"), "reverse"), 0);
    PF_ASSERT_ALWAYS(pstrequals(&dst, "cba!xy", 0));

    PF_ASSERT_ALWAYS_EQ(pstrenc_register("url", enc_reverse, NULL), 0);
    PF_ASSERT_ALWAYS_EQ(pstrenc(&dst, PSTR("& "), "url"), 0);
    PF_ASSERT_ALWAYS(pstrequals(&dst, "cba!xy &", 0));
    PF_ASSERT_ALWAYS_EQ(pstrenc_register("url", pstrenc_url, pstrdec_url), 0);

    pstrfree(&dst);
    return 0;
}

/* Refuses blocks larger than 64 bytes. */
static void *limited_fn(
    allocator_t *self, void *ptr, size_t old, size_t size, size_t zalign
) {
    if (size > 64)
        return NULL;
    return standard_allocator_fn(self, ptr, old, size, zalign);
}

/* Encodes 20 control characters into "ab", which can't grow enough, inside a
   try block. Returns the code of the exception. */
static int encode_full(pstrenc_fn *fn) {
    allocator_t limited = { limited_fn };
    char text[21];
    pstring_t dst, src;
    volatile int code = 0;

    memset(text, 1, 20);
    text[20] = '\0';
    PF_ASSERT_ALWAYS_EQ(pstrwrap(&src, text, 20, 20), 0);
    PF_ASSERT_ALWAYS_EQ(pstralloc(&dst, 40, &limited), 0);
    PF_ASSERT_ALWAYS_EQ(pstrcats(&dst, "ab", 0), 0);

    /* clang-format off */
    PF_TRY(pf_exception_thread_stack(), PSTRING_EXCEPTION, 0) {
        fn(&dst, &src);
    } PF_CATCH(e) {
        code = e->code;
    } PF_TRY_END;
    /* clang-format on */

    PF_ASSERT_ALWAYS(pstrequals(&dst, "ab", 0));
    PF_ASSERT_ALWAYS(pstrbuf(&dst)[2] == '\0');
    pstrfree(&dst);
    return code;
}

int test_encoding_restore(int seed, int rep) {
    /* `dst` is restored, terminator included, before the exception goes on */
    PF_ASSERT_ALWAYS_EQ(encode_full(pstrenc_json), PSTRING_ENOMEM);
    PF_ASSERT_ALWAYS_EQ(encode_full(pstrenc_cstring), PSTRING_ENOMEM);
    return 0;
}

const pf_test_t suite_encoding[] = {
    { test_encoding_hex, "/pstring/encoding/hex" },
    { test_encoding_url, "/pstring/encoding/url" },
    { test_encoding_url_safe, "/pstring/encoding/url_safe" },
    { test_encoding_base64, "/pstring/encoding/base64" },
    { test_encoding_base64_strict, "/pstring/encoding/base64_strict" },
    { test_encoding_cstring, "/pstring/encoding/cstring" },
    { test_encoding_restore, "/pstring/encoding/restore" },
    { test_encoding_utf8, "/pstring/encoding/utf8" },
    { test_encoding_json, "/pstring/encoding/json" },
    { test_encoding_xml, "/pstring/encoding/xml" },
    { test_encoding_html, "/pstring/encoding/html" },
    { test_encoding_roundtrip, "/pstring/encoding/roundtrip" },
    { test_encoding_invalid, "/pstring/encoding/invalid" },
    { test_encoding_shell, "/pstring/encoding/shell" },
    { test_encoding_register, "/pstring/encoding/register" },
    { 0 },
};
