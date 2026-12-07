/*  pstring - fully-featured string library for C

    Copyright 2025-2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include <cpolyfill/assert.h>
#include <cpolyfill/test.h>

#include <pstring/glob.h>
#include <pstring/pstring.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
    #include <direct.h>
    #include <process.h>
    #define MKDIR(p) _mkdir(p)
    #define getpid _getpid
#else
    #include <sys/stat.h>
    #include <unistd.h>
    #define MKDIR(p) mkdir(p, 0755)
#endif

int test_glob_match_basic(int seed, int rep) {
    PF_ASSERT_ALWAYS(pstrglob_match("*.c", &PSTRWRAP("main.c"), 0));
    PF_ASSERT_ALWAYS(!(pstrglob_match("*.c", &PSTRWRAP("main.h"), 0)));
    PF_ASSERT_ALWAYS(pstrglob_match("?ain.c", &PSTRWRAP("main.c"), 0));
    PF_ASSERT_ALWAYS(pstrglob_match("m*.c", &PSTRWRAP("main.c"), 0));
    PF_ASSERT_ALWAYS(pstrglob_match("m*n.c", &PSTRWRAP("main.c"), 0));
    PF_ASSERT_ALWAYS(pstrglob_match("*", &PSTRWRAP("anything"), 0));
    PF_ASSERT_ALWAYS(pstrglob_match("exact", &PSTRWRAP("exact"), 0));
    PF_ASSERT_ALWAYS(!(pstrglob_match("exact", &PSTRWRAP("exacts"), 0)));
    return 0;
}

int test_glob_match_brackets(int seed, int rep) {
    PF_ASSERT_ALWAYS(pstrglob_match("[abc].c", &PSTRWRAP("a.c"), 0));
    PF_ASSERT_ALWAYS(!(pstrglob_match("[abc].c", &PSTRWRAP("d.c"), 0)));
    PF_ASSERT_ALWAYS(pstrglob_match("[a-c].c", &PSTRWRAP("b.c"), 0));
    PF_ASSERT_ALWAYS(!(pstrglob_match("[a-c].c", &PSTRWRAP("d.c"), 0)));
    PF_ASSERT_ALWAYS(pstrglob_match("[!abc].c", &PSTRWRAP("d.c"), 0));
    PF_ASSERT_ALWAYS(!(pstrglob_match("[!abc].c", &PSTRWRAP("a.c"), 0)));
    PF_ASSERT_ALWAYS(pstrglob_match("[^abc].c", &PSTRWRAP("d.c"), 0));
    return 0;
}

int test_glob_match_period(int seed, int rep) {
    PF_ASSERT_ALWAYS(!(pstrglob_match("*", &PSTRWRAP(".hidden"), 0)));
    PF_ASSERT_ALWAYS(pstrglob_match("*", &PSTRWRAP(".hidden"), PSTRGLOB_PERIOD));
    PF_ASSERT_ALWAYS(pstrglob_match(".*", &PSTRWRAP(".hidden"), 0));
    return 0;
}

int test_glob_match_escape(int seed, int rep) {
    PF_ASSERT_ALWAYS(pstrglob_match("a\\*b", &PSTRWRAP("a*b"), 0));
    PF_ASSERT_ALWAYS(!(pstrglob_match("a\\*b", &PSTRWRAP("ab"), 0)));
    PF_ASSERT_ALWAYS(
        pstrglob_match("a\\*b", &PSTRWRAP("a\\*b"), PSTRGLOB_NOESCAPE)
    );
    return 0;
}

int test_glob_match_errors(int seed, int rep) {
    PF_ASSERT_ALWAYS(PSTRTHROW_EINVAL == pstrglob_match(NULL, &PSTRWRAP("x"), 0));
    PF_ASSERT_ALWAYS(PSTRTHROW_EINVAL == pstrglob_match("x", NULL, 0));
    return 0;
}

int test_glob_match_classes(int seed, int rep) {
#define MATCH(pattern, name) pstrglob_match(pattern, PSTR(name), 0)
    PF_ASSERT_ALWAYS(MATCH("v[[:digit:]]", "v1"));
    PF_ASSERT_ALWAYS(!MATCH("v[[:digit:]]", "vx"));
    PF_ASSERT_ALWAYS(MATCH("[[:alpha:]_][[:alnum:]_]*", "_a9"));
    PF_ASSERT_ALWAYS(MATCH("[![:space:]]", "a"));
    PF_ASSERT_ALWAYS(!MATCH("[![:space:]]", " "));
    PF_ASSERT_ALWAYS(MATCH("[x[:upper:]0-3]", "2"));
    PF_ASSERT_ALWAYS(!MATCH("[[:bogus:]]", "b"));
    PF_ASSERT_ALWAYS(!MATCH("[[:alpha:]]", "š"));

    /* not classes */
    PF_ASSERT_ALWAYS(MATCH("[[:]", ":"));
    PF_ASSERT_ALWAYS(MATCH("[[:]", "["));
    PF_ASSERT_ALWAYS(MATCH("[]a]", "]"));
    PF_ASSERT_ALWAYS(MATCH("[a-]", "-"));
    PF_ASSERT_ALWAYS(MATCH("a[", "a["));
    PF_ASSERT_ALWAYS(MATCH("[abc", "[abc"));
    PF_ASSERT_ALWAYS(!MATCH("[.]a", ".a"));
    return 0;
}

