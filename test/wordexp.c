/*  pstring - fully-featured string library for C

    Copyright 2025-2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include <cpolyfill/assert.h>
#include <cpolyfill/exception.h>
#include <cpolyfill/test.h>

#include <pstring/pstring.h>
#include <pstring/wordexp.h>

#include <stdlib.h>

static int expand_one(pstrarray_t *dst, const char *word, int flags) {
    pstring_t src;
    pstrwrap(&src, (char *)word, 0, 0);
    return pstrexpand(dst, &src, flags, NULL);
}

int test_wordexp_literal(int seed, int rep) {
    pstrarray_t words = { 0 };
    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "hello world", 0), 0);
    PF_ASSERT_ALWAYS(words.length == 2);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "hello", 0));
    PF_ASSERT_ALWAYS(pstrequals(&words.items[1], "world", 0));
    pstrarray_free(&words);
    return 0;
}

int test_wordexp_quotes(int seed, int rep) {
    pstrarray_t words = { 0 };

    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "'hello world'", 0), 0);
    PF_ASSERT_ALWAYS(words.length == 1);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "hello world", 0));
    pstrarray_free(&words);

    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "\"hello world\"", 0), 0);
    PF_ASSERT_ALWAYS(words.length == 1);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "hello world", 0));
    pstrarray_free(&words);

    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "'hello'", 0), 0);
    PF_ASSERT_ALWAYS(words.length == 1);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "hello", 0));
    pstrarray_free(&words);

    /* quoting still allows partial-word concatenation: unquoted and
       quoted text glued together with no space between stays one
       word, and the quoted part's internal whitespace is preserved */
    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "a'b c'd", 0), 0);
    PF_ASSERT_ALWAYS(words.length == 1);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "ab cd", 0));
    pstrarray_free(&words);

    /* two separate quoted words, actually separated by unquoted IFS
       whitespace, still split into two fields */
    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "'a' 'b'", 0), 0);
    PF_ASSERT_ALWAYS(words.length == 2);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "a", 0));
    PF_ASSERT_ALWAYS(pstrequals(&words.items[1], "b", 0));
    pstrarray_free(&words);

    /* an empty quoted word still produces a (single, empty) field */
    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "''", 0), 0);
    PF_ASSERT_ALWAYS(words.length == 1);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "", 0));
    pstrarray_free(&words);

    return 0;
}

int test_wordexp_variables(int seed, int rep) {
    setenv("PSTRING_TEST_VAR", "value123", 1);
    unsetenv("PSTRING_TEST_UNSET");

    pstrarray_t words = { 0 };

    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "$PSTRING_TEST_VAR", 0), 0);
    PF_ASSERT_ALWAYS(words.length == 1);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "value123", 0));
    pstrarray_free(&words);

    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "${PSTRING_TEST_VAR}", 0), 0);
    PF_ASSERT_ALWAYS(words.length == 1);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "value123", 0));
    pstrarray_free(&words);

    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "pre-$PSTRING_TEST_VAR-post", 0), 0);
    PF_ASSERT_ALWAYS(words.length == 1);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "pre-value123-post", 0));
    pstrarray_free(&words);

    /* unset variable expands to empty */
    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "[$PSTRING_TEST_UNSET]", 0), 0);
    PF_ASSERT_ALWAYS(words.length == 1);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "[]", 0));
    pstrarray_free(&words);

    return 0;
}

int test_wordexp_variables_undef_flag(int seed, int rep) {
    unsetenv("PSTRING_TEST_UNSET");

    pstrarray_t words = { 0 };
    pstring_t src = PSTRWRAP("$PSTRING_TEST_UNSET");
    PF_ASSERT_ALWAYS(
        PSTREXPAND_BADVAL == pstrexpand(&words, &src, PSTREXPAND_UNDEF, NULL)
    );
    return 0;
}

