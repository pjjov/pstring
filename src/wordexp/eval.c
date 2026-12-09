/*  pstring - fully-featured string library for C

    Copyright 2025-2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include <pstring/core.h>
#include <pstring/eval.h>
#include <pstring/format.h>

#include <cpolyfill/ctype.h>

#include <limits.h>
#include <stdlib.h>
#include <string.h>

/** A straightforward recursive-descent parser over the token stream,
    evaluating as it goes rather than building an AST -- arithmetic
    expansions are short-lived and small, so there is no reuse to justify
    the extra allocation a separate parse tree would need. */
struct eval_state {
    const char *p;
    const char *end;
    pstreval_get_fn *get;
    pstreval_set_fn *set;
    void *user;
    int error;
    int skip;  /* in an operand that isn't evaluated, only parsed */
    int depth; /* of nested expressions */
};

#define MAX_DEPTH 256

static void set_error(struct eval_state *e, int code) {
    if (!e->error)
        e->error = code;
}

/** Enters a nested expression. If there are too many, the rest of the input
    is dropped, so that parsing ends with an error. */
static int enter(struct eval_state *e) {
    if (e->depth >= MAX_DEPTH) {
        set_error(e, PSTRING_ERANGE);
        e->p = e->end;
        return 0;
    }

    e->depth++;
    return 1;
}

/* Arithmetic wraps around on overflow, which is undefined if it's signed. */
static long long wrap_add(long long a, long long b) {
    return (long long)((unsigned long long)a + (unsigned long long)b);
}

static long long wrap_sub(long long a, long long b) {
    return (long long)((unsigned long long)a - (unsigned long long)b);
}

static long long wrap_mul(long long a, long long b) {
    return (long long)((unsigned long long)a * (unsigned long long)b);
}

static void skip_ws(struct eval_state *e) {
    while (e->p < e->end && pf_isspace((unsigned char)*e->p))
        e->p++;
}

static int peek(struct eval_state *e, const char *tok) {
    skip_ws(e);
    size_t len = strlen(tok);
    if ((size_t)(e->end - e->p) < len)
        return 0;
    if (memcmp(e->p, tok, len) != 0)
        return 0;

    if ((size_t)(e->end - e->p) == len)
        return 1;

    /* Don't let "<" match the start of "<<" or "<=", and "<<" the start of
       "<<=". Other characters can start the next operand, as in "2*-3". */
    char next = e->p[len];
    if (len == 1 && next == tok[0] && strchr("+-&|<>=", next))
        return 0;
    if (next == '='
        && (len == 1 || 0 == strcmp(tok, "<<") || 0 == strcmp(tok, ">>")))
        return !strchr("+-*/%&|^<>=!", tok[0]);
    return 1;
}

static int accept(struct eval_state *e, const char *tok) {
    if (!peek(e, tok))
        return 0;
    e->p += strlen(tok);
    return 1;
}

static int is_ident_start(char c) {
    return pf_isalpha((unsigned char)c) || c == '_';
}

static int is_ident_char(char c) {
    return pf_isalnum((unsigned char)c) || c == '_';
}

static long long eval_ternary(struct eval_state *e);
static long long eval_assign(struct eval_state *e);

/** Reads a bare identifier (variable name) starting at the current
    position, returning its extent. Caller has already confirmed
    `is_ident_start` at `e->p`. */
static void read_ident(
    struct eval_state *e, const char **start, const char **stop
) {
    *start = e->p;
    while (e->p < e->end && is_ident_char(*e->p))
        e->p++;
    *stop = e->p;
}

static long long get_var(
    struct eval_state *e, const char *start, const char *stop
) {
    pstring_t name;
    pstrrange(&name, NULL, start, stop);

    if (!e->get || e->skip || e->error)
        return 0;

    long long value = 0;
    int rc = e->get(&value, &name, e->user);
    if (rc)
        set_error(e, rc);
    return value;
}

static void set_var(
    struct eval_state *e, const char *start, const char *stop, long long value
) {
    pstring_t name;
    pstrrange(&name, NULL, start, stop);

    if (!e->set)
        set_error(e, PSTRING_EINVAL);
    if (e->skip || e->error)
        return;

    int rc = e->set(&name, value, e->user);
    if (rc)
        set_error(e, rc);
}

/** Parses a primary expression: literal, parenthesised sub-expression,
    or identifier (with an optional pre/post `++`/`--`, which shells
    support inside arithmetic contexts). */
