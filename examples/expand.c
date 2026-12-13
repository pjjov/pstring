/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

/* Expands lines into words as a POSIX shell does, without running anything.
   A line NAME=VALUE sets a variable of the program; other lines are expanded
   and printed one word per bracket pair.

       ./expand [FILE]
       ./expand examples/data/words.txt
       echo 'photo{01..03}.{jpg,png}' | ./expand

   Variables of the program come first, then those of the environment, so
   $HOME works. Arithmetic, $((count += 1)), and ${NAME:=word} assign
   variables of the program. Commands, $(...), are refused.

   Shows: pstrexpand_with and a custom callback, pstreval with variables,
   pstrarray_t as a small table, slices of slices, and pstrglob_match.
*/

#include <pstring/pstring.h>

#include <cpolyfill/io.h>

#include <stdio.h>

static const char name_chars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
                                 "abcdefghijklmnopqrstuvwxyz0123456789_";

/* Two parallel lists: names.items[i] has the value values.items[i]. */
typedef struct variables {
    pstrarray_t names;
    pstrarray_t values;
} variables;

static pstring_t *lookup(const variables *vars, const pstring_t *name) {
    pstring_t *found = pstrarray_find(&vars->names, name);
    return found ? &vars->values.items[found - vars->names.items] : NULL;
}

static int assign(
    variables *vars, const pstring_t *name, const pstring_t *value
) {
    pstring_t *old = lookup(vars, name);

    if (old) {
        pstrclear(old);
        return pstrcat(old, value);
    }
    /* pstrarray_add stores copies, so name and value can be slices. */
    int rc = pstrarray_add(&vars->names, name);
    if (!rc && (rc = pstrarray_add(&vars->values, value)) != PSTRING_OK)
        pstrarray_pop(&vars->names, NULL);
    return rc;
}

/* Callbacks of pstreval: an unset or non-numeric variable is 0. */
static int arith_get(long long *out, const pstring_t *name, void *user) {
    const pstring_t *value = lookup(user, name);
    int64_t n = 0;

    if (value && pstrtoint64(&n, value, NULL, 10) != PSTRING_OK)
        n = 0;
    *out = n;
    return PSTRING_OK;
}

static int arith_set(const pstring_t *name, long long value, void *user) {
    char buffer[32];
    pstring_t text;
    int length = snprintf(buffer, sizeof(buffer), "%lld", value);

    return pstrwrapb(&text, buffer, (size_t)length, sizeof(buffer))
        || assign(user, name, &text);
}

/* ${...}: body is the text between the braces. Variables of the program
   support ${NAME}, ${#NAME}, ${NAME:-word}, ${NAME:=word}, ${NAME:+word} and
   the patterns ${NAME#glob}, ${NAME##glob}, ${NAME%glob} and ${NAME%%glob}.
   Other names go to the default callback, which reads the environment. */
static int expand_brace(
    pstring_t *dst, pstring_t *body, int flags, variables *vars
) {
    pstring_t name = *body; /* slices can be copied and shortened */
    pstring_t rest;
    pstring_t unset = { 0 }; /* empty, and never grows, so never freed */
    int length = pstrget(&name, 0) == '#' && pstrlen(&name) > 1;

    if (length)
        pstrldrop(&name, 1);
    pstrrdrop(&name, pstrlen(&name) - pstrspn(&name, name_chars));
    pstrrange(&rest, body, pstrend(&name), pstrend(body));

    pstring_t *value = lookup(vars, &name);
    char op = pstrget(&rest, 0);
    char sub = pstrget(&rest, 1);

    if (!value && op == ':' && sub == '=')
        value = &unset; /* assigned below */
    else if (!value)
        return pstrexpand_default_cb(dst, body, flags, PSTREXPAND_BRACE, NULL);

    if (op == '\0')
        return length ? pstrfmt(dst, "%Us", pstrcount(value))
                      : pstrcat(dst, value);

    if (op == '#' || op == '%') {
        /* The default callback matches the glob for us. */
        pstrldrop(&rest, 1);
        pstrexpand_trim_t trim = { value, &rest, op == '%', 0 };
        if (pstrget(&rest, 0) == op) {
            pstrldrop(&rest, 1);
            trim.greedy = 1;
        }
        return pstrexpand_default_cb(dst, &trim, flags, PSTREXPAND_TRIM, NULL);
    }

    int empty = pstrlen(value) == 0;
    pstrldrop(&rest, 2); /* the word after ":-" */

    if (op == ':' && sub == '-')
        return pstrcat(dst, empty ? &rest : value);
    if (op == ':' && sub == '=') {
        /* Unlike the default callback, this one can assign. */
        int rc = empty ? assign(vars, &name, &rest) : PSTRING_OK;
        return rc ? rc : pstrcat(dst, lookup(vars, &name));
    }
    if (op == ':' && sub == '+')
        return empty ? PSTRING_OK : pstrcat(dst, &rest);
    return PSTRING_ENOSYS;
}