int test_wordexp_default_value(int seed, int rep) {
    unsetenv("PSTRING_TEST_UNSET");
    setenv("PSTRING_TEST_VAR", "value123", 1);

    pstrarray_t words = { 0 };

    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "${PSTRING_TEST_UNSET:-fallback}", 0), 0);
    PF_ASSERT_ALWAYS(words.length == 1);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "fallback", 0));
    pstrarray_free(&words);

    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "${PSTRING_TEST_VAR:-fallback}", 0), 0);
    PF_ASSERT_ALWAYS(words.length == 1);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "value123", 0));
    pstrarray_free(&words);

    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "${#PSTRING_TEST_VAR}", 0), 0);
    PF_ASSERT_ALWAYS(words.length == 1);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "8", 0));
    pstrarray_free(&words);

    /* characters, not bytes */
    setenv("PSTRING_TEST_VAR", "\xC4\x8D" "aj\xFF", 1);
    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "${#PSTRING_TEST_VAR}", 0), 0);
    PF_ASSERT_ALWAYS(words.length == 1);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "4", 0));
    pstrarray_free(&words);
    setenv("PSTRING_TEST_VAR", "value123", 1);

    return 0;
}

int test_wordexp_arithmetic(int seed, int rep) {
    pstrarray_t words = { 0 };

    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "$((2 + 3 * 4))", 0), 0);
    PF_ASSERT_ALWAYS(words.length == 1);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "14", 0));
    pstrarray_free(&words);

    setenv("PSTRING_TEST_NUM", "10", 1);
    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "$((PSTRING_TEST_NUM * 2))", 0), 0);
    PF_ASSERT_ALWAYS(words.length == 1);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "20", 0));
    pstrarray_free(&words);

    return 0;
}

int test_wordexp_command_sub(int seed, int rep) {
    pstrarray_t words = { 0 };

    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "$(echo hi)", PSTREXPAND_CMD), 0);
    PF_ASSERT_ALWAYS(words.length == 1);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "hi", 0));
    pstrarray_free(&words);

    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "`echo hi`", PSTREXPAND_CMD), 0);
    PF_ASSERT_ALWAYS(words.length == 1);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "hi", 0));
    pstrarray_free(&words);

    return 0;
}

int test_wordexp_command_sub_nocmd(int seed, int rep) {
    pstrarray_t words = { 0 };

    /* commands are only run if the flag is given */
    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "$(echo hi)", 0), PSTREXPAND_CMDSUB);
    PF_ASSERT_ALWAYS_EQ(
        expand_one(&words, "\"a `echo hi`\"", PSTREXPAND_UNDEF),
        PSTREXPAND_CMDSUB
    );
    PF_ASSERT_ALWAYS(words.length == 0);
    return 0;
}

int test_wordexp_glob(int seed, int rep) {
    pstrarray_t words = { 0 };
    /* no matches, PSTRGLOB_NOCHECK-style behaviour: the literal pattern
       is kept as a single word (mirrors default POSIX wordexp) */
    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "no_such_file_*.xyz", 0), 0);
    PF_ASSERT_ALWAYS(words.length == 1);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "no_such_file_*.xyz", 0));
    pstrarray_free(&words);
    return 0;
}