int test_glob_match_unicode(int seed, int rep) {
    PF_ASSERT_ALWAYS(MATCH("?", "š"));
    PF_ASSERT_ALWAYS(!MATCH("??", "š"));
    PF_ASSERT_ALWAYS(MATCH("*?", "š"));
    PF_ASSERT_ALWAYS(!MATCH("*??", "š"));
    PF_ASSERT_ALWAYS(MATCH("[žš]ta", "šta"));
    PF_ASSERT_ALWAYS(MATCH("[а-я]", "ж"));
    PF_ASSERT_ALWAYS(!MATCH("[а-я]", "Ж"));
    PF_ASSERT_ALWAYS(MATCH("[!a]", "😀"));
    PF_ASSERT_ALWAYS(MATCH("*š*", "ašb"));

    /* invalid bytes are separate characters */
    PF_ASSERT_ALWAYS(MATCH("??", "\xC5\xC5"));
    PF_ASSERT_ALWAYS(MATCH("[\xC5]", "\xC5"));
    PF_ASSERT_ALWAYS(!MATCH("[\xC5]", "\xC6"));
    PF_ASSERT_ALWAYS(!MATCH("*\xA1", "š"));
#undef MATCH
    return 0;
}

int test_glob_match_nocase(int seed, int rep) {
    int flags = PSTRGLOB_NOCASE;
    PF_ASSERT_ALWAYS(pstrglob_match("*.JPG", PSTR("a.jpg"), flags));
    PF_ASSERT_ALWAYS(pstrglob_match("[a-c]x", PSTR("BX"), flags));
    PF_ASSERT_ALWAYS(!pstrglob_match("[!a-c]x", PSTR("BX"), flags));
    PF_ASSERT_ALWAYS(!pstrglob_match("@", PSTR("`"), flags));
    PF_ASSERT_ALWAYS(!pstrglob_match("Š", PSTR("š"), flags));
    PF_ASSERT_ALWAYS(!pstrglob_match("*.JPG", PSTR("a.jpg"), 0));
    return 0;
}

int test_glob_match_backtrack(int seed, int rep) {
    pstring_t name = { 0 }, pattern = { 0 };

    PF_ASSERT_ALWAYS(pstrglob_match("*a*b*c", PSTR("xaxbxbcxc"), 0));
    PF_ASSERT_ALWAYS(!pstrglob_match("*a*b*c", PSTR("xaxcxb"), 0));
    PF_ASSERT_ALWAYS(pstrglob_match("**a**", PSTR("a"), 0));
    PF_ASSERT_ALWAYS(pstrglob_match("***", PSTR(""), 0));

    /* would never end if every `*` was retried */
    PF_ASSERT_ALWAYS_EQ(pstrrepeat(&name, PSTR("a"), 2000), 0);
    PF_ASSERT_ALWAYS_EQ(pstrrepeat(&pattern, PSTR("a*"), 100), 0);
    PF_ASSERT_ALWAYS(pstrglob_match(pstrbuf(&pattern), &name, 0));
    PF_ASSERT_ALWAYS_EQ(pstrcatc(&pattern, 'b'), 0);
    PF_ASSERT_ALWAYS(!pstrglob_match(pstrbuf(&pattern), &name, 0));

    pstrfree(&name);
    pstrfree(&pattern);
    return 0;
}