static long long eval_primary(struct eval_state *e) {
    skip_ws(e);

    if (accept(e, "(")) {
        long long v = eval_assign(e);
        skip_ws(e);
        if (!accept(e, ")"))
            set_error(e, PSTRING_EINVAL);
        return v;
    }

    if (accept(e, "++") || accept(e, "--")) {
        int inc = e->p[-1] == '+' ? 1 : -1;
        skip_ws(e);
        if (e->p == e->end || !is_ident_start(*e->p)) {
            set_error(e, PSTRING_EINVAL);
            return 0;
        }
        const char *start, *stop;
        read_ident(e, &start, &stop);
        long long v = wrap_add(get_var(e, start, stop), inc);
        set_var(e, start, stop, v);
        return v;
    }

    if (e->p < e->end && (pf_isdigit((unsigned char)*e->p))) {
        uint64_t v = 0;
        pstr__read_uint64(&v, &e->p, e->end, 0);
        return v > LLONG_MAX ? LLONG_MAX : (long long)v;
    }

    if (e->p < e->end && is_ident_start(*e->p)) {
        const char *start, *stop;
        read_ident(e, &start, &stop);

        skip_ws(e);
        if (accept(e, "++") || accept(e, "--")) {
            int inc = e->p[-1] == '+' ? 1 : -1;
            long long v = get_var(e, start, stop);
            set_var(e, start, stop, wrap_add(v, inc));
            return v; /* post-increment yields the OLD value */
        }

        return get_var(e, start, stop);
    }

    set_error(e, PSTRING_EINVAL);
    return 0;
}

static long long eval_unary(struct eval_state *e) {
    if (!enter(e))
        return 0;

    long long v;
    if (accept(e, "-"))
        v = wrap_sub(0, eval_unary(e));
    else if (accept(e, "+"))
        v = eval_unary(e);
    else if (accept(e, "!"))
        v = !eval_unary(e);
    else if (accept(e, "~"))
        v = ~eval_unary(e);
    else
        v = eval_primary(e);

    e->depth--;
    return v;
}

static long long checked_div(struct eval_state *e, long long a, long long b) {
    if (b == 0) {
        if (!e->skip)
            set_error(e, PSTRING_ERANGE);
        return 0;
    }
    /* INT64_MIN / -1 overflows a two's-complement signed division */
    if (a == LLONG_MIN && b == -1)
        return LLONG_MIN;
    return a / b;
}

static long long checked_mod(struct eval_state *e, long long a, long long b) {
    if (b == 0) {
        if (!e->skip)
            set_error(e, PSTRING_ERANGE);
        return 0;
    }
    if (a == LLONG_MIN && b == -1)
        return 0;
    return a % b;
}

static long long eval_mul(struct eval_state *e) {
    long long v = eval_unary(e);
    for (;;) {
        skip_ws(e);
        if (accept(e, "*"))
            v = wrap_mul(v, eval_unary(e));
        else if (accept(e, "/"))
            v = checked_div(e, v, eval_unary(e));
        else if (accept(e, "%"))
            v = checked_mod(e, v, eval_unary(e));
        else
            return v;
    }
}

static long long eval_add(struct eval_state *e) {
    long long v = eval_mul(e);
    for (;;) {
        skip_ws(e);
        if (accept(e, "+"))
            v = wrap_add(v, eval_mul(e));
        else if (accept(e, "-"))
            v = wrap_sub(v, eval_mul(e));
        else
            return v;
    }
}

static long long eval_shift(struct eval_state *e) {
    long long v = eval_add(e);
    for (;;) {
        skip_ws(e);
        if (accept(e, "<<"))
            v = (long long)((unsigned long long)v << (eval_add(e) & 63));
        else if (accept(e, ">>"))
            v = v >> (eval_add(e) & 63);
        else
            return v;
    }
}

static long long eval_relational(struct eval_state *e) {
    long long v = eval_shift(e);
    for (;;) {
        skip_ws(e);
        if (accept(e, "<="))
            v = v <= eval_shift(e);
        else if (accept(e, ">="))
            v = v >= eval_shift(e);
        else if (accept(e, "<"))
            v = v < eval_shift(e);
        else if (accept(e, ">"))
            v = v > eval_shift(e);
        else
            return v;
    }
}

static long long eval_equality(struct eval_state *e) {
    long long v = eval_relational(e);
    for (;;) {
        skip_ws(e);
        if (accept(e, "=="))
            v = v == eval_relational(e);
        else if (accept(e, "!="))
            v = v != eval_relational(e);
        else
            return v;
    }
}

static long long eval_bitand(struct eval_state *e) {
    long long v = eval_equality(e);
    while (accept(e, "&"))
        v = v & eval_equality(e);
    return v;
}