int test_wordexp_trim(int seed, int rep) {
    setenv("PSTRING_TEST_PATH", "/path/to/file.tar.gz", 1);
    setenv("PSTRING_TEST_UNSET_TRIM", "", 1);
    unsetenv("PSTRING_TEST_UNSET_TRIM");

    pstrarray_t words = { 0 };

    /* '#' / '##': shortest / longest matching prefix removed */
    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "${PSTRING_TEST_PATH#*/}", 0), 0);
    PF_ASSERT_ALWAYS(words.length == 1);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "path/to/file.tar.gz", 0));
    pstrarray_free(&words);

    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "${PSTRING_TEST_PATH##*/}", 0), 0);
    PF_ASSERT_ALWAYS(words.length == 1);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "file.tar.gz", 0));
    pstrarray_free(&words);

    /* '%' / '%%': shortest / longest matching suffix removed */
    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "${PSTRING_TEST_PATH%.*}", 0), 0);
    PF_ASSERT_ALWAYS(words.length == 1);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "/path/to/file.tar", 0));
    pstrarray_free(&words);

    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "${PSTRING_TEST_PATH%%.*}", 0), 0);
    PF_ASSERT_ALWAYS(words.length == 1);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "/path/to/file", 0));
    pstrarray_free(&words);

    /* a pattern that doesn't match anything leaves the value alone */
    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "${PSTRING_TEST_PATH#nomatch}", 0), 0);
    PF_ASSERT_ALWAYS(words.length == 1);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "/path/to/file.tar.gz", 0));
    pstrarray_free(&words);

    /* '*' can match zero characters, so the shortest-match '#'/'%'
       forms with a bare '*' pattern are a no-op */
    setenv("PSTRING_TEST_WORD", "hello", 1);
    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "${PSTRING_TEST_WORD#*}", 0), 0);
    PF_ASSERT_ALWAYS(words.length == 1);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "hello", 0));
    pstrarray_free(&words);

    /* whole characters are removed, and a leading dot isn't special */
    setenv("PSTRING_TEST_TRIM_UTF8", "šaš", 1);
    PF_ASSERT_ALWAYS_EQ(
        expand_one(&words, "[${PSTRING_TEST_TRIM_UTF8%?}]", 0), 0
    );
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "[ša]", 0));
    pstrarray_free(&words);
    PF_ASSERT_ALWAYS_EQ(
        expand_one(&words, "[${PSTRING_TEST_TRIM_UTF8#?}]", 0), 0
    );
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "[aš]", 0));
    pstrarray_free(&words);
    setenv("PSTRING_TEST_TRIM_UTF8", ".a.b", 1);
    PF_ASSERT_ALWAYS_EQ(
        expand_one(&words, "[${PSTRING_TEST_TRIM_UTF8##*.}]", 0), 0
    );
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "[b]", 0));
    pstrarray_free(&words);

    /* an unset variable trims to an empty value, not an error */
    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "[${PSTRING_TEST_UNSET_TRIM#*}]", 0), 0);
    PF_ASSERT_ALWAYS(words.length == 1);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "[]", 0));
    pstrarray_free(&words);

    return 0;
}

int test_wordexp_trim_undef_flag(int seed, int rep) {
    unsetenv("PSTRING_TEST_UNSET_TRIM");

    pstrarray_t words = { 0 };
    pstring_t src = PSTRWRAP("${PSTRING_TEST_UNSET_TRIM#*}");
    PF_ASSERT_ALWAYS(
        PSTREXPAND_BADVAL == pstrexpand(&words, &src, PSTREXPAND_UNDEF, NULL)
    );
    return 0;
}

int test_wordexp_brace(int seed, int rep) {
    pstrarray_t words = { 0 };

    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "file.{c,h}", 0), 0);
    PF_ASSERT_ALWAYS(words.length == 2);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "file.c", 0));
    PF_ASSERT_ALWAYS(pstrequals(&words.items[1], "file.h", 0));
    pstrarray_free(&words);

    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "{a,b}{c,d}", 0), 0);
    PF_ASSERT_ALWAYS(words.length == 4);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "ac", 0));
    PF_ASSERT_ALWAYS(pstrequals(&words.items[1], "ad", 0));
    PF_ASSERT_ALWAYS(pstrequals(&words.items[2], "bc", 0));
    PF_ASSERT_ALWAYS(pstrequals(&words.items[3], "bd", 0));
    pstrarray_free(&words);

    /* a quoted brace group is not expanded */
    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "'{a,b}'", 0), 0);
    PF_ASSERT_ALWAYS(words.length == 1);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "{a,b}", 0));
    pstrarray_free(&words);

    /* each brace alternative still goes through normal field-splitting,
       so an embedded unquoted space in one alternative still splits */
    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "pre{a,b c}post", 0), 0);
    PF_ASSERT_ALWAYS(words.length == 3);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "preapost", 0));
    PF_ASSERT_ALWAYS(pstrequals(&words.items[1], "preb", 0));
    PF_ASSERT_ALWAYS(pstrequals(&words.items[2], "cpost", 0));
    pstrarray_free(&words);

    /* variable expansion still runs on each brace alternative */
    setenv("PSTRING_TEST_BRACE_VAR", "X", 1);
    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "${PSTRING_TEST_BRACE_VAR}{1,2}", 0), 0);
    PF_ASSERT_ALWAYS(words.length == 2);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "X1", 0));
    PF_ASSERT_ALWAYS(pstrequals(&words.items[1], "X2", 0));
    pstrarray_free(&words);

    return 0;
}