static void make_tree(const char *root) {
    char path[512];
    MKDIR(root);

    snprintf(path, sizeof(path), "%s/a.c", root);
    fclose(fopen(path, "w"));
    snprintf(path, sizeof(path), "%s/b.c", root);
    fclose(fopen(path, "w"));
    snprintf(path, sizeof(path), "%s/c.h", root);
    fclose(fopen(path, "w"));

    snprintf(path, sizeof(path), "%s/sub", root);
    MKDIR(path);
    snprintf(path, sizeof(path), "%s/sub/d.c", root);
    fclose(fopen(path, "w"));
}

static void remove_tree(const char *root) {
    char path[512];
    snprintf(path, sizeof(path), "%s/a.c", root);
    remove(path);
    snprintf(path, sizeof(path), "%s/b.c", root);
    remove(path);
    snprintf(path, sizeof(path), "%s/c.h", root);
    remove(path);
    snprintf(path, sizeof(path), "%s/sub/d.c", root);
    remove(path);
    snprintf(path, sizeof(path), "%s/sub", root);
    remove(path);
    remove(root);
}

static int array_contains(pstrarray_t *arr, const char *needle) {
    for (size_t i = 0; i < arr->length; i++) {
        if (pstrequals(&arr->items[i], needle, 0))
            return 1;
    }
    return 0;
}

static pstring_t wrap(const char *s) {
    pstring_t str;
    pstrwrap(&str, (char *)s, 0, 0);
    return str;
}

int test_glob_filesystem(int seed, int rep) {
    char root[64];
    snprintf(root, sizeof(root), "pstring-glob-test-%d", getpid());
    make_tree(root);

    char pattern[128];
    pstring_t pat;
    pstrarray_t dst = { 0 };

    snprintf(pattern, sizeof(pattern), "%s/*.c", root);
    pat = wrap(pattern);
    PF_ASSERT_ALWAYS_EQ(pstrglob(&dst, &pat, 0, NULL), 0);
    PF_ASSERT_ALWAYS(dst.length == 2);

    char expect[128];
    snprintf(expect, sizeof(expect), "%s/a.c", root);
    PF_ASSERT_ALWAYS(array_contains(&dst, expect));
    snprintf(expect, sizeof(expect), "%s/b.c", root);
    PF_ASSERT_ALWAYS(array_contains(&dst, expect));
    pstrarray_free(&dst);

    snprintf(pattern, sizeof(pattern), "%s/*/*.c", root);
    pat = wrap(pattern);
    PF_ASSERT_ALWAYS_EQ(pstrglob(&dst, &pat, 0, NULL), 0);
    PF_ASSERT_ALWAYS(dst.length == 1);
    snprintf(expect, sizeof(expect), "%s/sub/d.c", root);
    PF_ASSERT_ALWAYS(array_contains(&dst, expect));
    pstrarray_free(&dst);

    snprintf(pattern, sizeof(pattern), "%s/*.nomatch", root);
    pat = wrap(pattern);
    PF_ASSERT_ALWAYS(PSTRING_ENOENT == pstrglob(&dst, &pat, 0, NULL));

    pat = wrap(pattern);
    PF_ASSERT_ALWAYS_EQ(pstrglob(&dst, &pat, PSTRGLOB_NOCHECK, NULL), 0);
    PF_ASSERT_ALWAYS(dst.length == 1);
    PF_ASSERT_ALWAYS(array_contains(&dst, pattern));
    pstrarray_free(&dst);

    remove_tree(root);
    return 0;
}

/* Globs `root/pattern` and writes the results to `out`, without `root/`. */
static void glob_all(
    pstring_t *out, const char *root, const char *pattern, int flags
) {
    pstring_t full = { 0 };
    pstrarray_t found = { 0 };

    pstrclear(out);
    PF_ASSERT_ALWAYS_EQ(pstrfmt(&full, "%s/%s", root, pattern), 0);
    int rc = pstrglob(&found, &full, flags, NULL);
    PF_ASSERT_ALWAYS(rc == PSTRING_OK || rc == PSTRING_ENOENT);

    for (size_t i = 0; i < found.length; i++)
        PF_ASSERT_ALWAYS_EQ(
            pstrfmt(out, "%s ", pstrbuf(&found.items[i]) + strlen(root) + 1), 0
        );

    pstrarray_free(&found);
    pstrfree(&full);
}

