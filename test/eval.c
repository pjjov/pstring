/*  pstring - fully-featured string library for C

    Copyright 2025-2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include <cpolyfill/assert.h>
#include <cpolyfill/test.h>

#include <pstring/eval.h>
#include <pstring/pstring.h>

#define MAX_VARS 8

struct env {
    pstring_t names[MAX_VARS];
    long long values[MAX_VARS];
    int count;
};

static int env_get(long long *out, const pstring_t *name, void *user) {
    struct env *env = user;
    for (int i = 0; i < env->count; i++) {
        if (pstrequal(&env->names[i], name)) {
            *out = env->values[i];
            return PSTRING_OK;
        }
    }
    *out = 0;
    return PSTRING_OK;
}

static int env_set(const pstring_t *name, long long value, void *user) {
    struct env *env = user;
    for (int i = 0; i < env->count; i++) {
        if (pstrequal(&env->names[i], name)) {
            env->values[i] = value;
            return PSTRING_OK;
        }
    }
    if (env->count >= MAX_VARS)
        return PSTRING_ENOMEM;
    env->names[env->count] = *name;
    env->values[env->count] = value;
    env->count++;
    return PSTRING_OK;
}

static long long eval_str(
    const char *expr, pstreval_get_fn *get, pstreval_set_fn *set, void *user
) {
    long long out = 0xdeadbeef;
    pstring_t str;
    pstrwrap(&str, (char *)expr, 0, 0);
    int rc = pstreval(&out, &str, get, set, user);
    PF_ASSERT_ALWAYS_EQ(rc, 0);
    return out;
}

int test_eval_literals(int seed, int rep) {
    PF_ASSERT_ALWAYS(0 == eval_str("0", NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(42 == eval_str("42", NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(255 == eval_str("0xff", NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(255 == eval_str("0XFF", NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(8 == eval_str("010", NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(0 == eval_str("  0  ", NULL, NULL, NULL));
    return 0;
}

int test_eval_arithmetic(int seed, int rep) {
    PF_ASSERT_ALWAYS(7 == eval_str("3 + 4", NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(-1 == eval_str("3 - 4", NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(12 == eval_str("3 * 4", NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(3 == eval_str("10 / 3", NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(1 == eval_str("10 % 3", NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(14 == eval_str("2 + 3 * 4", NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(20 == eval_str("(2 + 3) * 4", NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(-5 == eval_str("-5", NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(5 == eval_str("- -5", NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(5 == eval_str("+5", NULL, NULL, NULL));
    return 0;
}

int test_eval_division_errors(int seed, int rep) {
    long long out;
    PF_ASSERT_ALWAYS(
        PSTRING_ERANGE == pstreval(&out, &PSTRWRAP("1 / 0"), NULL, NULL, NULL)
    );
    PF_ASSERT_ALWAYS(
        PSTRING_ERANGE == pstreval(&out, &PSTRWRAP("1 % 0"), NULL, NULL, NULL)
    );
    return 0;
}

int test_eval_bitwise(int seed, int rep) {
    PF_ASSERT_ALWAYS(6 == eval_str("2 | 4", NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(0 == eval_str("2 & 4", NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(6 == eval_str("2 ^ 4", NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(-1 == eval_str("~0", NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(8 == eval_str("1 << 3", NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(1 == eval_str("8 >> 3", NULL, NULL, NULL));
    return 0;
}

int test_eval_comparisons(int seed, int rep) {
    PF_ASSERT_ALWAYS(1 == eval_str("3 < 4", NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(0 == eval_str("4 < 3", NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(1 == eval_str("4 <= 4", NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(1 == eval_str("4 >= 4", NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(1 == eval_str("3 == 3", NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(1 == eval_str("3 != 4", NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(0 == eval_str("!3", NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(1 == eval_str("!0", NULL, NULL, NULL));
    return 0;
}

int test_eval_logical(int seed, int rep) {
    PF_ASSERT_ALWAYS(1 == eval_str("1 && 1", NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(0 == eval_str("1 && 0", NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(1 == eval_str("0 || 1", NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(0 == eval_str("0 || 0", NULL, NULL, NULL));
    /* short-circuit still runs the RHS in this implementation, but the
       overall value must still reflect the shell truth table */
    PF_ASSERT_ALWAYS(1 == eval_str("1 ? 1 : 0", NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(0 == eval_str("0 ? 1 : 0", NULL, NULL, NULL));
    /* both branches are always parsed and evaluated (no short-circuit),
       matching this implementation's straightforward recursive design */
    PF_ASSERT_ALWAYS(2 == eval_str("1 ? 2 : 3", NULL, NULL, NULL));
    return 0;
}

int test_eval_comma(int seed, int rep) {
    PF_ASSERT_ALWAYS(4 == eval_str("1, 2, 3, 4", NULL, NULL, NULL));
    return 0;
}

int test_eval_variables(int seed, int rep) {
    struct env env = { .count = 0 };
    PF_ASSERT_ALWAYS(0 == eval_str("undefined_var", env_get, env_set, &env));

    eval_str("x = 5", env_get, env_set, &env);
    PF_ASSERT_ALWAYS(5 == eval_str("x", env_get, env_set, &env));

    PF_ASSERT_ALWAYS(8 == eval_str("x + 3", env_get, env_set, &env));

    eval_str("x += 10", env_get, env_set, &env);
    PF_ASSERT_ALWAYS(15 == eval_str("x", env_get, env_set, &env));

    eval_str("x -= 5", env_get, env_set, &env);
    PF_ASSERT_ALWAYS(10 == eval_str("x", env_get, env_set, &env));

    eval_str("x *= 3", env_get, env_set, &env);
    PF_ASSERT_ALWAYS(30 == eval_str("x", env_get, env_set, &env));

    eval_str("x /= 4", env_get, env_set, &env);
    PF_ASSERT_ALWAYS(7 == eval_str("x", env_get, env_set, &env));

    eval_str("x %= 4", env_get, env_set, &env);
    PF_ASSERT_ALWAYS(3 == eval_str("x", env_get, env_set, &env));

    eval_str("y = x = 9", env_get, env_set, &env);
    PF_ASSERT_ALWAYS(9 == eval_str("x", env_get, env_set, &env));
    PF_ASSERT_ALWAYS(9 == eval_str("y", env_get, env_set, &env));

    return 0;
}

int test_eval_incdec(int seed, int rep) {
    struct env env = { .count = 0 };
    eval_str("x = 5", env_get, env_set, &env);

    PF_ASSERT_ALWAYS(5 == eval_str("x++", env_get, env_set, &env));
    PF_ASSERT_ALWAYS(6 == eval_str("x", env_get, env_set, &env));

    PF_ASSERT_ALWAYS(7 == eval_str("++x", env_get, env_set, &env));
    PF_ASSERT_ALWAYS(7 == eval_str("x", env_get, env_set, &env));

    PF_ASSERT_ALWAYS(7 == eval_str("x--", env_get, env_set, &env));
    PF_ASSERT_ALWAYS(6 == eval_str("x", env_get, env_set, &env));

    PF_ASSERT_ALWAYS(5 == eval_str("--x", env_get, env_set, &env));
    PF_ASSERT_ALWAYS(5 == eval_str("x", env_get, env_set, &env));

    return 0;
}

int test_eval_no_callbacks(int seed, int rep) {
    long long out;
    PF_ASSERT_ALWAYS(0 == eval_str("unset_variable", NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(
        PSTRING_EINVAL == pstreval(&out, &PSTRWRAP("x = 5"), NULL, NULL, NULL)
    );
    return 0;
}

int test_eval_errors(int seed, int rep) {
    long long out;
    PF_ASSERT_ALWAYS(
        PSTRING_EINVAL == pstreval(NULL, &PSTRWRAP("1"), NULL, NULL, NULL)
    );
    PF_ASSERT_ALWAYS(PSTRING_EINVAL == pstreval(&out, NULL, NULL, NULL, NULL));
    PF_ASSERT_ALWAYS(
        PSTRING_EINVAL == pstreval(&out, &PSTRWRAP(""), NULL, NULL, NULL)
    );
    PF_ASSERT_ALWAYS(
        PSTRING_EINVAL == pstreval(&out, &PSTRWRAP("1 +"), NULL, NULL, NULL)
    );
    PF_ASSERT_ALWAYS(
        PSTRING_EINVAL == pstreval(&out, &PSTRWRAP("(1"), NULL, NULL, NULL)
    );
    PF_ASSERT_ALWAYS(
        PSTRING_EINVAL == pstreval(&out, &PSTRWRAP("1 2"), NULL, NULL, NULL)
    );
    PF_ASSERT_ALWAYS(
        PSTRING_EINVAL == pstreval(&out, &PSTRWRAP("1 ? 2"), NULL, NULL, NULL)
    );
    PF_ASSERT_ALWAYS(
        PSTRING_EINVAL == pstreval(&out, &PSTRWRAP("1 = 2"), NULL, NULL, NULL)
    );
    return 0;
}

int test_eval_slice(int seed, int rep) {
    long long out = 0;
    pstring_t slice;

    /* digits after the end of the slice are not a part of it */
    PF_ASSERT_ALWAYS_EQ(pstrslice(&slice, PSTR("1+2345"), 0, 3), 0);
    PF_ASSERT_ALWAYS_EQ(pstreval(&out, &slice, NULL, NULL, NULL), 0);
    PF_ASSERT_ALWAYS(out == 3);
    return 0;
}

int test_eval_negative(int seed, int rep) {
    struct env env = { 0 };

    PF_ASSERT_ALWAYS(eval_str("2*-3", NULL, NULL, NULL) == -6);
    PF_ASSERT_ALWAYS(eval_str("1<-1", NULL, NULL, NULL) == 0);
    PF_ASSERT_ALWAYS(eval_str("0==-1", NULL, NULL, NULL) == 0);
    PF_ASSERT_ALWAYS(eval_str("1&&-1", NULL, NULL, NULL) == 1);
    PF_ASSERT_ALWAYS(eval_str("!-1", NULL, NULL, NULL) == 0);
    PF_ASSERT_ALWAYS(eval_str("3- -1", NULL, NULL, NULL) == 4);
    PF_ASSERT_ALWAYS(eval_str("3+-1", NULL, NULL, NULL) == 2);
    PF_ASSERT_ALWAYS(eval_str("x=-1", env_get, env_set, &env) == -1);
    PF_ASSERT_ALWAYS(eval_str("x-=-3", env_get, env_set, &env) == 2);
    PF_ASSERT_ALWAYS(eval_str("x<<=2", env_get, env_set, &env) == 8);
    PF_ASSERT_ALWAYS(eval_str("x==8", env_get, env_set, &env) == 1);

    /* overflow wraps around */
    PF_ASSERT_ALWAYS(
        eval_str("9223372036854775807+1", NULL, NULL, NULL) == INT64_MIN
    );
    PF_ASSERT_ALWAYS(
        eval_str("-(-9223372036854775807-1)", NULL, NULL, NULL) == INT64_MIN
    );
    return 0;
}

int test_eval_lazy(int seed, int rep) {
    struct env env = { 0 };

    PF_ASSERT_ALWAYS(eval_str("0 && 1/0", NULL, NULL, NULL) == 0);
    PF_ASSERT_ALWAYS(eval_str("1 || 1/0", NULL, NULL, NULL) == 1);
    PF_ASSERT_ALWAYS(eval_str("1 ? 2 : 1/0", NULL, NULL, NULL) == 2);
    PF_ASSERT_ALWAYS(eval_str("0 ? 1%0 : 3", NULL, NULL, NULL) == 3);
    PF_ASSERT_ALWAYS(
        eval_str("0 && (1 || (x=1))", env_get, env_set, &env) == 0
    );
    PF_ASSERT_ALWAYS(eval_str("1 ? 4 : x++", env_get, env_set, &env) == 4);
    PF_ASSERT_ALWAYS(env.count == 0);
    PF_ASSERT_ALWAYS(eval_str("1 && (x=7)", env_get, env_set, &env) == 1);
    PF_ASSERT_ALWAYS(env.count == 1 && env.values[0] == 7);

    /* operands that are skipped still have to be valid */
    long long out;
    PF_ASSERT_ALWAYS(
        PSTRING_EINVAL == pstreval(&out, PSTR("0 && )"), NULL, NULL, NULL)
    );
    return 0;
}

int test_eval_depth(int seed, int rep) {
    static const char chars[] = "(-!";
    pstring_t str = { 0 };
    long long out;

    for (int i = 0; chars[i]; i++) {
        pstrclear(&str);
        PF_ASSERT_ALWAYS_EQ(pstrinsertc(&str, 0, 100000, chars[i]), 0);
        PF_ASSERT_ALWAYS(pstreval(&out, &str, NULL, NULL, NULL) < 0);
    }

    pstrclear(&str);
    for (int i = 0; i < 50; i++)
        PF_ASSERT_ALWAYS_EQ(pstrcatc(&str, '('), 0);
    PF_ASSERT_ALWAYS_EQ(pstrcatc(&str, '1'), 0);
    for (int i = 0; i < 50; i++)
        PF_ASSERT_ALWAYS_EQ(pstrcatc(&str, ')'), 0);
    PF_ASSERT_ALWAYS_EQ(pstreval(&out, &str, NULL, NULL, NULL), 0);
    PF_ASSERT_ALWAYS(out == 1);

    pstrfree(&str);
    return 0;
}

const pf_test_t suite_eval[] = {
    { test_eval_literals, "/pstring/eval/literals" },
    { test_eval_arithmetic, "/pstring/eval/arithmetic" },
    { test_eval_division_errors, "/pstring/eval/division_errors" },
    { test_eval_bitwise, "/pstring/eval/bitwise" },
    { test_eval_comparisons, "/pstring/eval/comparisons" },
    { test_eval_logical, "/pstring/eval/logical" },
    { test_eval_comma, "/pstring/eval/comma" },
    { test_eval_variables, "/pstring/eval/variables" },
    { test_eval_incdec, "/pstring/eval/incdec" },
    { test_eval_no_callbacks, "/pstring/eval/no_callbacks" },
    { test_eval_errors, "/pstring/eval/errors" },
    { test_eval_slice, "/pstring/eval/slice" },
    { test_eval_negative, "/pstring/eval/negative" },
    { test_eval_lazy, "/pstring/eval/lazy" },
    { test_eval_depth, "/pstring/eval/depth" },
    { 0 },
};