int test_wordexp_errors(int seed, int rep) {
    pstrarray_t words = { 0 };
    pstring_t src = PSTRWRAP("hello");
    PF_ASSERT_ALWAYS(PSTRTHROW_EINVAL == pstrexpand(NULL, &src, 0, NULL));
    PF_ASSERT_ALWAYS(PSTRTHROW_EINVAL == pstrexpand(&words, NULL, 0, NULL));
    return 0;
}

/* Expands `text` and writes the words to `out` as "[a][b]". */
static void expand_all(pstring_t *out, const char *text) {
    pstrarray_t words = { 0 };

    pstrclear(out);
    PF_ASSERT_ALWAYS_EQ(expand_one(&words, text, 0), 0);
    for (size_t i = 0; i < words.length; i++)
        PF_ASSERT_ALWAYS_EQ(pstrfmt(out, "[%P]", &words.items[i]), 0);
    pstrarray_free(&words);
}

int test_wordexp_quoted_glob(int seed, int rep) {
    const char *path = "pstring-test-wordexp.tmp";
    pstring_t out = { 0 }, quoted = { 0 };

#define EXPECT(text, expected) \
    expand_all(&out, text);    \
    PF_ASSERT_ALWAYS_STR_EQ(pstrbuf(&out), expected)

    PF_ASSERT_ALWAYS_EQ(pstrwriteall(PSTR(""), path), 0);
    EXPECT("pstring-test-wordexp.*", "[pstring-test-wordexp.tmp]");
    EXPECT("'pstring-test-'wordexp.*", "[pstring-test-wordexp.tmp]");
    EXPECT("'pstring-test-wordexp.*'", "[pstring-test-wordexp.*]");
    EXPECT("\"pstring-test-wordexp.*\"", "[pstring-test-wordexp.*]");
    EXPECT("pstring-test-wordexp.\\*", "[pstring-test-wordexp.*]");
    EXPECT("pstring-test-?'*'", "[pstring-test-?*]");
    remove(path);

    EXPECT("no-such-file-'[a]'\\\\*", "[no-such-file-[a]\\*]");
    EXPECT("a\\ b", "[a b]");
    EXPECT("a~b c~", "[a~b][c~]");
    EXPECT(
        "a-word-that-is-too-long-to-be-stored-inline b",
        "[a-word-that-is-too-long-to-be-stored-inline][b]"
    );

    /* quoting always results in the same word */
    pstring_t word = PSTRWRAP(" *?[a]~$HOME `x` \\ \"it's\" {a,b} | ; ");
    PF_ASSERT_ALWAYS_EQ(pstrenc_shell(&quoted, &word), 0);
    pstrarray_t words = { 0 };
    PF_ASSERT_ALWAYS_EQ(pstrexpand(&words, &quoted, 0, NULL), 0);
    PF_ASSERT_ALWAYS(words.length == 1);
    PF_ASSERT_ALWAYS(pstrequal(&words.items[0], &word));
    pstrarray_free(&words);

    /* operators are allowed inside of expansions */
    EXPECT("$((1<2))$((6&3))", "[12]");
    EXPECT("a${PSTRING_TEST_NOT_SET:-;}b", "[a;b]");
    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "a|b", 0), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "$(a", 0), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "`a", 0), PSTRING_EINVAL);