int test_glob_recursive(int seed, int rep) {
    char root[64];
    char path[128];
    pstring_t out = { 0 };
    int flags = PSTRGLOB_RECURSIVE;

    snprintf(root, sizeof(root), "pstring-glob-recursive-%d", getpid());
    make_tree(root);

#define EXPECT(pattern, flags, expected)      \
    glob_all(&out, root, pattern, flags);     \
    PF_ASSERT_ALWAYS_STR_EQ(pstrbuf(&out), expected)

    EXPECT("**/*.c", flags, "a.c b.c sub/d.c ");
    EXPECT("**/*.c", 0, "sub/d.c ");
    EXPECT("**", flags, "a.c b.c c.h sub sub/d.c ");
    EXPECT("**", flags | PSTRGLOB_MARK, "a.c b.c c.h sub/ sub/d.c ");
    EXPECT("**/d.c", flags, "sub/d.c ");
    EXPECT("sub/**/d.c", flags, "sub/d.c ");
    EXPECT("**/**/**/d.c", flags, "sub/d.c ");
    EXPECT("**/sub/**/d.c", flags, "sub/d.c ");
    EXPECT("**/*.nomatch", flags, "");
    EXPECT("*/", PSTRGLOB_MARK, "sub/ ");

    EXPECT("SUB/D.C", PSTRGLOB_NOCASE, "sub/d.c ");
    EXPECT("s\\ub/d.c", 0, "sub/d.c ");

    /* found through both `**` */
    snprintf(path, sizeof(path), "%s/sub/sub", root);
    PF_ASSERT_ALWAYS_EQ(MKDIR(path), 0);
    EXPECT("**/sub/**", flags, "sub/d.c sub/sub ");
    PF_ASSERT_ALWAYS_EQ(rmdir(path), 0);

#ifndef _WIN32
    /* links that lead to their own directory */
    snprintf(path, sizeof(path), "%s/sub/loop", root);
    PF_ASSERT_ALWAYS_EQ(symlink("..", path), 0);
    EXPECT("**/*.c", flags, "a.c b.c sub/d.c ");
    EXPECT("sub/**", flags, "sub/d.c sub/loop ");
    remove(path);
#endif
#undef EXPECT

    pstrfree(&out);
    remove_tree(root);
    return 0;
}

int test_glob_errors(int seed, int rep) {
    pstrarray_t dst = { 0 };
    PF_ASSERT_ALWAYS(PSTRTHROW_EINVAL == pstrglob(NULL, &PSTRWRAP("*"), 0, NULL));
    PF_ASSERT_ALWAYS(PSTRTHROW_EINVAL == pstrglob(&dst, NULL, 0, NULL));
    return 0;
}

static int brace_contains(pstrarray_t *arr, const char *needle) {
    for (size_t i = 0; i < arr->length; i++) {
        if (pstrequals(&arr->items[i], needle, 0))
            return 1;
    }
    return 0;
}

int test_brace_basic(int seed, int rep) {
    pstrarray_t out = { 0 };

    PF_ASSERT_ALWAYS_EQ(pstrbrace(&out, &PSTRWRAP("file.{c,h}"), NULL), 0);
    PF_ASSERT_ALWAYS(out.length == 2);
    PF_ASSERT_ALWAYS(brace_contains(&out, "file.c"));
    PF_ASSERT_ALWAYS(brace_contains(&out, "file.h"));
    pstrarray_free(&out);

    PF_ASSERT_ALWAYS_EQ(pstrbrace(&out, &PSTRWRAP("{a,b}{c,d}"), NULL), 0);
    PF_ASSERT_ALWAYS(out.length == 4);
    PF_ASSERT_ALWAYS(brace_contains(&out, "ac"));
    PF_ASSERT_ALWAYS(brace_contains(&out, "ad"));
    PF_ASSERT_ALWAYS(brace_contains(&out, "bc"));
    PF_ASSERT_ALWAYS(brace_contains(&out, "bd"));
    pstrarray_free(&out);

    /* a trailing empty alternative is preserved */
    PF_ASSERT_ALWAYS_EQ(pstrbrace(&out, &PSTRWRAP("{a,}"), NULL), 0);
    PF_ASSERT_ALWAYS(out.length == 2);
    PF_ASSERT_ALWAYS(brace_contains(&out, "a"));
    PF_ASSERT_ALWAYS(brace_contains(&out, ""));
    pstrarray_free(&out);

    /* no braces at all: the pattern passes through unchanged */
    PF_ASSERT_ALWAYS_EQ(pstrbrace(&out, &PSTRWRAP("plain"), NULL), 0);
    PF_ASSERT_ALWAYS(out.length == 1);
    PF_ASSERT_ALWAYS(brace_contains(&out, "plain"));
    pstrarray_free(&out);

    return 0;
}