/* Called by pstrexpand_with for every expansion. dst and src depend on kind;
   see enum pstrexpand_hook in <pstring/wordexp.h>. */
static int expand_cb(void *dst, void *src, int flags, int kind, void *user) {
    variables *vars = user;

    if (kind == PSTREXPAND_NAMED) {
        const pstring_t *value = lookup(vars, src);
        if (value)
            return pstrcat(dst, value);
    } else if (kind == PSTREXPAND_BRACE) {
        return expand_brace(dst, src, flags, vars);
    } else if (kind == PSTREXPAND_ARITHMETIC) {
        long long result;
        int rc = pstreval(&result, src, arith_get, arith_set, vars);
        return rc ? rc : pstrfmt(dst, "%lld", result);
    }

    /* Everything else: the environment, ~, globs, and refusing commands. */
    return pstrexpand_default_cb(dst, src, flags, kind, NULL);
}

static void report(int rc) {
    const char *why = "error";

    switch (rc) {
    case PSTREXPAND_CMDSUB:
        why = "commands are not run";
        break;
    case PSTREXPAND_SYNTAX:
        why = "invalid arithmetic";
        break;
    case PSTRING_ERANGE:
        why = "division by zero";
        break;
    case PSTRING_EINVAL:
        why = "unclosed quote or operator such as |";
        break;
    case PSTRING_ENOSYS:
        why = "unknown ${...} operator";
        break;
    }
    /* To stdout, so that it stays next to the line. */
    pstrprintf("  error: %s (%d)\n", why, rc);
}

/* NAME=VALUE: a name of letters, digits and _, not starting with a digit,
   before the first "=". */
static int is_assignment(const pstring_t *line, pstring_t *name) {
    const char *eq = pstrchr(line, '=');

    if (!eq || eq == pstrbuf(line))
        return 0;
    pstrrange(name, line, NULL, eq);
    return pstrglob_match("[!0-9]*", name, 0) == PSTRING_TRUE
        && pstrspn(name, name_chars) == pstrlen(name);
}

static int run_line(variables *vars, const pstring_t *line) {
    pstrarray_t words = { 0 };
    pstring_t name, value = { 0 };
    int rc;

    if (is_assignment(line, &name)) {
        /* The value is expanded and its words are joined with spaces. */
        pstring_t source;
        pstrrange(&source, line, pstrend(&name) + 1, pstrend(line));
        rc = pstrexpand_with(&words, &source, 0, expand_cb, vars);
        if (!rc)
            rc = pstrjoinsep(&value, words.items, words.length, PSTR(" "))
                || assign(vars, &name, &value);
    } else {
        rc = pstrexpand_with(&words, line, 0, expand_cb, vars);
        for (size_t i = 0; !rc && i < words.length; i++)
            rc = pstrprintf(
                "[%P]%s", &words.items[i], i + 1 < words.length ? " " : "\n"
            );
    }

    pstrfree(&value);
    pstrarray_free(&words);
    return rc;
}

int main(int argc, char **argv) {
    variables vars = { { 0 }, { 0 } };
    pf_stream_t in;
    pstrreader_t reader;
    pstring_t line;
    int rc = argc > 1 ? pf_stream_fopen(&in, argv[1], "rb")
                      : pf_stream_from_file(&in, stdin, false);

    if (rc) {
        fprintf(stderr, "expand: cannot open %s\n", argv[1]);
        return 1;
    }

    rc = pstrreader_init(&reader, &in, 1 << 16, NULL);
    while (!rc && (rc = pstrreader_getline(&reader, &line)) == PSTRING_OK) {
        pstring_t trimmed = line;

        /* Slices can be stripped without changing the memory they show. */
        pstrstrip(&trimmed, " \t");
        if (pstrlen(&trimmed) == 0 || pstrget(&trimmed, 0) == '#')
            continue;

        pstrprintf("$ %P\n", &trimmed);
        /* Like a script, go on after a line that fails. */
        int err = run_line(&vars, &trimmed);
        if (err)
            report(err);
    }

    pstrreader_free(&reader);
    pf_stream_close(&in);
    pstrarray_free(&vars.values);
    pstrarray_free(&vars.names);
    return rc == PSTRING_ENOENT ? 0 : 1;
}