#undef EXPECT

    pstrfree(&out);
    pstrfree(&quoted);
    return 0;
}

int test_wordexp_flags(int seed, int rep) {
    pstrarray_t words = { 0 };

    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "a b", PSTREXPAND_APPEND), 0);
    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "c", PSTREXPAND_APPEND), 0);
    PF_ASSERT_ALWAYS(words.length == 3);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[2], "c", 0));

    /* nothing changes on error */
    PF_ASSERT_ALWAYS(expand_one(&words, "'", PSTREXPAND_APPEND) < 0);
    PF_ASSERT_ALWAYS(expand_one(&words, "'", PSTREXPAND_REUSE) < 0);
    PF_ASSERT_ALWAYS(words.length == 3);

    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "d", PSTREXPAND_REUSE), 0);
    PF_ASSERT_ALWAYS(words.length == 1);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "d", 0));

    pstrarray_free(&words);
    return 0;
}

/* Expands `$X` to "x" and throws for any other variable. */
static int expand_throws(
    void *dst, void *src, int flags, int kind, void *user
) {
    if (kind != PSTREXPAND_NAMED)
        return pstrexpand_default_cb(dst, src, flags, kind, user);
    if (pstrequals(src, "X", 0))
        return pstrcats(dst, "x", 0);
    return PSTRTHROW(PSTRING_EDOM, "thrown by the callback");
}

int test_wordexp_throw(int seed, int rep) {
    pstrarray_t words = { 0 };
    pstring_t src = PSTRWRAP("$X {a,b}$X $Y");
    volatile int caught = 0;

    PF_ASSERT_ALWAYS_EQ(expand_one(&words, "kept", 0), 0);

    /* the expansion frees its words before the exception goes on; leaks
       show with sanitizers */
    /* clang-format off */
    PF_TRY(pf_exception_thread_stack(), PSTRING_EXCEPTION, 0) {
        pstrexpand_with(&words, &src, PSTREXPAND_APPEND, expand_throws, NULL);
    } PF_CATCH(e) {
        caught = e->code == PSTRING_EDOM;
    } PF_TRY_END;
    /* clang-format on */

    PF_ASSERT_ALWAYS(caught);
    PF_ASSERT_ALWAYS(words.length == 1);
    PF_ASSERT_ALWAYS(pstrequals(&words.items[0], "kept", 0));

    PF_ASSERT_ALWAYS_EQ(
        pstrexpand_with(&words, &src, PSTREXPAND_APPEND, expand_throws, NULL),
        PSTRING_EDOM
    );
    PF_ASSERT_ALWAYS(words.length == 1);

    pstrarray_free(&words);
    return 0;
}

const pf_test_t suite_wordexp[] = {
    { test_wordexp_literal, "/pstring/wordexp/literal" },
    { test_wordexp_quotes, "/pstring/wordexp/quotes" },
    { test_wordexp_variables, "/pstring/wordexp/variables" },
    { test_wordexp_variables_undef_flag,
      "/pstring/wordexp/variables_undef_flag" },
    { test_wordexp_default_value, "/pstring/wordexp/default_value" },
    { test_wordexp_arithmetic, "/pstring/wordexp/arithmetic" },
    { test_wordexp_command_sub, "/pstring/wordexp/command_sub" },
    { test_wordexp_command_sub_nocmd, "/pstring/wordexp/command_sub_nocmd" },
    { test_wordexp_glob, "/pstring/wordexp/glob" },
    { test_wordexp_trim, "/pstring/wordexp/trim" },
    { test_wordexp_trim_undef_flag, "/pstring/wordexp/trim_undef_flag" },
    { test_wordexp_brace, "/pstring/wordexp/brace" },
    { test_wordexp_errors, "/pstring/wordexp/errors" },
    { test_wordexp_quoted_glob, "/pstring/wordexp/quoted_glob" },
    { test_wordexp_flags, "/pstring/wordexp/flags" },
    { test_wordexp_throw, "/pstring/wordexp/throw" },
    { 0 },
};
