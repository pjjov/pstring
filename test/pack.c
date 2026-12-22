/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include <cpolyfill/assert.h>
#include <cpolyfill/exception.h>
#include <cpolyfill/platform.h>
#include <cpolyfill/test.h>

#include <float.h>
#include <math.h>
#include <stdbool.h>
#include <string.h>

#include <pstring/pstring.h>

/* Checks the bytes of `str`, given as a string literal, and clears it. */
#define CHECK_BYTES(str, bytes)                                            \
    do {                                                                   \
        PF_ASSERT_ALWAYS_EQ(pstrlen(str), sizeof(bytes) - 1);              \
        PF_ASSERT_ALWAYS(!memcmp(pstrbuf(str), bytes, sizeof(bytes) - 1)); \
        pstrclear(str);                                                    \
    } while (0)

#define BYTES(bytes) PSTRWRAP(bytes)

int test_pack_integers(int seed, int rep) {
    pstring_t s = { 0 };

    /* the expected bytes are the output of Python's struct.pack */
    PF_ASSERT_ALWAYS_EQ(pstrpack(&s, "<bBhH", -2, 254, -2, 0x1234), 0);
    CHECK_BYTES(&s, "\xFE\xFE\xFE\xFF\x34\x12");
    PF_ASSERT_ALWAYS_EQ(pstrpack(&s, ">bBhH", -2, 254, -2, 0x1234), 0);
    CHECK_BYTES(&s, "\xFE\xFE\xFF\xFE\x12\x34");

    int32_t i = -559038737;
    uint32_t u = 0x01020304;
    PF_ASSERT_ALWAYS_EQ(pstrpack(&s, "<iI", i, u), 0);
    CHECK_BYTES(&s, "\xEF\xBE\xAD\xDE\x04\x03\x02\x01");
    PF_ASSERT_ALWAYS_EQ(pstrpack(&s, "!iI", i, u), 0);
    CHECK_BYTES(&s, "\xDE\xAD\xBE\xEF\x01\x02\x03\x04");

    int64_t q = -2;
    uint64_t v = UINT64_C(0x0102030405060708);
    PF_ASSERT_ALWAYS_EQ(pstrpack(&s, "< q Q ", q, v), 0);
    CHECK_BYTES(
        &s, "\xFE\xFF\xFF\xFF\xFF\xFF\xFF\xFF\x08\x07\x06\x05\x04\x03\x02\x01"
    );
    PF_ASSERT_ALWAYS_EQ(pstrpack(&s, ">qQ", q, v), 0);
    CHECK_BYTES(
        &s, "\xFF\xFF\xFF\xFF\xFF\xFF\xFF\xFE\x01\x02\x03\x04\x05\x06\x07\x08"
    );

    PF_ASSERT_ALWAYS_EQ(pstrpack(&s, "=H", 1), 0);
    if (PF_ENDIAN_BIG)
        CHECK_BYTES(&s, "\0\1");
    else
        CHECK_BYTES(&s, "\1\0");

    PF_ASSERT_ALWAYS_EQ(pstrpack(&s, "<??B2xB", 0, 256, 1, 2), 0);
    CHECK_BYTES(&s, "\0\1\1\0\0\2");

    /* appends, and an empty format does nothing */
    PF_ASSERT_ALWAYS_EQ(pstrcats(&s, "ab", 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrpack(&s, "<"), 0);
    PF_ASSERT_ALWAYS_EQ(pstrpack(&s, "<B", 'c'), 0);
    CHECK_BYTES(&s, "abc");

    pstrfree(&s);
    return 0;
}

int test_pack_unpack(int seed, int rep) {
    int8_t b;
    uint8_t B;
    int16_t h;
    uint16_t H;
    int32_t i;
    uint32_t I;
    int64_t q;
    uint64_t Q;
    bool t, f;
    pstring_t s = BYTES(
        "\xFE\xFE\xFF\xFE\x12\x34\xDE\xAD\xBE\xEF\xDE\xAD\xBE\xEF"
        "\xFF\xFF\xFF\xFF\xFF\xFF\xFF\xFE\x81\x02\x03\x04\x05\x06\x07\x08"
        "\x02\x00"
    );

    PF_ASSERT_ALWAYS_EQ(
        pstrunpack(
            &s, NULL, ">bBhHiIqQ??", &b, &B, &h, &H, &i, &I, &q, &Q, &t, &f
        ),
        0
    );
    PF_ASSERT_ALWAYS(b == -2 && B == 254 && h == -2 && H == 0x1234);
    PF_ASSERT_ALWAYS(i == -559038737 && I == 0xDEADBEEF && q == -2);
    PF_ASSERT_ALWAYS(Q == UINT64_C(0x8102030405060708));
    PF_ASSERT_ALWAYS(t && !f);

    /* the rest is left alone if a length is given */
    size_t length = 0;
    PF_ASSERT_ALWAYS_EQ(pstrunpack(&s, &length, "<2xh", &h), 0);
    PF_ASSERT_ALWAYS(h == -257 && length == 4);
    PF_ASSERT_ALWAYS_EQ(pstrunpack(&s, &length, "<"), 0);
    PF_ASSERT_ALWAYS_EQ(length, 0);
    return 0;
}

int test_pack_floats(int seed, int rep) {
    pstring_t s = { 0 };
    float f;
    double d;

    PF_ASSERT_ALWAYS_EQ(pstrpack(&s, ">fd", 1.5, -2.25), 0);
    PF_ASSERT_ALWAYS_EQ(pstrunpack(&s, NULL, ">fd", &f, &d), 0);
    PF_ASSERT_ALWAYS(f == 1.5f && d == -2.25);
    CHECK_BYTES(&s, "\x3F\xC0\0\0\xC0\x02\0\0\0\0\0\0");

    PF_ASSERT_ALWAYS_EQ(pstrpack(&s, "<fd", 1.5, -2.25), 0);
    CHECK_BYTES(&s, "\0\0\xC0\x3F\0\0\0\0\0\0\x02\xC0");

    PF_ASSERT_ALWAYS_EQ(pstrpack(&s, "<fd", -INFINITY, (double)NAN), 0);
    PF_ASSERT_ALWAYS_EQ(pstrunpack(&s, NULL, "<fd", &f, &d), 0);
    PF_ASSERT_ALWAYS(isinf(f) && f < 0 && isnan(d));
    pstrclear(&s);

    PF_ASSERT_ALWAYS_EQ(pstrpack(&s, "<f", (double)FLT_MAX), 0);
    PF_ASSERT_ALWAYS_EQ(pstrpack(&s, "<f", 1e300), PSTRING_ERANGE);
    PF_ASSERT_ALWAYS_EQ(pstrpack(&s, "<f", -1e300), PSTRING_ERANGE);
    PF_ASSERT_ALWAYS_EQ(pstrlen(&s), 4);
    pstrfree(&s);
    return 0;
}

int test_pack_arrays(int seed, int rep) {
    static const uint16_t shorts[3] = { 1, 2, 0xABCD };
    static const int32_t ints[1] = { -2 };
    static const double doubles[2] = { 0.5, -1 };
    static const bool bools[2] = { true, false };
    pstring_t s = { 0 };

    const char *formats[] = { "<3H1i2d2?0I", ">3H1i2d2?0I", "=3H1i2d2?0I" };
    for (size_t i = 0; i < 3; i++) {
        uint16_t H[3] = { 0 };
        int32_t I[1] = { 0 };
        double d[2] = { 0 };
        bool b[2] = { false, true };
        uint32_t none = 7;

        PF_ASSERT_ALWAYS_EQ(
            pstrpack(&s, formats[i], shorts, ints, doubles, bools, &none), 0
        );
        PF_ASSERT_ALWAYS_EQ(pstrlen(&s), 6 + 4 + 16 + 2);
        PF_ASSERT_ALWAYS_EQ(
            pstrunpack(&s, NULL, formats[i], H, I, d, b, &none), 0
        );
        PF_ASSERT_ALWAYS(!memcmp(H, shorts, sizeof(H)) && I[0] == -2);
        PF_ASSERT_ALWAYS(d[0] == 0.5 && d[1] == -1);
        PF_ASSERT_ALWAYS(b[0] && !b[1] && none == 7);
        pstrclear(&s);
    }

    PF_ASSERT_ALWAYS_EQ(pstrpack(&s, ">3H", shorts), 0);
    CHECK_BYTES(&s, "\0\1\0\2\xAB\xCD");
    PF_ASSERT_ALWAYS_EQ(pstrpack(&s, "<3H", shorts), 0);
    CHECK_BYTES(&s, "\1\0\2\0\xCD\xAB");
    pstrfree(&s);
    return 0;
}

int test_pack_strings(int seed, int rep) {
    pstring_t s = { 0 }, a, b, c;

    PF_ASSERT_ALWAYS_EQ(
        pstrpack(&s, ">4sH/s*s", PSTR("ab"), PSTR("name"), PSTR("rest")), 0
    );
    PF_ASSERT_ALWAYS_EQ(pstrunpack(&s, NULL, ">4sH/s*s ", &a, &b, &c), 0);
    PF_ASSERT_ALWAYS(pstrequalb(&a, "ab\0\0", 4));
    PF_ASSERT_ALWAYS(pstrequals(&b, "name", 0));
    PF_ASSERT_ALWAYS(pstrequals(&c, "rest", 0));
    PF_ASSERT_ALWAYS(!pstrowned(&b) && pstrbuf(&b) == pstrbuf(&s) + 6);
    CHECK_BYTES(&s, "ab\0\0\0\4namerest");

    /* every type of length, and empty strings */
    pstring_t empty = { 0 };
    PF_ASSERT_ALWAYS_EQ(
        pstrpack(
            &s,
            "<B/sI/sQ/s0ss*s",
            PSTR("x"),
            &empty,
            PSTR("y"),
            &empty,
            PSTR("z"),
            &empty
        ),
        0
    );
    CHECK_BYTES(&s, "\1x\0\0\0\0\1\0\0\0\0\0\0\0yz");

    /* the string itself, which moves when it grows */
    for (int i = 0; i < 6; i++) {
        size_t length = pstrlen(&s);
        PF_ASSERT_ALWAYS_EQ(pstrpack(&s, "<BI/s*s", 'a' + i, &s, &s), 0);
        PF_ASSERT_ALWAYS_EQ(pstrlen(&s), 3 * length + 5);
        PF_ASSERT_ALWAYS_EQ(pstrget(&s, length), 'a' + i);
        PF_ASSERT_ALWAYS(
            !memcmp(pstrbuf(&s), pstrbuf(&s) + length + 5, length)
        );
    }

    /* a slice can be replaced by the rest of itself */
    pstring_t rest = BYTES("\1a\2bc\0");
    const char *expected[] = { "a", "bc", "" };
    for (size_t i = 0; i < 3; i++) {
        PF_ASSERT_ALWAYS_EQ(pstrunpack(&rest, NULL, "<B/s*s", &a, &rest), 0);
        PF_ASSERT_ALWAYS(pstrequalb(&a, expected[i], strlen(expected[i])));
    }
    PF_ASSERT_ALWAYS_EQ(pstrlen(&rest), 0);

    /* too long */
    pstrclear(&s);
    PF_ASSERT_ALWAYS_EQ(pstrpack(&s, "<2s", PSTR("abc")), PSTRING_ERANGE);
    pstring_t big = { 0 };
    PF_ASSERT_ALWAYS_EQ(pstrrepeat(&big, PSTR("x"), 255), 0);
    PF_ASSERT_ALWAYS_EQ(pstrpack(&s, "<B/s", &big), 0);
    PF_ASSERT_ALWAYS_EQ(pstrlen(&s), 256);
    PF_ASSERT_ALWAYS_EQ(pstrcatc(&big, 'x'), 0);
    PF_ASSERT_ALWAYS_EQ(pstrpack(&s, "<B/s", &big), PSTRING_ERANGE);
    PF_ASSERT_ALWAYS_EQ(pstrlen(&s), 256);

    pstrfree(&big);
    pstrfree(&s);
    return 0;
}

int test_pack_short(int seed, int rep) {
    static const char data[] = "\1\0\2\0\0\0abcd";
    uint16_t id = 7;
    pstring_t str = PSTRWRAP("old"), tail = str;
    size_t length = 9;

    /* every prefix is too short, and leaves the outputs alone */
    for (size_t i = 0; i <= 10; i++) {
        pstring_t s;
        PF_ASSERT_ALWAYS_EQ(pstrwrapb(&s, (char *)data, i, i), 0);
        int rc = pstrunpack(&s, &length, "<HI/s2s", &id, &str, &tail);

        if (i < 10) {
            PF_ASSERT_ALWAYS_EQ(rc, PSTRING_ENODATA);
            PF_ASSERT_ALWAYS(id == 7 && length == 9);
            PF_ASSERT_ALWAYS(pstrequals(&str, "old", 0));
            PF_ASSERT_ALWAYS(pstrequals(&tail, "old", 0));
        } else {
            PF_ASSERT_ALWAYS(rc == 0 && id == 1 && length == 10);
            PF_ASSERT_ALWAYS(pstrequals(&str, "ab", 0));
            PF_ASSERT_ALWAYS(pstrequals(&tail, "cd", 0));
        }
    }

    /* lengths that would overflow */
    pstring_t huge = BYTES("\xFF\xFF\xFF\xFF\xFF\xFF\xFF\xFFx");
    PF_ASSERT_ALWAYS_EQ(pstrunpack(&huge, NULL, "<Q/s", &str), PSTRING_ENODATA);
    PF_ASSERT_ALWAYS_EQ(pstrunpack(&huge, NULL, "<I/s", &str), PSTRING_ENODATA);

    /* data is left */
    PF_ASSERT_ALWAYS_EQ(pstrunpack(&huge, NULL, "<8x"), PSTRING_EINVAL);

    /* a wrong format is not mistaken for missing data */
    pstring_t none = { 0 };
    PF_ASSERT_ALWAYS_EQ(pstrunpack(&none, NULL, "<Hk", &id), PSTRING_EINVAL);
    return 0;
}

int test_pack_errors(int seed, int rep) {
    static const char *const invalid[] = {
        "",    "x",    "@x",    "<k",  "<4",   "<x<x",  "<*",   "<*x",  "<*sx",
        "</s", "<h/s", "<2H/s", "<H/", "<H/x", "<H/2s", "<x/s", "<-1x", "<2*s",
    };
    pstring_t s = { 0 };
    size_t size = 7;
    uint16_t H[2] = { 1, 2 };

    PF_ASSERT_ALWAYS_EQ(pstrcats(&s, "ab", 0), 0);
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
        const char *fmt = invalid[i];
        PF_ASSERT_ALWAYS_EQ(pstrpacksize(&size, fmt), PSTRING_EINVAL);
        PF_ASSERT_ALWAYS_EQ(pstrpack(&s, fmt, H, H), PSTRING_EINVAL);
        PF_ASSERT_ALWAYS_EQ(pstrunpack(&s, NULL, fmt, H, H), PSTRING_EINVAL);
    }

    static const struct {
        const char *fmt;
        int min, max;
    } ranges[] = {
        { "<b", -128, 127 },
        { "<B", 0, 255 },
        { "<h", -32768, 32767 },
        { "<H", 0, 65535 },
    };
    for (size_t i = 0; i < sizeof(ranges) / sizeof(ranges[0]); i++) {
        const char *fmt = ranges[i].fmt;
        int min = ranges[i].min, max = ranges[i].max;
        pstring_t tmp = { 0 };
        PF_ASSERT_ALWAYS_EQ(pstrpack(&tmp, fmt, min), 0);
        PF_ASSERT_ALWAYS_EQ(pstrpack(&tmp, fmt, max), 0);
        PF_ASSERT_ALWAYS_EQ(pstrpack(&s, fmt, min - 1), PSTRING_ERANGE);
        PF_ASSERT_ALWAYS_EQ(pstrpack(&s, fmt, max + 1), PSTRING_ERANGE);
        pstrfree(&tmp);
    }

    PF_ASSERT_ALWAYS_EQ(pstrpack(NULL, "<"), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrpack(&s, NULL), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(
        pstrpack(&s, "<B2H", 1, (uint16_t *)NULL), PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS_EQ(pstrpack(&s, "<*s", (pstring_t *)NULL), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrunpack(NULL, NULL, "<"), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrunpack(&s, NULL, NULL), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(
        pstrunpack(&s, NULL, "<H", (uint16_t *)NULL), PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS(pstrequals(&s, "ab", 0));

    /* errors are also thrown */
    volatile int caught = 0;
    PF_TRY(pf_exception_thread_stack(), PSTRING_EXCEPTION, 0) {
        pstrunpack(&s, NULL, "<Q", (uint64_t *)H);
    }
    PF_CATCH(e) { caught = e->code; }
    PF_TRY_END;
    PF_ASSERT_ALWAYS_EQ(caught, PSTRING_ENODATA);

    pstrfree(&s);
    return 0;
}

int test_pack_size(int seed, int rep) {
    size_t size = 7;

    PF_ASSERT_ALWAYS_EQ(pstrpacksize(&size, "<*s"), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrpacksize(&size, "<B/s"), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrpacksize(NULL, "<"), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrpacksize(&size, NULL), PSTRING_EINVAL);

    static const char *const large[] = {
        "<99999999999999999999999999x",
        "<18446744073709551615x",
        "<2305843009213693951Q",
        "<2305843009213693950x2305843009213693950x",
    };
    pstring_t s = { 0 };
    uint64_t Q = 0;
    for (size_t i = 0; i < sizeof(large) / sizeof(large[0]); i++) {
        PF_ASSERT_ALWAYS_EQ(pstrpacksize(&size, large[i]), PSTRING_ERANGE);
        PF_ASSERT_ALWAYS_EQ(pstrpack(&s, large[i], &Q), PSTRING_ERANGE);
    }
    PF_ASSERT_ALWAYS_EQ(size, 7);

    PF_ASSERT_ALWAYS_EQ(pstrpacksize(&size, "<"), 0);
    PF_ASSERT_ALWAYS_EQ(size, 0);
    PF_ASSERT_ALWAYS_EQ(pstrpacksize(&size, ">bBhHiIqQ?fd s 10s 3x 2I"), 0);
    PF_ASSERT_ALWAYS_EQ(size, 30 + 1 + 12 + 1 + 10 + 3 + 8);
    return 0;
}

const pf_test_t suite_pack[] = {
    { test_pack_integers, "/pstring/pack/integers" },
    { test_pack_unpack, "/pstring/pack/unpack" },
    { test_pack_floats, "/pstring/pack/floats" },
    { test_pack_arrays, "/pstring/pack/arrays" },
    { test_pack_strings, "/pstring/pack/strings" },
    { test_pack_short, "/pstring/pack/short" },
    { test_pack_errors, "/pstring/pack/errors" },
    { test_pack_size, "/pstring/pack/size" },
    { 0 },
};