int test_brace_nested(int seed, int rep) {
    pstrarray_t out = { 0 };

    PF_ASSERT_ALWAYS_EQ(pstrbrace(&out, &PSTRWRAP("a{b,c{d,e}}f"), NULL), 0);
    PF_ASSERT_ALWAYS(out.length == 3);
    PF_ASSERT_ALWAYS(brace_contains(&out, "abf"));
    PF_ASSERT_ALWAYS(brace_contains(&out, "acdf"));
    PF_ASSERT_ALWAYS(brace_contains(&out, "acef"));
    pstrarray_free(&out);

    return 0;
}

int test_brace_no_comma(int seed, int rep) {
    pstrarray_t out = { 0 };

    /* a brace group with no top-level comma is not a valid brace
       expression, so its braces stay literal ... */
    PF_ASSERT_ALWAYS_EQ(pstrbrace(&out, &PSTRWRAP("{lonely}"), NULL), 0);
    PF_ASSERT_ALWAYS(out.length == 1);
    PF_ASSERT_ALWAYS(brace_contains(&out, "{lonely}"));
    pstrarray_free(&out);

    /* ... but an inner comma-bearing pair inside a comma-less outer
       pair still expands, since the outer '{' just becomes literal
       text and scanning continues right after it (matching the common
       shell behaviour for this exact case) */
    PF_ASSERT_ALWAYS_EQ(pstrbrace(&out, &PSTRWRAP("{a{b,c}}"), NULL), 0);
    PF_ASSERT_ALWAYS(out.length == 2);
    PF_ASSERT_ALWAYS(brace_contains(&out, "{ab}"));
    PF_ASSERT_ALWAYS(brace_contains(&out, "{ac}"));
    pstrarray_free(&out);

    return 0;
}

int test_brace_escape(int seed, int rep) {
    pstrarray_t out = { 0 };

    PF_ASSERT_ALWAYS_EQ(pstrbrace(&out, &PSTRWRAP("a\\{b,c}d"), NULL), 0);
    PF_ASSERT_ALWAYS(out.length == 1);
    PF_ASSERT_ALWAYS(brace_contains(&out, "a{b,c}d"));
    pstrarray_free(&out);

    PF_ASSERT_ALWAYS_EQ(pstrbrace(&out, &PSTRWRAP("{a\\,b,c}"), NULL), 0);
    PF_ASSERT_ALWAYS(out.length == 2);
    PF_ASSERT_ALWAYS(brace_contains(&out, "a,b"));
    PF_ASSERT_ALWAYS(brace_contains(&out, "c"));
    pstrarray_free(&out);

    return 0;
}

int test_brace_multiple_groups(int seed, int rep) {
    pstrarray_t out = { 0 };

    /* results accumulate across repeated calls into the same dst,
       same as pstrglob */
    PF_ASSERT_ALWAYS_EQ(pstrbrace(&out, &PSTRWRAP("{a,b}"), NULL), 0);
    PF_ASSERT_ALWAYS_EQ(pstrbrace(&out, &PSTRWRAP("{c,d}"), NULL), 0);
    PF_ASSERT_ALWAYS(out.length == 4);
    PF_ASSERT_ALWAYS(brace_contains(&out, "a"));
    PF_ASSERT_ALWAYS(brace_contains(&out, "b"));
    PF_ASSERT_ALWAYS(brace_contains(&out, "c"));
    PF_ASSERT_ALWAYS(brace_contains(&out, "d"));
    pstrarray_free(&out);

    return 0;
}