static long long eval_bitxor(struct eval_state *e) {
    long long v = eval_bitand(e);
    while (accept(e, "^"))
        v = v ^ eval_bitand(e);
    return v;
}

static long long eval_bitor(struct eval_state *e) {
    long long v = eval_bitxor(e);
    while (accept(e, "|"))
        v = v | eval_bitxor(e);
    return v;
}

/* The right operand is always parsed, but it's only evaluated if the left one
   doesn't decide the result. */
static long long eval_and(struct eval_state *e) {
    long long v = eval_bitor(e);
    while (accept(e, "&&")) {
        int skip = !v;
        e->skip += skip;
        long long rhs = eval_bitor(e);
        e->skip -= skip;
        v = v && rhs;
    }
    return v;
}

static long long eval_or(struct eval_state *e) {
    long long v = eval_and(e);
    while (accept(e, "||")) {
        int skip = !!v;
        e->skip += skip;
        long long rhs = eval_and(e);
        e->skip -= skip;
        v = v || rhs;
    }
    return v;
}

static long long eval_ternary(struct eval_state *e) {
    if (!enter(e))
        return 0;

    long long v = eval_or(e);

    if (accept(e, "?")) {
        int cond = !!v;

        e->skip += !cond;
        long long a = eval_assign(e);
        e->skip -= !cond;

        if (!accept(e, ":"))
            set_error(e, PSTRING_EINVAL);

        e->skip += cond;
        long long b = eval_ternary(e);
        e->skip -= cond;

        v = cond ? a : b;
    }

    e->depth--;
    return v;
}

/** Assignment is right-associative and binds an identifier that must
    appear literally to the left of the operator -- `a = b = 3` and
    `a += 2` are valid, `1 = 2` is not. Because the grammar is otherwise
    only concerned with values, this peeks ahead for `ident <ws>* op=`
    before committing to the assignment interpretation. */
static long long eval_assign_inner(struct eval_state *e) {
    const char *save = e->p;

    skip_ws(e);
    if (e->p < e->end && is_ident_start(*e->p)) {
        const char *start, *stop;
        read_ident(e, &start, &stop);
        skip_ws(e);

        static const char *const compound[] = {
            "+=", "-=", "*=", "/=", "%=", "&=", "^=", "|=", "<<=", ">>=", NULL
        };

        for (int i = 0; compound[i]; i++) {
            if (accept(e, compound[i])) {
                long long rhs = eval_assign(e);
                long long cur = get_var(e, start, stop);
                long long v;
                switch (compound[i][0]) {
                    /* clang-format off */
                case '+': v = wrap_add(cur, rhs); break;
                case '-': v = wrap_sub(cur, rhs); break;
                case '*': v = wrap_mul(cur, rhs); break;
                case '/': v = checked_div(e, cur, rhs); break;
                case '%': v = checked_mod(e, cur, rhs); break;
                case '&': v = cur & rhs; break;
                case '^': v = cur ^ rhs; break;
                case '|': v = cur | rhs; break;
                    /* clang-format on */
                default:
                    v = compound[i][1] == '<'
                        ? (long long)((unsigned long long)cur << (rhs & 63))
                        : cur >> (rhs & 63);
                    break;
                }
                set_var(e, start, stop, v);
                return v;
            }
        }

        if (accept(e, "=")) {
            long long v = eval_assign(e);
            set_var(e, start, stop, v);
            return v;
        }
    }

    /* not an assignment after all -- rewind and parse normally */
    e->p = save;
    return eval_ternary(e);
}

static long long eval_assign(struct eval_state *e) {
    if (!enter(e))
        return 0;

    long long v = eval_assign_inner(e);
    e->depth--;
    return v;
}

static long long eval_comma(struct eval_state *e) {
    long long v = eval_assign(e);
    while (accept(e, ","))
        v = eval_assign(e);
    return v;
}

int pstreval(
    long long *out,
    const pstring_t *expr,
    pstreval_get_fn *get,
    pstreval_set_fn *set,
    void *user
) {
    if (!out || !expr)
        return PSTRTHROW_EINVAL;

    struct eval_state e = {
        .p = pstrbuf(expr),
        .end = pstrend(expr),
        .get = get,
        .set = set,
        .user = user,
        .error = 0,
    };

    long long result = eval_comma(&e);

    skip_ws(&e);
    if (!e.error && e.p != e.end)
        e.error = PSTRING_EINVAL; /* trailing garbage */

    if (e.error)
        return PSTRTHROW(e.error, NULL);

    *out = result;
    return PSTRING_OK;
}
