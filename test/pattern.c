/*  pstring - fully-featured string library for C

    Copyright 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include <cpolyfill/assert.h>
#include <cpolyfill/exception.h>
#include <cpolyfill/test.h>

#include <pstring/pattern.h>
#include <pstring/pstring.h>

#include <allocator.h>
#include <allocator_std.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* libonig overrides the C library's regcomp, see meson_options.txt */
#if !defined(_WIN32) && !defined(PSTRING_TEST_ONIG)
    #define TEST_POSIX
    #include <pstring/pattern/posix.h>
#endif

#ifdef PSTRING_TEST_PCRE2
    #include <pstring/pattern/pcre2.h>
#endif

#ifdef PSTRING_TEST_ONIG
    #include <pstring/pattern/onig.h>
#endif

#include <cpolyfill/threads.h>

#if PF_HAS_THREADS && !defined(PSTREXPR_SINGLE_THREADED)
    #define TEST_THREADS
#endif

/* A counting allocator, used to detect leaks in compiled patterns. */

typedef struct counting_t {
    allocator_t base;
    long live;
} counting_t;

static void *counting_fn(
    allocator_t *self, void *ptr, size_t old, size_t size, size_t zalign
) {
    counting_t *counting = (counting_t *)self;
    void *out = standard_allocator_fn(self, ptr, old, size, zalign);

    if (!ptr && out)
        counting->live++;
    else if (ptr && size == 0)
        counting->live--;
    return out;
}

/* Toy engines. "lit" searches for a literal substring using `%` to escape
   characters, which makes it independent of any third-party library. */

typedef struct lit_t {
    char *needle;
    size_t length;
} lit_t;

static int lit_compile(
    void **prog,
    struct pstrexpr_info *info,
    const pstring_t *pattern,
    const pstring_t *flags,
    allocator_t *alloc,
    void *user
) {
    (void)user;

    unsigned props = 0;
    for (size_t i = 0; i < pstrlen(flags); i++) {
        if (pstrget(flags, i) == 'w') /* fails without a description */
            return PSTRING_EINVAL;
        if (pstrget(flags, i) != 'u') {
            strcpy(info->message, "bad flag");
            info->offset = pstrlen(pattern) + 1 + i;
            return PSTRING_EINVAL;
        }
        props |= PSTREXPR_UTF8;
    }

    lit_t *lit = allocate(alloc, sizeof(*lit));
    char *needle = allocate(alloc, pstrlen(pattern) + 1);
    if (!lit || !needle) {
        deallocate(alloc, lit, sizeof(*lit));
        deallocate(alloc, needle, pstrlen(pattern) + 1);
        return PSTRING_ENOMEM;
    }

    size_t length = 0;
    for (size_t i = 0; i < pstrlen(pattern); i++) {
        char c = pstrget(pattern, i);
        if (c == '%' && i + 1 < pstrlen(pattern))
            c = pstrget(pattern, ++i);
        needle[length++] = c;
    }

    lit->needle = needle;
    lit->length = length;
    info->groups = 0;
    info->props = props;
    *prog = lit;
    return PSTRING_OK;
}

static void lit_destroy(void *prog, allocator_t *alloc, void *user) {
    (void)user;
    lit_t *lit = prog;
    deallocate(alloc, lit->needle, lit->length + 1 + 0 * sizeof(*lit));
    deallocate(alloc, lit, sizeof(*lit));
}

static int lit_exec(
    void *prog,
    const char *subject,
    size_t length,
    size_t start,
    pstrexpr_span_t *spans,
    size_t nspans,
    void *user
) {
    (void)user;
    (void)nspans;
    lit_t *lit = prog;

    if (lit->length == 0) {
        spans[0].start = spans[0].end = start;
        return PSTRING_TRUE;
    }

    pstring_t haystack, needle;
    pstrwrapb(
        &haystack, (char *)subject + start, length - start, length - start
    );
    pstrwrapb(&needle, lit->needle, lit->length, lit->length);

    char *found = pstrstr(&haystack, &needle);
    if (!found)
        return PSTRING_FALSE;

    spans[0].start = (size_t)(found - subject);
    spans[0].end = spans[0].start + lit->length;
    return PSTRING_TRUE;
}

/* "litq" calls the whole match "all", and reports "bad" as a group it
   doesn't have. */
static int litq_group(void *prog, const pstring_t *name, void *user) {
    (void)prog;
    (void)user;
    if (pstrequals(name, "all", 0))
        return 0;
    if (pstrequals(name, "bad", 0))
        return 5;
    if (pstrequals(name, "fail", 0))
        return PSTRING_EINVAL;
    return PSTRING_ENOENT;
}

static int litq_quote(pstring_t *out, const pstring_t *text, void *user) {
    (void)user;
    int rc = pstrcats(out, "<", 1);
    if (!rc)
        rc = pstrcat(out, text);
    if (!rc)
        rc = pstrcats(out, ">", 1);
    return rc;
}

/* Matches everything. Marked as a regex flavour, to test the "re" alias. */
static int any_exec(
    void *prog,
    const char *subject,
    size_t length,
    size_t start,
    pstrexpr_span_t *spans,
    size_t nspans,
    void *user
) {
    (void)prog;
    (void)subject;
    (void)length;
    (void)nspans;
    (void)user;
    spans[0].start = spans[0].end = start;
    return PSTRING_TRUE;
}

static const struct pstrexpr_vt lit_vt = {
    "lit", 0, '%', lit_compile, lit_destroy, lit_exec, NULL, NULL,
};

static const struct pstrexpr_vt litq_vt = {
    "litq", 0, 0, lit_compile, lit_destroy, lit_exec, litq_group, litq_quote,
};

static const struct pstrexpr_vt any_vt = {
    "any", PSTREXPR_REGEX, 0, lit_compile, lit_destroy, any_exec, NULL, NULL,
};

static int initialized;
static int generic_missing;
static int generic_first;

static void init(void) {
    if (initialized)
        return;
    initialized = 1;

    pstrexpr_register("lit", &lit_vt, NULL);
    pstrexpr_register("litq", &litq_vt, NULL);

    /* only engines marked as regex flavours get the generic prefix */
    generic_missing = pstrmatch("/x/", PSTR("x"), NULL) == PSTRING_ENOENT
        && pstrmatch("re/x/", PSTR("x"), NULL) == PSTRING_ENOENT;

    /* ... and the first one to register keeps it */
    pstrexpr_register("any", &any_vt, NULL);
    generic_first = pstrmatch("re/zzz/", PSTR("abc"), NULL) == PSTRING_TRUE
        && pstrmatch("/zzz/", PSTR("abc"), NULL) == PSTRING_TRUE;

#ifdef TEST_POSIX
    pstrexpr_register_posix(NULL);
#endif
#ifdef PSTRING_TEST_PCRE2
    pstrexpr_register_pcre2(NULL);
#endif
#ifdef PSTRING_TEST_ONIG
    pstrexpr_register_onig(NULL);
#endif
}

static void own(pstring_t *str, const char *text) {
    *str = (pstring_t) { 0 };
    pstrnew(str, text, 0, NULL);
}

static int part_is(const pstrarray_t *array, size_t i, const char *text) {
    return i < array->length && pstrequals(&array->items[i], text, 0);
}

/* Tests */