int test_brace_range(int seed, int rep) {
    static const char *const cases[][2] = {
        { "{1..3}", "1 2 3" },
        { "{3..1}", "3 2 1" },
        { "a{1..2}b{x,y}", "a1bx a1by a2bx a2by" },
        { "{08..11}", "08 09 10 11" },
        { "{1..010..4}", "001 005 009" },
        { "{-1..1}", "-1 0 1" },
        { "{-01..1}", "-01 000 001" },
        { "{0..10..5}", "0 5 10" },
        { "{10..0..-5}", "10 5 0" },
        { "{1..2..0}", "1 2" },
        { "{5..5}", "5" },
        { "{a..e..2}", "a c e" },
        { "{c..a}", "c b a" },
        { "{{1..2},x}", "1 2 x" },
        { "{9223372036854775806..9223372036854775807}",
          "9223372036854775806 9223372036854775807" },
        /* not ranges */
        { "{1..}", "{1..}" },
        { "{..2}", "{..2}" },
        { "{1...2}", "{1...2}" },
        { "{1..a}", "{1..a}" },
        { "{1..2..}", "{1..2..}" },
        { "{1..2..x}", "{1..2..x}" },
        { "{aa..bb}", "{aa..bb}" },
        { "\\{1..2}", "{1..2}" },
        { "{1.2}", "{1.2}" },
    };
    pstring_t joined = { 0 };

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        pstrarray_t out = { 0 };
        pstring_t pattern = wrap(cases[i][0]);

        pstrclear(&joined);
        PF_ASSERT_ALWAYS_EQ(pstrbrace(&out, &pattern, NULL), 0);
        PF_ASSERT_ALWAYS_EQ(
            pstrjoinsep(&joined, out.items, out.length, PSTR(" ")), 0
        );
        PF_ASSERT_ALWAYS_STR_EQ(pstrbuf(&joined), cases[i][1]);
        pstrarray_free(&out);
    }

    pstrarray_t out = { 0 };
    PF_ASSERT_ALWAYS_EQ(pstrbrace(&out, PSTR("{1..65536}"), NULL), 0);
    PF_ASSERT_ALWAYS(out.length == 65536);
    pstrarray_free(&out);
    PF_ASSERT_ALWAYS_EQ(
        pstrbrace(&out, PSTR("{1..65537}"), NULL), PSTRING_ERANGE
    );
    PF_ASSERT_ALWAYS_EQ(
        pstrbrace(
            &out, PSTR("{-9223372036854775808..9223372036854775807}"), NULL
        ),
        PSTRING_ERANGE
    );

    /* deep nesting doesn't overflow the stack */
    pstrclear(&joined);
    PF_ASSERT_ALWAYS_EQ(pstrrepeat(&joined, PSTR("{"), 5000), 0);
    PF_ASSERT_ALWAYS_EQ(pstrbrace(&out, &joined, NULL), 0);
    PF_ASSERT_ALWAYS(out.length == 1 && pstrequal(&out.items[0], &joined));
    pstrarray_free(&out);
    pstrclear(&joined);
    PF_ASSERT_ALWAYS_EQ(pstrrepeat(&joined, PSTR("{1..1}"), 5000), 0);
    PF_ASSERT_ALWAYS_EQ(pstrbrace(&out, &joined, NULL), PSTRING_ERANGE);

    pstrfree(&joined);
    return 0;
}

int test_brace_errors(int seed, int rep) {
    pstrarray_t out = { 0 };
    PF_ASSERT_ALWAYS(PSTRTHROW_EINVAL == pstrbrace(NULL, &PSTRWRAP("{a,b}"), NULL));
    PF_ASSERT_ALWAYS(PSTRTHROW_EINVAL == pstrbrace(&out, NULL, NULL));
    return 0;
}

const pf_test_t suite_glob[] = {
    { test_glob_match_basic, "/pstring/glob/match_basic" },
    { test_glob_match_brackets, "/pstring/glob/match_brackets" },
    { test_glob_match_period, "/pstring/glob/match_period" },
    { test_glob_match_escape, "/pstring/glob/match_escape" },
    { test_glob_match_errors, "/pstring/glob/match_errors" },
    { test_glob_match_classes, "/pstring/glob/match_classes" },
    { test_glob_match_unicode, "/pstring/glob/match_unicode" },
    { test_glob_match_nocase, "/pstring/glob/match_nocase" },
    { test_glob_match_backtrack, "/pstring/glob/match_backtrack" },
    { test_glob_filesystem, "/pstring/glob/filesystem" },
    { test_glob_errors, "/pstring/glob/errors" },
    { test_glob_recursive, "/pstring/glob/recursive" },
    { test_brace_basic, "/pstring/glob/brace_basic" },
    { test_brace_nested, "/pstring/glob/brace_nested" },
    { test_brace_no_comma, "/pstring/glob/brace_no_comma" },
    { test_brace_escape, "/pstring/glob/brace_escape" },
    { test_brace_multiple_groups, "/pstring/glob/brace_multiple_groups" },
    { test_brace_range, "/pstring/glob/brace_range" },
    { test_brace_errors, "/pstring/glob/brace_errors" },
    { 0 },
};
