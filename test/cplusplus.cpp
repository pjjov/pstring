/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

/* Checks that the public headers work in C++, where the string literals have
   their own implementation. */

#include <pstring/pstring.h>

#ifdef PSTRING_TEST_SERDE
    #include <pstring/object.h>
    #include <pstring/serde.h>
#endif

#ifdef PSTRING_TEST_TEMPLATE
    #include <pstring/template.h>
#endif

#ifdef PSTRING_TEST_PCRE2
    #include <pstring/pattern/pcre2.h>
#endif

#ifdef PSTRING_TEST_ONIG
    #include <pstring/pattern/onig.h>
#endif

#ifdef PSTRING_TEST_POSIX
    #include <pstring/pattern/posix.h>
#endif

#include <cstdio>

#define CHECK(cond)                                            \
    do {                                                       \
        if (!(cond)) {                                         \
            std::fprintf(stderr, "%d: %s\n", __LINE__, #cond); \
            return 1;                                          \
        }                                                      \
    } while (0)

static const pstring_t global = PSTRWRAP("global");

#ifndef PSTRING_NO_PATTERN
static int check_pattern(const char *pattern) {
    pstring_t src = PSTRWRAP("key=value");
    pstrarray_t groups = { };

    CHECK(pstrmatch(pattern, &src, &groups) == PSTRING_TRUE);
    CHECK(groups.length == 3);
    CHECK(pstrequals(&groups.items[2], "value", 0));
    pstrarray_free(&groups);
    return 0;
}
#endif

#ifdef PSTRING_TEST_SERDE
static int point[2] = { 1, 2 };

static int point_fields(pserde_t *s, void *value) {
    int *p = static_cast<int *>(value);
    return pserde_int(s, "x", &p[0]) || pserde_int(s, "y", &p[1]);
}
#endif

int main() {
    pstring_t str = { };
    pstring_t slice = PSTRWRAP("slice");

    CHECK(pstrlen(&global) == 6 && !pstrowned(&global));
    CHECK(pstrlen(&slice) == 5 && pstrcap(&slice) == 5);
    CHECK(pstrsso(&str) && pstrlen(&str) == 0);

    CHECK(pstrcat(&str, PSTR("a, b")) == PSTRING_OK);
    CHECK(pstrrepl(&str, PSTR(", "), PSTR(" and "), 0) == PSTRING_OK);
    CHECK(pstrfmt(&str, " %P %d", &slice, 42) == PSTRING_OK);
    CHECK(pstrequals(&str, "a and b slice 42", 0));
    pstrfree(&str);

#ifdef PSTRING_TEST_SERDE
    str = pstring_t();
    CHECK(pstrfmt(&str, "%J", point_fields, &point) == PSTRING_OK);
    CHECK(pstrequals(&str, "{\"x\":1,\"y\":2}", 0));
    pstrfree(&str);
#endif

#ifndef PSTRING_NO_PATTERN
    (void)check_pattern;
#endif

#ifdef PSTRING_TEST_PCRE2
    CHECK(pstrexpr_register_pcre2(NULL) == PSTRING_OK);
    CHECK(check_pattern("pcre/(\\w+)=(\\w+)/") == 0);
#endif

#ifdef PSTRING_TEST_ONIG
    CHECK(pstrexpr_register_onig(NULL) == PSTRING_OK);
    CHECK(check_pattern("onig/(\\w+)=(\\w+)/") == 0);
#endif

#ifdef PSTRING_TEST_POSIX
    CHECK(pstrexpr_register_posix(NULL) == PSTRING_OK);
    CHECK(check_pattern("posix/([a-z]+)=([a-z]+)/") == 0);
#endif

    return 0;
}