int test_pattern_syntax(int seed, int rep) {
    init();
    PF_ASSERT_ALWAYS(generic_missing);

    PF_ASSERT_ALWAYS(pstrmatch("lit/abc/", PSTR("xxabcxx"), NULL) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(pstrmatch("lit/abd/", PSTR("xxabcxx"), NULL) == PSTRING_FALSE);

    /* delimiters */
    PF_ASSERT_ALWAYS(pstrmatch("lit:abc:", PSTR("abc"), NULL) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(pstrmatch("lit|abc|", PSTR("abc"), NULL) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(pstrmatch("lit#abc#", PSTR("abc"), NULL) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(pstrmatch("lit(abc)", PSTR("abc"), NULL) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(pstrmatch("lit[abc]", PSTR("abc"), NULL) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(pstrmatch("lit{abc}", PSTR("abc"), NULL) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(pstrmatch("lit<abc>", PSTR("abc"), NULL) == PSTRING_TRUE);

    /* brackets nest, other delimiters need to be escaped */
    PF_ASSERT_ALWAYS(pstrmatch("lit(a(b)c)", PSTR("xa(b)cx"), NULL) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(pstrmatch("lit/a%/b/", PSTR("a/b"), NULL) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(pstrmatch("lit(a%)b)", PSTR("a)b"), NULL) == PSTRING_TRUE);

    /* flags */
    PF_ASSERT_ALWAYS(pstrmatch("lit/abc/u", PSTR("abc"), NULL) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(pstrmatch("lit/abc/q", PSTR("abc"), NULL) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrmatch("lit/a/b/", PSTR("a"), NULL) == PSTRING_EINVAL);

    /* malformed patterns */
    PF_ASSERT_ALWAYS(pstrmatch("lit/abc", PSTR("abc"), NULL) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrmatch("lit/abc%/", PSTR("abc/"), NULL) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrmatch("lit/abc%", PSTR("abc"), NULL) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrmatch("lit(a(b)", PSTR("ab"), NULL) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrmatch("lit%abc%", PSTR("abc"), NULL) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrmatch("lit\\abc\\", PSTR("abc"), NULL) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrmatch("lit abc ", PSTR("abc"), NULL) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrmatch("lit", PSTR("abc"), NULL) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrmatch("nope/abc/", PSTR("abc"), NULL) == PSTRING_ENOENT);
    PF_ASSERT_ALWAYS(
        pstrmatch("0123456789012345678901234567890123/a/", PSTR("a"), NULL)
        == PSTRING_ENOENT
    );

    /* invalid arguments */
    PF_ASSERT_ALWAYS(pstrmatch(NULL, PSTR("abc"), NULL) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrmatch("", PSTR("abc"), NULL) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrmatch("lit/a/", NULL, NULL) == PSTRING_EINVAL);
    return 0;
}

int test_pattern_register(int seed, int rep) {
    init();

    PF_ASSERT_ALWAYS(pstrexpr_register(NULL, &lit_vt, NULL) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrexpr_register("", &lit_vt, NULL) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrexpr_register("a-b", &lit_vt, NULL) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrexpr_register("x/y", &lit_vt, NULL) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrexpr_register("fresh", NULL, NULL) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(
        pstrexpr_register("0123456789012345678901234567890123", &lit_vt, NULL)
        == PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS(pstrexpr_register("lit", &lit_vt, NULL) == PSTRING_EEXIST);

    struct pstrexpr_vt broken = lit_vt;
    broken.exec = NULL;
    PF_ASSERT_ALWAYS(pstrexpr_register("broken", &broken, NULL) == PSTRING_EINVAL);

    broken = lit_vt;
    broken.escape = 'a';
    PF_ASSERT_ALWAYS(pstrexpr_register("broken", &broken, NULL) == PSTRING_EINVAL);

    PF_ASSERT_ALWAYS(pstrexpr_alias("who", "missing") == PSTRING_ENOENT);
    PF_ASSERT_ALWAYS(pstrexpr_alias("lit", "litq") == PSTRING_EEXIST);
    PF_ASSERT_ALWAYS(pstrexpr_alias("a-b", "lit") == PSTRING_EINVAL);
    return 0;
}

int test_pattern_alias(int seed, int rep) {
    init();
    PF_ASSERT_ALWAYS(generic_first);

    /* the same pattern changes meaning when "re" is rebound, which also
       shows that the cache doesn't hold on to stale patterns */
    PF_ASSERT_ALWAYS(pstrmatch("re/zzz/", PSTR("abc"), NULL) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(pstrexpr_alias("re", "lit") == PSTRING_OK);
    PF_ASSERT_ALWAYS(pstrmatch("re/zzz/", PSTR("abc"), NULL) == PSTRING_FALSE);
    PF_ASSERT_ALWAYS(pstrmatch("/b/", PSTR("abc"), NULL) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(pstrexpr_alias("re", "any") == PSTRING_OK);
    PF_ASSERT_ALWAYS(pstrmatch("re/zzz/", PSTR("abc"), NULL) == PSTRING_TRUE);

    /* custom aliases */
    PF_ASSERT_ALWAYS(pstrexpr_alias("literal", "lit") == PSTRING_OK);
    PF_ASSERT_ALWAYS(pstrmatch("literal/b/", PSTR("abc"), NULL) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(pstrexpr_alias("literal", "any") == PSTRING_OK);
    PF_ASSERT_ALWAYS(pstrmatch("literal/zzz/", PSTR("abc"), NULL) == PSTRING_TRUE);
    return 0;
}

int test_pattern_compile(int seed, int rep) {
    init();

    counting_t counting = { { counting_fn }, 0 };
    pstrexpr_t *expr = (pstrexpr_t *)1;

    PF_ASSERT_ALWAYS(pstrexpr_compile(&expr, "nope/a/", NULL) == PSTRING_ENOENT);
    PF_ASSERT_ALWAYS_NULL(expr);
    PF_ASSERT_ALWAYS(pstrexpr_compile(&expr, "lit/a/z", &counting.base) < 0);
    PF_ASSERT_ALWAYS_NULL(expr);
    PF_ASSERT_ALWAYS(pstrexpr_compile(NULL, "lit/a/", NULL) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(counting.live == 0);

    PF_ASSERT_ALWAYS_EQ(pstrexpr_compile(&expr, "lit/abc/", &counting.base), 0);
    PF_ASSERT_ALWAYS_NOT_NULL(expr);
    PF_ASSERT_ALWAYS(counting.live > 0);
    PF_ASSERT_ALWAYS(pstrexpr_groups(expr) == 0);

    pstrarray_t caps = { 0 };
    PF_ASSERT_ALWAYS(pstrexpr_match(expr, PSTR("--abc--"), &caps) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(caps.length == 1);
    PF_ASSERT_ALWAYS(part_is(&caps, 0, "abc"));
    PF_ASSERT_ALWAYS(pstrexpr_match(expr, PSTR("--abd--"), &caps) == PSTRING_FALSE);
    PF_ASSERT_ALWAYS(caps.length == 0);
    pstrarray_free(&caps);

    PF_ASSERT_ALWAYS(pstrexpr_match(NULL, PSTR("abc"), NULL) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrexpr_match(expr, NULL, NULL) == PSTRING_EINVAL);

    pstrexpr_free(expr);
    PF_ASSERT_ALWAYS(counting.live == 0);

    pstrexpr_free(NULL);
    return 0;
}

int test_pattern_compile_error(int seed, int rep) {
    init();

    counting_t counting = { { counting_fn }, 0 };
    pstrexpr_error_t error;
    pstrexpr_t *expr = (pstrexpr_t *)1;

    /* errors of the engine are moved to the whole pattern */
    PF_ASSERT_ALWAYS(
        pstrexpr_compile_error(&expr, "lit/abc/uq", &counting.base, &error)
        == PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS_NULL(expr);
    PF_ASSERT_ALWAYS(strcmp(error.message, "bad flag") == 0);
    PF_ASSERT_ALWAYS(error.offset == 9);
    PF_ASSERT_ALWAYS(counting.live == 0);

    /* an engine that gives no description */
    PF_ASSERT_ALWAYS(
        pstrexpr_compile_error(&expr, "lit/a/w", NULL, &error) == PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS(strcmp(error.message, "invalid pattern") == 0);
    PF_ASSERT_ALWAYS(error.offset == PSTREXPR_NOSPAN);

    /* errors of the syntax */
    PF_ASSERT_ALWAYS(
        pstrexpr_compile_error(&expr, "lit(a(b)", NULL, &error)
        == PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS(strcmp(error.message, "missing closing delimiter") == 0);
    PF_ASSERT_ALWAYS(error.offset == 3);

    PF_ASSERT_ALWAYS(
        pstrexpr_compile_error(&expr, "nope/a/", NULL, &error) == PSTRING_ENOENT
    );
    PF_ASSERT_ALWAYS(strcmp(error.message, "unknown pattern engine") == 0);
    PF_ASSERT_ALWAYS(error.offset == 0);

    PF_ASSERT_ALWAYS(
        pstrexpr_compile_error(&expr, "lit abc ", NULL, &error)
        == PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS(error.offset == 3);

    PF_ASSERT_ALWAYS(
        pstrexpr_compile_error(&expr, NULL, NULL, &error) == PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS(error.offset == PSTREXPR_NOSPAN);
    PF_ASSERT_ALWAYS(
        pstrexpr_compile_error(NULL, "lit/a/", NULL, &error) == PSTRING_EINVAL
    );

    /* the error is optional, and success clears it */
    PF_ASSERT_ALWAYS(
        pstrexpr_compile_error(&expr, "lit/a/q", NULL, NULL) == PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS_EQ(
        pstrexpr_compile_error(&expr, "lit/a/", NULL, &error), 0
    );
    PF_ASSERT_ALWAYS(error.message[0] == '\0');
    PF_ASSERT_ALWAYS(error.offset == PSTREXPR_NOSPAN);
    pstrexpr_free(expr);

    /* nothing is thrown, even inside a try block */
    /* clang-format off */
    volatile int thrown = 0;
    volatile int rc = 0;
    PF_TRY(pf_exception_thread_stack(), PSTRING_EXCEPTION, 0) {
        rc = pstrexpr_compile_error(&expr, "lit/a/q", NULL, &error);
    } PF_CATCH(e) {
        (void)e;
        thrown = 1;
    } PF_TRY_END;
    PF_ASSERT_ALWAYS(!thrown && rc == PSTRING_EINVAL);

    /* pstrexpr_compile throws the description */
    thrown = 0;
    PF_TRY(pf_exception_thread_stack(), PSTRING_EXCEPTION, 0) {
        rc = pstrexpr_compile(&expr, "lit/abc/uq", NULL);
    } PF_CATCH(e) {
        thrown = e->code == PSTRING_EINVAL && e->msg
            && strstr(e->msg, "bad flag (offset 9)") != NULL;
    } PF_TRY_END;
    /* clang-format on */
    PF_ASSERT_ALWAYS(thrown);
    return 0;
}

int test_pattern_captures(int seed, int rep) {
    init();

    /* captures are slices of the source */
    pstring_t src = PSTRWRAP("xxabcxx");
    pstrarray_t caps = { 0 };
    PF_ASSERT_ALWAYS(pstrmatch("lit/abc/", &src, &caps) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(pstrbuf(&caps.items[0]) == pstrbuf(&src) + 2);
    PF_ASSERT_ALWAYS(pstrexpr_isset(&caps.items[0]));
    PF_ASSERT_ALWAYS(!pstrexpr_isset(NULL));

    /* arrays are reusable */
    PF_ASSERT_ALWAYS(pstrmatch("lit/xx/", &src, &caps) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(caps.length == 1);
    pstrarray_free(&caps);

    /* a user supplied buffer is never reallocated */
    pstring_t buffer[1];
    pstrarray_t fixed = { .capacity = 1, .items = buffer };
    PF_ASSERT_ALWAYS(pstrmatch("lit/abc/", &src, &fixed) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(fixed.length == 1);

    pstrarray_t none = { .capacity = 0, .items = buffer };
    PF_ASSERT_ALWAYS(pstrmatch("lit/abc/", &src, &none) == PSTRING_ERANGE);

    /* a custom allocator is respected */
    counting_t counting = { { counting_fn }, 0 };
    pstrarray_t custom = { .allocator = &counting.base };
    PF_ASSERT_ALWAYS(pstrmatch("lit/abc/", &src, &custom) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(counting.live == 1);
    pstrarray_free(&custom);
    PF_ASSERT_ALWAYS(counting.live == 0);
    return 0;
}

int test_pattern_split(int seed, int rep) {
    init();
    pstrarray_t parts = { 0 };

    PF_ASSERT_ALWAYS(pstrsplitp("lit/,/", PSTR("a,b,,c"), &parts, 0) == 4);
    PF_ASSERT_ALWAYS(part_is(&parts, 0, "a"));
    PF_ASSERT_ALWAYS(part_is(&parts, 1, "b"));
    PF_ASSERT_ALWAYS(part_is(&parts, 2, ""));
    PF_ASSERT_ALWAYS(part_is(&parts, 3, "c"));

    PF_ASSERT_ALWAYS(pstrsplitp("lit/,/", PSTR("a,b,,c"), &parts, 1) == 2);
    PF_ASSERT_ALWAYS(part_is(&parts, 0, "a"));
    PF_ASSERT_ALWAYS(part_is(&parts, 1, "b,,c"));

    PF_ASSERT_ALWAYS(pstrsplitp("lit/,/", PSTR("a,b,,c"), &parts, 2) == 3);
    PF_ASSERT_ALWAYS(part_is(&parts, 2, ",c"));

    /* no match, empty source, matches at the edges */
    PF_ASSERT_ALWAYS(pstrsplitp("lit/;/", PSTR("a,b"), &parts, 0) == 1);
    PF_ASSERT_ALWAYS(part_is(&parts, 0, "a,b"));
    PF_ASSERT_ALWAYS(pstrsplitp("lit/;/", PSTR(""), &parts, 0) == 1);
    PF_ASSERT_ALWAYS(part_is(&parts, 0, ""));
    PF_ASSERT_ALWAYS(pstrsplitp("lit/,/", PSTR(",a,"), &parts, 0) == 3);
    PF_ASSERT_ALWAYS(part_is(&parts, 0, ""));
    PF_ASSERT_ALWAYS(part_is(&parts, 1, "a"));
    PF_ASSERT_ALWAYS(part_is(&parts, 2, ""));

    /* an empty pattern splits between characters, like in JavaScript */
    PF_ASSERT_ALWAYS(pstrsplitp("lit//", PSTR("abc"), &parts, 0) == 3);
    PF_ASSERT_ALWAYS(part_is(&parts, 0, "a"));
    PF_ASSERT_ALWAYS(part_is(&parts, 1, "b"));
    PF_ASSERT_ALWAYS(part_is(&parts, 2, "c"));

    PF_ASSERT_ALWAYS(pstrsplitp("lit/,/", NULL, &parts, 0) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrsplitp("lit/,/", PSTR("a"), NULL, 0) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrsplitp("nope/,/", PSTR("a"), &parts, 0) == PSTRING_ENOENT);

    pstrarray_free(&parts);
    return 0;
}

int test_pattern_repl(int seed, int rep) {
    init();
    pstring_t str;

    own(&str, "banana");
    PF_ASSERT_ALWAYS(pstrreplp("lit/a/", "<$0>", &str, 0) == 3);
    PF_ASSERT_ALWAYS(pstrequals(&str, "b<a>n<a>n<a>", 0));
    pstrfree(&str);

    own(&str, "banana");
    PF_ASSERT_ALWAYS(pstrreplp("lit/a/", "<${0}>", &str, 2) == 2);
    PF_ASSERT_ALWAYS(pstrequals(&str, "b<a>n<a>na", 0));
    pstrfree(&str);

    own(&str, "banana");
    PF_ASSERT_ALWAYS(pstrreplp("lit/an/", "", &str, 0) == 2);
    PF_ASSERT_ALWAYS(pstrequals(&str, "ba", 0));
    pstrfree(&str);

    own(&str, "a.b");
    PF_ASSERT_ALWAYS(pstrreplp("lit/./", "$$", &str, 0) == 1);
    PF_ASSERT_ALWAYS(pstrequals(&str, "a$b", 0));
    pstrfree(&str);

    /* no match leaves the string alone */
    own(&str, "banana");
    PF_ASSERT_ALWAYS(pstrreplp("lit/x/", "y", &str, 0) == 0);
    PF_ASSERT_ALWAYS(pstrequals(&str, "banana", 0));
    pstrfree(&str);

    /* the result may be much longer than the source (and leave SSO) */
    own(&str, "a-a-a-a");
    PF_ASSERT_ALWAYS(pstrreplp("lit/a/", "0123456789", &str, 0) == 4);
    PF_ASSERT_ALWAYS(
        pstrequals(&str, "0123456789-0123456789-0123456789-0123456789", 0)
    );
    pstrfree(&str);

    /* empty matches */
    own(&str, "abc");
    PF_ASSERT_ALWAYS(pstrreplp("lit//", "-", &str, 0) == 4);
    PF_ASSERT_ALWAYS(pstrequals(&str, "-a-b-c-", 0));
    pstrfree(&str);

    /* invalid templates are caught before the string is modified */
    own(&str, "banana");
    PF_ASSERT_ALWAYS(pstrreplp("lit/a/", "$", &str, 0) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrreplp("lit/a/", "x$y", &str, 0) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrreplp("lit/a/", "${", &str, 0) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrreplp("lit/a/", "${}", &str, 0) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrreplp("lit/a/", "${1x}", &str, 0) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrreplp("lit/a/", "$1", &str, 0) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrreplp("lit/a/", "${name}", &str, 0) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrreplp("lit/a/", NULL, &str, 0) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrequals(&str, "banana", 0));
    pstrfree(&str);

    /* slices can't be modified */
    pstring_t slice = PSTRWRAP("banana");
    PF_ASSERT_ALWAYS(pstrreplp("lit/a/", "x", &slice, 0) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrequals(&slice, "banana", 0));
    return 0;
}

/* Another library's exceptions, for the callbacks below. */
#define OTHER_EXCEPTION (('O' << 8) | 'T')

static int other_module;

/* Throws at the second match, as a pstring error or, with `user` set, as
   another library's. */
static int repl_throw(
    pstring_t *out, const pstrarray_t *groups, size_t index, void *user
) {
    (void)groups;
    int rc = pstrcatc(out, 'X');
    if (rc || index != 1)
        return rc;

    if (user)
        return pf_throw_at(
            pf_exception_thread_stack(),
            OTHER_EXCEPTION,
            PSTRING_EIO,
            NULL,
            0,
            "repl_throw",
            "from another library"
        );
    return PSTRTHROW(PSTRING_EDOM, "thrown by the callback");
}

static int iter_throw(const pstrarray_t *groups, size_t index, void *user) {
    (void)groups;
    (void)user;
    return index == 1 ? PSTRTHROW(PSTRING_EDOM, "thrown by the callback") : 0;
}

int test_pattern_throw(int seed, int rep) {
    init();
    pstring_t str;
    volatile int caught = 0;

    /* the functions clean up before the exception goes on, with its message;
       leaks show with sanitizers */
    own(&str, "banana");
    /* clang-format off */
    PF_TRY(pf_exception_thread_stack(), PSTRING_EXCEPTION, 0) {
        pstrreplp_with("lit/a/", repl_throw, NULL, &str, 0);
    } PF_CATCH(e) {
        caught = e->code == PSTRING_EDOM && e->msg
            && strcmp(e->msg, "thrown by the callback") == 0;
    } PF_TRY_END;
    /* clang-format on */
    PF_ASSERT_ALWAYS(caught);
    PF_ASSERT_ALWAYS(pstrequals(&str, "banana", 0));

    /* the same for another library's exceptions */
    caught = 0;
    /* clang-format off */
    PF_TRY(pf_exception_thread_stack(), OTHER_EXCEPTION, 0) {
        pstrreplp_with("lit/a/", repl_throw, &other_module, &str, 0);
    } PF_CATCH(e) {
        caught = e->code == PSTRING_EIO && e->module == OTHER_EXCEPTION;
    } PF_TRY_END;
    /* clang-format on */
    PF_ASSERT_ALWAYS(caught);
    PF_ASSERT_ALWAYS(pstrequals(&str, "banana", 0));
    pstrfree(&str);

    caught = 0;
    /* clang-format off */
    PF_TRY(pf_exception_thread_stack(), PSTRING_EXCEPTION, 0) {
        pstriterp("lit/a/", PSTR("banana"), iter_throw, NULL);
    } PF_CATCH(e) {
        caught = e->code == PSTRING_EDOM;
    } PF_TRY_END;
    /* clang-format on */
    PF_ASSERT_ALWAYS(caught);

    /* without a try block, the error is only returned */
    PF_ASSERT_ALWAYS(
        pstriterp("lit/a/", PSTR("banana"), iter_throw, NULL) == PSTRING_EDOM
    );

    /* registering throws with the lock held, which is released first */
    caught = 0;
    /* clang-format off */
    PF_TRY(pf_exception_thread_stack(), PSTRING_EXCEPTION, 0) {
        pstrexpr_register("lit", &lit_vt, NULL);
    } PF_CATCH(e) {
        caught = e->code == PSTRING_EEXIST;
    } PF_TRY_END;
    /* clang-format on */
    PF_ASSERT_ALWAYS(caught);

    caught = 0;
    /* clang-format off */
    PF_TRY(pf_exception_thread_stack(), PSTRING_EXCEPTION, 0) {
        pstrexpr_alias("who", "missing");
    } PF_CATCH(e) {
        caught = e->code == PSTRING_ENOENT;
    } PF_TRY_END;
    /* clang-format on */
    PF_ASSERT_ALWAYS(caught);
    PF_ASSERT_ALWAYS(pstrmatch("lit/a/", PSTR("abc"), NULL) == PSTRING_TRUE);
    return 0;
}

int test_pattern_match_at(int seed, int rep) {
    init();

    pstrexpr_t *expr;
    PF_ASSERT_ALWAYS_EQ(pstrexpr_compile(&expr, "lit/ab/", NULL), 0);

    pstring_t src = PSTRWRAP("ab-ab");
    pstrarray_t caps = { 0 };
    PF_ASSERT_ALWAYS(pstrexpr_match_at(expr, &src, 0, &caps) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(pstrbuf(&caps.items[0]) == pstrbuf(&src));
    PF_ASSERT_ALWAYS(pstrexpr_match_at(expr, &src, 1, &caps) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(pstrbuf(&caps.items[0]) == pstrbuf(&src) + 3);
    PF_ASSERT_ALWAYS(pstrexpr_match_at(expr, &src, 4, &caps) == PSTRING_FALSE);
    PF_ASSERT_ALWAYS(caps.length == 0);
    PF_ASSERT_ALWAYS(pstrexpr_match_at(expr, &src, 5, NULL) == PSTRING_FALSE);
    PF_ASSERT_ALWAYS(pstrexpr_match_at(expr, &src, 6, NULL) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrexpr_match_at(NULL, &src, 0, NULL) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrexpr_match_at(expr, NULL, 0, NULL) == PSTRING_EINVAL);
    pstrarray_free(&caps);
    pstrexpr_free(expr);

    /* an empty pattern matches at the end */
    PF_ASSERT_ALWAYS_EQ(pstrexpr_compile(&expr, "lit//", NULL), 0);
    PF_ASSERT_ALWAYS(pstrexpr_match_at(expr, &src, 5, &caps) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(caps.length == 1 && pstrlen(&caps.items[0]) == 0);
    pstrarray_free(&caps);
    pstrexpr_free(expr);
    return 0;
}

int test_pattern_group(int seed, int rep) {
    init();

    pstrexpr_t *expr;
    PF_ASSERT_ALWAYS_EQ(pstrexpr_compile(&expr, "litq/a/", NULL), 0);
    PF_ASSERT_ALWAYS(pstrexpr_group(expr, "all") == 0);
    PF_ASSERT_ALWAYS(pstrexpr_group(expr, "nope") == PSTRING_ENOENT);
    PF_ASSERT_ALWAYS(pstrexpr_group(expr, "") == PSTRING_ENOENT);
    PF_ASSERT_ALWAYS(pstrexpr_group(expr, "bad") == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrexpr_group(expr, "fail") == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrexpr_group(expr, NULL) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrexpr_group(NULL, "all") == PSTRING_EINVAL);

    /* replacement templates use the same lookup */
    pstring_t str;
    own(&str, "banana");
    PF_ASSERT_ALWAYS(pstrexpr_repl(expr, "<${all}>", &str, 0) == 3);
    PF_ASSERT_ALWAYS(pstrequals(&str, "b<a>n<a>n<a>", 0));
    PF_ASSERT_ALWAYS(pstrexpr_repl(expr, "${bad}", &str, 0) == PSTRING_EINVAL);
    pstrfree(&str);
    pstrexpr_free(expr);

    /* engines without named groups */
    PF_ASSERT_ALWAYS_EQ(pstrexpr_compile(&expr, "lit/a/", NULL), 0);
    PF_ASSERT_ALWAYS(pstrexpr_group(expr, "all") == PSTRING_ENOENT);
    pstrexpr_free(expr);
    return 0;
}

static int repl_tag(
    pstring_t *out, const pstrarray_t *groups, size_t index, void *user
) {
    size_t *calls = user;
    (*calls)++;

    if (groups->length != 1 || !pstrexpr_isset(&groups->items[0]))
        return PSTRING_EINVAL;

    int rc = pstrcatc(out, '[');
    if (!rc)
        rc = pstrcatc(out, (char)('0' + index));
    if (!rc)
        rc = pstrcat(out, &groups->items[0]);
    if (!rc)
        rc = pstrcatc(out, ']');
    return rc;
}

static int repl_stop(
    pstring_t *out, const pstrarray_t *groups, size_t index, void *user
) {
    (void)groups;
    (void)user;
    int rc = pstrcatc(out, 'X');
    return rc ? rc : index == 1;
}

static int repl_fail(
    pstring_t *out, const pstrarray_t *groups, size_t index, void *user
) {
    (void)groups;
    (void)user;
    pstrcatc(out, 'X');
    return index == 1 ? PSTRING_EDOM : 0;
}

int test_pattern_repl_with(int seed, int rep) {
    init();
    pstring_t str;
    size_t calls = 0;

    own(&str, "banana");
    PF_ASSERT_ALWAYS(pstrreplp_with("lit/a/", repl_tag, &calls, &str, 0) == 3);
    PF_ASSERT_ALWAYS(pstrequals(&str, "b[0a]n[1a]n[2a]", 0));
    PF_ASSERT_ALWAYS(calls == 3);
    pstrfree(&str);

    own(&str, "banana");
    PF_ASSERT_ALWAYS(pstrreplp_with("lit/a/", repl_tag, &calls, &str, 2) == 2);
    PF_ASSERT_ALWAYS(pstrequals(&str, "b[0a]n[1a]na", 0));
    pstrfree(&str);

    /* empty matches, and a result that leaves SSO */
    own(&str, "abc");
    PF_ASSERT_ALWAYS(pstrreplp_with("lit//", repl_tag, &calls, &str, 0) == 4);
    PF_ASSERT_ALWAYS(pstrequals(&str, "[0]a[1]b[2]c[3]", 0));
    pstrfree(&str);

    /* a positive result stops after the current match */
    own(&str, "banana");
    PF_ASSERT_ALWAYS(pstrreplp_with("lit/a/", repl_stop, NULL, &str, 0) == 2);
    PF_ASSERT_ALWAYS(pstrequals(&str, "bXnXna", 0));
    pstrfree(&str);

    /* an error leaves the string alone */
    own(&str, "banana");
    PF_ASSERT_ALWAYS(
        pstrreplp_with("lit/a/", repl_fail, NULL, &str, 0) == PSTRING_EDOM
    );
    PF_ASSERT_ALWAYS(pstrequals(&str, "banana", 0));

    /* no match */
    calls = 0;
    PF_ASSERT_ALWAYS(pstrreplp_with("lit/x/", repl_tag, &calls, &str, 0) == 0);
    PF_ASSERT_ALWAYS(pstrequals(&str, "banana", 0));
    PF_ASSERT_ALWAYS(calls == 0);

    PF_ASSERT_ALWAYS(
        pstrreplp_with("lit/a/", NULL, NULL, &str, 0) == PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS(
        pstrreplp_with("lit/a/", repl_tag, &calls, NULL, 0) == PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS(
        pstrreplp_with("nope/a/", repl_tag, &calls, &str, 0) == PSTRING_ENOENT
    );
    pstrfree(&str);

    pstring_t slice = PSTRWRAP("banana");
    PF_ASSERT_ALWAYS(
        pstrreplp_with("lit/a/", repl_tag, &calls, &slice, 0) == PSTRING_EINVAL
    );
    return 0;
}

struct iter_state {
    size_t starts[8];
    size_t count;
    size_t stop_at;
    int abort;
};

static int iter_record(const pstrarray_t *groups, size_t index, void *user) {
    struct iter_state *state = user;
    if (index != state->count || groups->length != 1)
        return PSTRING_EINVAL;

    state->starts[state->count++] = 0;
    return 0;
}

static int iter_control(const pstrarray_t *groups, size_t index, void *user) {
    (void)groups;
    struct iter_state *state = user;
    state->count = index + 1;

    if (state->abort && index == 1)
        return PSTRING_EIO;
    return state->stop_at && index + 1 >= state->stop_at;
}

static int count_matches(const char *pattern, const char *text) {
    pstring_t src;
    pstrwrap(&src, (char *)text, 0, 0);
    return pstriterp(pattern, &src, iter_control, &(struct iter_state) { 0 });
}

int test_pattern_iter(int seed, int rep) {
    init();
    struct iter_state state = { 0 };

    PF_ASSERT_ALWAYS(pstriterp("lit/a/", PSTR("banana"), iter_record, &state) == 3);
    PF_ASSERT_ALWAYS(state.count == 3);

    state = (struct iter_state) { 0 };
    PF_ASSERT_ALWAYS(pstriterp("lit/a/", PSTR("banana"), iter_control, &state) == 3);

    state = (struct iter_state) { .stop_at = 2 };
    PF_ASSERT_ALWAYS(pstriterp("lit/a/", PSTR("banana"), iter_control, &state) == 2);
    PF_ASSERT_ALWAYS(state.count == 2);

    state = (struct iter_state) { .abort = 1 };
    PF_ASSERT_ALWAYS(
        pstriterp("lit/a/", PSTR("banana"), iter_control, &state) == PSTRING_EIO
    );

    PF_ASSERT_ALWAYS(pstriterp("lit/x/", PSTR("banana"), iter_record, &state) == 0);
    PF_ASSERT_ALWAYS(
        pstriterp("lit/a/", PSTR("banana"), NULL, &state) == PSTRING_EINVAL
    );

    /* empty matches are found at every position, including the end */
    state = (struct iter_state) { 0 };
    PF_ASSERT_ALWAYS(pstriterp("lit//", PSTR("abc"), iter_control, &state) == 4);
    return 0;
}

int test_pattern_utf8_steps(int seed, int rep) {
    init();
    pstring_t str;

    /* "é!" is 3 bytes: with the `u` flag empty matches skip whole characters */
    own(&str, "\xC3\xA9!");
    PF_ASSERT_ALWAYS(pstrreplp("lit//u", "-", &str, 0) == 3);
    PF_ASSERT_ALWAYS(pstrequals(&str, "-\xC3\xA9-!-", 0));
    pstrfree(&str);

    own(&str, "\xC3\xA9!");
    PF_ASSERT_ALWAYS(pstrreplp("lit//", "-", &str, 0) == 4);
    PF_ASSERT_ALWAYS(pstrequals(&str, "-\xC3-\xA9-!-", 0));
    pstrfree(&str);
    return 0;
}

int test_pattern_escape(int seed, int rep) {
    init();
    pstring_t out = { 0 };

    PF_ASSERT_ALWAYS_EQ(pstrexpr_escape(&out, "lit", PSTR("a.b*c d")), 0);
    PF_ASSERT_ALWAYS(pstrequals(&out, "a%.b%*c% d", 0));
    pstrfree(&out);
    out = (pstring_t) { 0 }; /* pstrfree keeps SSO contents */

    /* the quote hook of the engine takes precedence */
    PF_ASSERT_ALWAYS_EQ(pstrexpr_escape(&out, "litq", PSTR("a.b")), 0);
    PF_ASSERT_ALWAYS(pstrequals(&out, "<a.b>", 0));
    pstrfree(&out);
    out = (pstring_t) { 0 }; /* pstrfree keeps SSO contents */

    /* appends, and leaves alphanumerics and non-ASCII alone */
    PF_ASSERT_ALWAYS_EQ(pstrcats(&out, "x", 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrexpr_escape(&out, "lit", PSTR("_a1\xC3\xA9")), 0);
    PF_ASSERT_ALWAYS(pstrequals(&out, "x_a1\xC3\xA9", 0));
    pstrfree(&out);
    out = (pstring_t) { 0 }; /* pstrfree keeps SSO contents */

    /* escaped text always matches itself literally */
    pstring_t pattern = { 0 };
    PF_ASSERT_ALWAYS_EQ(pstrcats(&pattern, "lit/", 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrexpr_escape(&pattern, "lit", PSTR("50% off/on")), 0);
    PF_ASSERT_ALWAYS_EQ(pstrcats(&pattern, "/", 0), 0);
    pstrterm(&pattern, NULL);
    PF_ASSERT_ALWAYS(
        pstrmatch(pstrbuf(&pattern), PSTR("get 50% off/on now"), NULL)
        == PSTRING_TRUE
    );
    pstrfree(&pattern);

    PF_ASSERT_ALWAYS(pstrexpr_escape(&out, "nope", PSTR("a")) == PSTRING_ENOENT);
    PF_ASSERT_ALWAYS(pstrexpr_escape(NULL, "lit", PSTR("a")) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrexpr_escape(&out, "lit", NULL) == PSTRING_EINVAL);
    return 0;
}

int test_pattern_quote(int seed, int rep) {
    init();
    pstring_t pat = { 0 };

    /* the delimiter can't be fooled by the text, whatever it contains */
    const char *nasty[] = {
        "a/b", "a/|#b", "plain", "", "/|#!~@:;,=&%+-^$.*?\"'`"
    };
    for (size_t i = 0; i < sizeof(nasty) / sizeof(*nasty); i++) {
        pstring_t text;
        pstrwrap(&text, (char *)nasty[i], 0, 0);
        if (i == 3)
            text = (pstring_t) { 0 };

        pat = (pstring_t) { 0 };
        PF_ASSERT_ALWAYS_EQ(pstrexpr_quote(&pat, "lit", &text, NULL), 0);
        pstrterm(&pat, NULL);

        pstring_t hay = { 0 };
        pstrcats(&hay, "<<", 0);
        pstrcat(&hay, &text);
        pstrcats(&hay, ">>", 0);

        pstrarray_t caps = { 0 };
        PF_ASSERT_ALWAYS(pstrmatch(pstrbuf(&pat), &hay, &caps) == PSTRING_TRUE);
        PF_ASSERT_ALWAYS(pstrequal(&caps.items[0], &text));
        pstrarray_free(&caps);
        pstrfree(&hay);
        pstrfree(&pat);
    }

    /* flags are appended, and failures leave `out` alone */
    pat = (pstring_t) { 0 };
    pstrcats(&pat, "keep", 0);
    PF_ASSERT_ALWAYS_EQ(pstrexpr_quote(&pat, "lit", PSTR("a.b"), "u"), 0);
    PF_ASSERT_ALWAYS(pstrprefix(&pat, "keep", 0));
    PF_ASSERT_ALWAYS(pstrsuffix(&pat, "u", 0));
    pstrfree(&pat);

    pat = (pstring_t) { 0 };
    pstrcats(&pat, "keep", 0);
    PF_ASSERT_ALWAYS(pstrexpr_quote(&pat, "nope", PSTR("a"), NULL) == PSTRING_ENOENT);
    PF_ASSERT_ALWAYS(pstrexpr_quote(&pat, "lit", NULL, NULL) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrexpr_quote(NULL, "lit", PSTR("a"), NULL) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrequals(&pat, "keep", 0));
    pstrfree(&pat);
    return 0;
}

int test_pattern_cache(int seed, int rep) {
    init();

    /* more patterns than the cache can hold, visited repeatedly */
    for (int round = 0; round < 3; round++) {
        for (int i = 0; i < PSTREXPR_CACHE_SIZE * 3; i++) {
            char pattern[32], text[32];
            snprintf(pattern, sizeof(pattern), "lit/k%d;/", i);
            snprintf(text, sizeof(text), "xk%d;y", i);

            pstring_t src;
            pstrwrap(&src, text, 0, 0);
            PF_ASSERT_ALWAYS(pstrmatch(pattern, &src, NULL) == PSTRING_TRUE);

            snprintf(text, sizeof(text), "xk%d;y", i + 1);
            pstrwrap(&src, text, 0, 0);
            PF_ASSERT_ALWAYS(pstrmatch(pattern, &src, NULL) == PSTRING_FALSE);
        }
    }

    pstrexpr_cache_clear();
    pstrexpr_cache_clear();
    PF_ASSERT_ALWAYS(pstrmatch("lit/a/", PSTR("a"), NULL) == PSTRING_TRUE);

    /* failures aren't cached, and don't poison later calls */
    PF_ASSERT_ALWAYS(pstrmatch("lit/a/q", PSTR("a"), NULL) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrmatch("lit/a/q", PSTR("a"), NULL) == PSTRING_EINVAL);
    return 0;
}

#ifdef TEST_THREADS

static int cache_worker(void *arg) {
    int failures = 0;
    int offset = (int)(intptr_t)arg;

    for (int i = 0; i < 3000; i++) {
        int n = (i * 7 + offset) % 80;
        char pattern[32], text[32];
        snprintf(pattern, sizeof(pattern), "lit/k%d;/", n);
        snprintf(text, sizeof(text), "xk%d;y", n);

        pstring_t src;
        pstrwrap(&src, text, 0, 0);
        failures += pstrmatch(pattern, &src, NULL) != PSTRING_TRUE;

        snprintf(text, sizeof(text), "xk%d;y", n + 1);
        pstrwrap(&src, text, 0, 0);
        failures += pstrmatch(pattern, &src, NULL) != PSTRING_FALSE;

        if (i % 500 == 0)
            pstrexpr_cache_clear();
    }

    return failures;
}

int test_pattern_threads(int seed, int rep) {
    init();

    pf_thrd_t threads[4];
    for (int i = 0; i < 4; i++)
        PF_ASSERT_ALWAYS(
            pf_thrd_create(
                &threads[i], cache_worker, (void *)(intptr_t)(i * 13)
            )
            == pf_thrd_success
        );

    int failures = 0;
    for (int i = 0; i < 4; i++) {
        int result = 0;
        pf_thrd_join(threads[i], &result);
        failures += result;
    }

    PF_ASSERT_ALWAYS(failures == 0);
    return 0;
}

#endif

#ifdef TEST_POSIX

int test_pattern_posix(int seed, int rep) {
    init();

    pstring_t text = PSTRWRAP("mail bob@site.org now");
    pstrarray_t caps = { 0 };

    PF_ASSERT_ALWAYS(
        pstrmatch("posix/([a-z]+)@([a-z]+)\\.(com|org)/", &text, &caps)
        == PSTRING_TRUE
    );
    PF_ASSERT_ALWAYS(caps.length == 4);
    PF_ASSERT_ALWAYS(part_is(&caps, 0, "bob@site.org"));
    PF_ASSERT_ALWAYS(part_is(&caps, 1, "bob"));
    PF_ASSERT_ALWAYS(part_is(&caps, 2, "site"));
    PF_ASSERT_ALWAYS(part_is(&caps, 3, "org"));
    PF_ASSERT_ALWAYS(pstrbuf(&caps.items[1]) == pstrbuf(&text) + 5);

    PF_ASSERT_ALWAYS(pstrmatch("posix/[0-9]+/", &text, &caps) == PSTRING_FALSE);
    PF_ASSERT_ALWAYS(caps.length == 0);

    /* unset groups differ from empty ones */
    PF_ASSERT_ALWAYS(pstrmatch("posix/(a)|(b)/", PSTR("b"), &caps) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(caps.length == 3);
    PF_ASSERT_ALWAYS(!pstrexpr_isset(&caps.items[1]));
    PF_ASSERT_ALWAYS(pstrexpr_isset(&caps.items[2]));

    PF_ASSERT_ALWAYS(pstrmatch("posix/(x*)b/", PSTR("b"), &caps) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(pstrexpr_isset(&caps.items[1]));
    PF_ASSERT_ALWAYS(pstrlen(&caps.items[1]) == 0);
    pstrarray_free(&caps);

    /* flags and errors */
    PF_ASSERT_ALWAYS(
        pstrmatch("posix/HELLO/i", PSTR("say hello"), NULL) == PSTRING_TRUE
    );
    PF_ASSERT_ALWAYS(
        pstrmatch("posix/HELLO/", PSTR("say hello"), NULL) == PSTRING_FALSE
    );
    PF_ASSERT_ALWAYS(pstrmatch("posix/a.b/n", PSTR("a\nb"), NULL) == PSTRING_FALSE);
    PF_ASSERT_ALWAYS(pstrmatch("posix/a.b/", PSTR("a\nb"), NULL) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(pstrmatch("posix/a+/b", PSTR("a+"), NULL) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(pstrmatch("posix/(/", PSTR("a"), NULL) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrmatch("posix/a/z", PSTR("a"), NULL) == PSTRING_EINVAL);

    pstrexpr_t *expr = NULL;
    pstrexpr_error_t error;
    PF_ASSERT_ALWAYS(
        pstrexpr_compile_error(&expr, "posix/(/", NULL, &error)
        == PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS(error.message[0] != '\0');
    PF_ASSERT_ALWAYS(error.offset == PSTREXPR_NOSPAN);
    PF_ASSERT_ALWAYS(
        pstrexpr_compile_error(&expr, "posix/a/iz", NULL, &error)
        == PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS(strcmp(error.message, "unknown flag 'z'") == 0);
    PF_ASSERT_ALWAYS(error.offset == 9);

    /* a later start still sees the text before it */
    PF_ASSERT_ALWAYS_EQ(pstrexpr_compile(&expr, "posix/^a/", NULL), 0);
    PF_ASSERT_ALWAYS(
        pstrexpr_match_at(expr, PSTR("aaa"), 0, NULL) == PSTRING_TRUE
    );
    PF_ASSERT_ALWAYS(
        pstrexpr_match_at(expr, PSTR("aaa"), 1, NULL) == PSTRING_FALSE
    );
    PF_ASSERT_ALWAYS(pstrexpr_group(expr, "x") == PSTRING_ENOENT);
    pstrexpr_free(expr);

    /* the generic prefix goes to the first regex flavour registered */
    PF_ASSERT_ALWAYS(pstrexpr_alias("re", "posix") == PSTRING_OK);
    PF_ASSERT_ALWAYS(pstrmatch("/a+/", PSTR("caat"), NULL) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(pstrmatch("re/a{2}/", PSTR("caat"), NULL) == PSTRING_TRUE);

    /* an escaped delimiter reaches the engine as an escaped character */
    PF_ASSERT_ALWAYS(pstrmatch("posix/a\\/b/", PSTR("a/b"), NULL) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(pstrmatch("posix{a{2}b}", PSTR("aab"), NULL) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(pstrexpr_alias("re", "any") == PSTRING_OK);
    return 0;
}

int test_pattern_posix_all(int seed, int rep) {
    init();
    pstring_t str;

    /* replacement with groups */
    own(&str, "bob@site, amy@home");
    PF_ASSERT_ALWAYS(pstrreplp("posix/([a-z]+)@([a-z]+)/", "$2 at $1", &str, 0) == 2);
    PF_ASSERT_ALWAYS(pstrequals(&str, "site at bob, home at amy", 0));
    pstrfree(&str);

    own(&str, "bob@site");
    PF_ASSERT_ALWAYS(pstrreplp("posix/(a)|(b)/", "[$1|$2]", &str, 1) == 1);
    PF_ASSERT_ALWAYS(pstrequals(&str, "[|b]ob@site", 0));
    pstrfree(&str);

    /* named groups are not part of POSIX */
    own(&str, "bob");
    PF_ASSERT_ALWAYS(pstrreplp("posix/(b)/", "${name}", &str, 0) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrreplp("posix/(b)/", "$2", &str, 0) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrequals(&str, "bob", 0));
    pstrfree(&str);

    /* empty matches follow the Python 3.7+ rules */
    own(&str, "abxd");
    PF_ASSERT_ALWAYS(pstrreplp("posix/x*/", "-", &str, 0) == 5);
    PF_ASSERT_ALWAYS(pstrequals(&str, "-a-b--d-", 0));
    pstrfree(&str);

    /* continuing a search must not re-anchor at the new start */
    PF_ASSERT_ALWAYS(count_matches("posix/^a/", "aaa") == 1);
    PF_ASSERT_ALWAYS(count_matches("posix/a/", "aaa") == 3);
    PF_ASSERT_ALWAYS(count_matches("posix/b*/", "abba") == 4);

    /* splitting */
    pstrarray_t parts = { 0 };
    PF_ASSERT_ALWAYS(pstrsplitp("posix/[,;] */", PSTR("a, b;c,d"), &parts, 0) == 4);
    PF_ASSERT_ALWAYS(part_is(&parts, 0, "a"));
    PF_ASSERT_ALWAYS(part_is(&parts, 1, "b"));
    PF_ASSERT_ALWAYS(part_is(&parts, 2, "c"));
    PF_ASSERT_ALWAYS(part_is(&parts, 3, "d"));

    PF_ASSERT_ALWAYS(pstrsplitp("posix/x*/", PSTR("axb"), &parts, 0) == 2);
    PF_ASSERT_ALWAYS(part_is(&parts, 0, "a"));
    PF_ASSERT_ALWAYS(part_is(&parts, 1, "b"));
    pstrarray_free(&parts);

    /* more groups than the stack buffers hold */
    char pattern[512] = "posix/";
    char text[128] = { 0 };
    for (int i = 0; i < 40; i++) {
        strcat(pattern, "(a)");
        strcat(text, "a");
    }
    strcat(pattern, "/");

    pstrarray_t caps = { 0 };
    pstring_t src;
    pstrwrap(&src, text, 0, 0);
    PF_ASSERT_ALWAYS(pstrmatch(pattern, &src, &caps) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(caps.length == 41);
    PF_ASSERT_ALWAYS(part_is(&caps, 40, "a"));
    pstrarray_free(&caps);

    /* escaping for POSIX */
    pstring_t escaped = { 0 };
    pstrcats(&escaped, "posix/^", 0);
    PF_ASSERT_ALWAYS_EQ(pstrexpr_escape(&escaped, "posix", PSTR("1+1=2 (a|b)?")), 0);
    pstrcats(&escaped, "$/", 0);
    pstrterm(&escaped, NULL);
    PF_ASSERT_ALWAYS(
        pstrmatch(pstrbuf(&escaped), PSTR("1+1=2 (a|b)?"), NULL) == PSTRING_TRUE
    );
    PF_ASSERT_ALWAYS(
        pstrmatch(pstrbuf(&escaped), PSTR("1+1=2 (a|b)"), NULL) == PSTRING_FALSE
    );
    pstrfree(&escaped);
    return 0;
}

#endif

#ifdef PSTRING_TEST_PCRE2

int test_pattern_pcre2(int seed, int rep) {
    init();
    pstrarray_t caps = { 0 };
    pstring_t str;

    pstring_t date = PSTRWRAP("on 2026-03-14 or 2027-01-02");
    PF_ASSERT_ALWAYS(
        pstrmatch("pcre/(?<y>\\d{4})-(?<m>\\d\\d)/", &date, &caps)
        == PSTRING_TRUE
    );
    PF_ASSERT_ALWAYS(caps.length == 3);
    PF_ASSERT_ALWAYS(part_is(&caps, 1, "2026"));
    PF_ASSERT_ALWAYS(part_is(&caps, 2, "03"));
    pstrarray_free(&caps);

    /* named group references */
    own(&str, "on 2026-03-14 or 2027-01-02");
    PF_ASSERT_ALWAYS(
        pstrreplp("pcre/(?<y>\\d{4})-(?<m>\\d\\d)/", "${m}/${y}", &str, 0) == 2
    );
    PF_ASSERT_ALWAYS(pstrequals(&str, "on 03/2026-14 or 01/2027-02", 0));
    PF_ASSERT_ALWAYS(
        pstrreplp("pcre/(?<y>\\d{4})/", "${nope}", &str, 0) == PSTRING_ENOENT
    );
    pstrfree(&str);

    /* look-behinds see the text before the search start */
    PF_ASSERT_ALWAYS(count_matches("pcre/(?<=a)b/", "abab") == 2);
    PF_ASSERT_ALWAYS(count_matches("pcre/(?<=a)b/", "bbab") == 1);
    PF_ASSERT_ALWAYS(count_matches("pcre/^a/", "aaa") == 1);
    PF_ASSERT_ALWAYS(count_matches("pcre/\\bx/", "xx x") == 2);

    /* flags */
    PF_ASSERT_ALWAYS(
        pstrmatch("pcre/HELLO/i", PSTR("say hello"), NULL) == PSTRING_TRUE
    );
    PF_ASSERT_ALWAYS(pstrmatch("pcre/a.b/", PSTR("a\nb"), NULL) == PSTRING_FALSE);
    PF_ASSERT_ALWAYS(pstrmatch("pcre/a.b/s", PSTR("a\nb"), NULL) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(pstrmatch("pcre/^b/m", PSTR("a\nb"), NULL) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(pstrmatch("pcre/^b/", PSTR("a\nb"), NULL) == PSTRING_FALSE);
    PF_ASSERT_ALWAYS(pstrmatch("pcre/a b/x", PSTR("ab"), NULL) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(pstrmatch("pcre/^.$/u", PSTR("\xC3\xA9"), NULL) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(pstrmatch("pcre/^.$/", PSTR("\xC3\xA9"), NULL) == PSTRING_FALSE);
    PF_ASSERT_ALWAYS(pstrmatch("pcre/(/", PSTR("a"), NULL) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrmatch("pcre/a/z", PSTR("a"), NULL) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrmatch("pcre/a/u", PSTR("\xFF"), NULL) < 0);

    /* compile errors */
    pstrexpr_t *expr = NULL;
    pstrexpr_error_t error;
    PF_ASSERT_ALWAYS(
        pstrexpr_compile_error(&expr, "pcre/ab(c/", NULL, &error)
        == PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS(strstr(error.message, "parenthesis") != NULL);
    PF_ASSERT_ALWAYS(error.offset == 9);
    PF_ASSERT_ALWAYS(
        pstrexpr_compile_error(&expr, "pcre/a{2,1}/", NULL, &error)
        == PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS(error.offset >= 5 && error.offset <= 11);
    PF_ASSERT_ALWAYS(
        pstrexpr_compile_error(&expr, "pcre/a/iz", NULL, &error)
        == PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS(strcmp(error.message, "unknown flag 'z'") == 0);
    PF_ASSERT_ALWAYS(error.offset == 8);

    /* named groups */
    PF_ASSERT_ALWAYS_EQ(
        pstrexpr_compile(&expr, "pcre/(?<y>\\d{4})-(?<m>\\d\\d)/", NULL), 0
    );
    PF_ASSERT_ALWAYS(pstrexpr_group(expr, "y") == 1);
    PF_ASSERT_ALWAYS(pstrexpr_group(expr, "m") == 2);
    PF_ASSERT_ALWAYS(pstrexpr_group(expr, "d") == PSTRING_ENOENT);
    pstrexpr_free(expr);

    PF_ASSERT_ALWAYS_EQ(
        pstrexpr_compile(&expr, "pcre/(?<a>x)|(?<a>y)/J", NULL), 0
    );
    PF_ASSERT_ALWAYS(pstrexpr_group(expr, "a") == PSTRING_EINVAL);
    pstrexpr_free(expr);

    /* a later start still sees the text before it */
    PF_ASSERT_ALWAYS_EQ(pstrexpr_compile(&expr, "pcre/(?<=a)b/", NULL), 0);
    PF_ASSERT_ALWAYS(
        pstrexpr_match_at(expr, PSTR("ab"), 1, &caps) == PSTRING_TRUE
    );
    PF_ASSERT_ALWAYS(part_is(&caps, 0, "b"));
    PF_ASSERT_ALWAYS(
        pstrexpr_match_at(expr, PSTR("ab"), 2, &caps) == PSTRING_FALSE
    );
    pstrexpr_free(expr);
    pstrarray_free(&caps);

    /* empty matches */
    own(&str, "abxd");
    PF_ASSERT_ALWAYS(pstrreplp("pcre/x*/", "-", &str, 0) == 5);
    PF_ASSERT_ALWAYS(pstrequals(&str, "-a-b--d-", 0));
    pstrfree(&str);

    own(&str, "\xC3\xA9!");
    PF_ASSERT_ALWAYS(pstrreplp("pcre//u", "-", &str, 0) == 3);
    PF_ASSERT_ALWAYS(pstrequals(&str, "-\xC3\xA9-!-", 0));
    pstrfree(&str);

    /* escaping, including the brackets which need no delimiter escapes */
    PF_ASSERT_ALWAYS(
        pstrmatch("pcre(a(?:b|c){2}d)", PSTR("abcd"), NULL) == PSTRING_TRUE
    );

    pstring_t pattern = { 0 };
    pstrcats(&pattern, "pcre/^", 0);
    PF_ASSERT_ALWAYS_EQ(pstrexpr_escape(&pattern, "pcre", PSTR("a.b|c\\d/e")), 0);
    pstrcats(&pattern, "$/", 0);
    pstrterm(&pattern, NULL);
    PF_ASSERT_ALWAYS(
        pstrmatch(pstrbuf(&pattern), PSTR("a.b|c\\d/e"), NULL) == PSTRING_TRUE
    );
    PF_ASSERT_ALWAYS(
        pstrmatch(pstrbuf(&pattern), PSTR("axb|c\\d/e"), NULL) == PSTRING_FALSE
    );
    pstrfree(&pattern);
    return 0;
}

#endif

#ifdef PSTRING_TEST_ONIG

int test_pattern_onig(int seed, int rep) {
    init();
    pstrarray_t caps = { 0 };
    pstring_t str;

    PF_ASSERT_ALWAYS(
        pstrmatch("onig/(?<k>\\w+)=(\\d+)/", PSTR("x a=12 y"), &caps)
        == PSTRING_TRUE
    );
    PF_ASSERT_ALWAYS(caps.length == 3);
    PF_ASSERT_ALWAYS(part_is(&caps, 0, "a=12"));
    PF_ASSERT_ALWAYS(part_is(&caps, 1, "a"));
    PF_ASSERT_ALWAYS(part_is(&caps, 2, "12"));
    pstrarray_free(&caps);

    own(&str, "a=1, b=2");
    PF_ASSERT_ALWAYS(
        pstrreplp("onig/(?<k>\\w+)=(?<v>\\d+)/", "${v}=${k}", &str, 0) == 2
    );
    PF_ASSERT_ALWAYS(pstrequals(&str, "1=a, 2=b", 0));
    PF_ASSERT_ALWAYS(
        pstrreplp("onig/(?<k>\\w)/", "${nope}", &str, 0) == PSTRING_ENOENT
    );
    pstrfree(&str);

    /* UTF-8 aware */
    PF_ASSERT_ALWAYS(pstrmatch("onig/^.$/", PSTR("\xC3\xA9"), NULL) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(
        pstrmatch("onig/HELLO/i", PSTR("say hello"), NULL) == PSTRING_TRUE
    );
    PF_ASSERT_ALWAYS(pstrmatch("onig/a.b/", PSTR("a\nb"), NULL) == PSTRING_FALSE);
    PF_ASSERT_ALWAYS(pstrmatch("onig/a.b/s", PSTR("a\nb"), NULL) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(pstrmatch("onig/^b/m", PSTR("a\nb"), NULL) == PSTRING_TRUE);
    PF_ASSERT_ALWAYS(pstrmatch("onig/^b/", PSTR("a\nb"), NULL) == PSTRING_FALSE);
    PF_ASSERT_ALWAYS(pstrmatch("onig/(/", PSTR("a"), NULL) == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(pstrmatch("onig/a/z", PSTR("a"), NULL) == PSTRING_EINVAL);

    pstrexpr_t *expr = NULL;
    pstrexpr_error_t error;
    PF_ASSERT_ALWAYS(
        pstrexpr_compile_error(&expr, "onig/(/", NULL, &error) == PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS(error.message[0] != '\0');
    PF_ASSERT_ALWAYS(error.offset == PSTREXPR_NOSPAN);
    PF_ASSERT_ALWAYS(
        pstrexpr_compile_error(&expr, "onig/a/z", NULL, &error) == PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS(error.offset == 7);

    PF_ASSERT_ALWAYS_EQ(
        pstrexpr_compile(&expr, "onig/(?<k>\\w+)=(?<v>\\d+)/", NULL), 0
    );
    PF_ASSERT_ALWAYS(pstrexpr_group(expr, "v") == 2);
    PF_ASSERT_ALWAYS(pstrexpr_group(expr, "x") == PSTRING_ENOENT);
    pstrexpr_free(expr);

    own(&str, "\xC3\xA9!");
    PF_ASSERT_ALWAYS(pstrreplp("onig//", "-", &str, 0) == 3);
    PF_ASSERT_ALWAYS(pstrequals(&str, "-\xC3\xA9-!-", 0));
    pstrfree(&str);

    PF_ASSERT_ALWAYS(count_matches("onig/(?<=a)b/", "abab") == 2);
    PF_ASSERT_ALWAYS(count_matches("onig/^a/", "aaa") == 1);
    return 0;
}

#endif

const pf_test_t suite_pattern[] = {
    { test_pattern_syntax, "/pstring/pattern/syntax" },
    { test_pattern_register, "/pstring/pattern/register" },
    { test_pattern_alias, "/pstring/pattern/alias" },
    { test_pattern_compile, "/pstring/pattern/compile" },
    { test_pattern_compile_error, "/pstring/pattern/compile_error" },
    { test_pattern_captures, "/pstring/pattern/captures" },
    { test_pattern_split, "/pstring/pattern/split" },
    { test_pattern_repl, "/pstring/pattern/repl" },
    { test_pattern_repl_with, "/pstring/pattern/repl_with" },
    { test_pattern_throw, "/pstring/pattern/throw" },
    { test_pattern_match_at, "/pstring/pattern/match_at" },
    { test_pattern_group, "/pstring/pattern/group" },
    { test_pattern_iter, "/pstring/pattern/iter" },
    { test_pattern_utf8_steps, "/pstring/pattern/utf8_steps" },
    { test_pattern_escape, "/pstring/pattern/escape" },
    { test_pattern_quote, "/pstring/pattern/quote" },
    { test_pattern_cache, "/pstring/pattern/cache" },
#ifdef TEST_THREADS
    { test_pattern_threads, "/pstring/pattern/threads" },
#endif
#ifdef TEST_POSIX
    { test_pattern_posix, "/pstring/pattern/posix" },
    { test_pattern_posix_all, "/pstring/pattern/posix_all" },
#endif
#ifdef PSTRING_TEST_PCRE2
    { test_pattern_pcre2, "/pstring/pattern/pcre2" },
#endif
#ifdef PSTRING_TEST_ONIG
    { test_pattern_onig, "/pstring/pattern/onig" },
#endif
    { 0 },
};
