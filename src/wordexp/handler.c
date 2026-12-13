/*  pstring - fully-featured string library for C

    Copyright 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include <pstring/core.h>
#include <pstring/eval.h>
#include <pstring/format.h>
#include <pstring/glob.h>
#include <pstring/search.h>
#include <pstring/transform.h>
#include <pstring/wordexp.h>

#include <stdint.h>
#include <stdio.h>

#include <cpolyfill/ctype.h>
#include <cpolyfill/fs.h>
#include <cpolyfill/process.h>

#include "../guard.h"
#include "../utf8.h"

static int default_expand_tilde(
    pstring_t *out, const pstring_t *username, int flags
) {
    (void)flags;

    /* pf_home_dir_of requires a NUL-terminated string. An empty name is
       the current user. */
    char name[256];
    const char *cname = pstrterms(username, name, sizeof(name));
    if (!cname)
        return PSTRING_ENOMEM;

    char path[4096];
    if (pf_home_dir_of(cname, path, sizeof(path)) < 0)
        return PSTRING_ENOENT;

    return pstrcats(out, path, 0);
}

static int default_expand_pid(pstring_t *out) {
    return pstrfmt(out, "%ld", (long)pf_getpid());
}

/** Runs `cmd` (already-expanded shell text) through the platform shell
    and appends its standard output to `out`, with the trailing run of
    newlines stripped -- matching POSIX command substitution, which
    always removes trailing newlines (but nothing else) from the
    captured output. */
static int default_expand_command(pstring_t *out, const pstring_t *cmd) {
    /* `cmd` is a slice into the word being expanded, which isn't
       null-terminated, so the shell gets an owned copy. */
    pstring_t owned = { 0 };
    if (pstrdup(&owned, cmd, NULL))
        return PSTRING_ENOMEM;

    FILE *pipe = pf_popen(pstrbuf(&owned), "r");
    pstrfree(&owned);

    if (!pipe)
        return PSTREXPAND_CMDSUB;

    char chunk[4096];
    size_t n;
    int rc = PSTRING_OK;

    while (!rc && (n = fread(chunk, 1, sizeof(chunk), pipe)) > 0)
        rc = pstrcats(out, chunk, n);

    pf_pclose(pipe);

    if (rc)
        return rc;

    /* strip only the trailing newlines, not trailing whitespace in
       general -- a command that prints "a \n" keeps the trailing space */
    size_t len = pstrlen(out);
    while (len > 0 && pstrget(out, len - 1) == '\n')
        len--;
    pstr__setlen(out, len);

    return PSTRING_OK;
}

/** Evaluates `expr` (the text between `$((` and `))`) via `pstreval`,
    resolving bare identifiers as shell/environment variables. Nested
    expansions ($VAR inside the arithmetic expression, which POSIX also
    allows) are intentionally not re-run here: `pstreval`'s own
    identifier resolution already covers the common case of referencing
    a variable by name, which is what shell arithmetic almost always
    does in practice. */
static int arith_get(long long *out, const pstring_t *name, void *user) {
    (void)user;
    pstring_t value;
    int rc = pstrenv(&value, name);
    if (rc == PSTRING_ENOENT) {
        *out = 0;
        return PSTRING_OK;
    }
    if (rc)
        return rc;

    pstrstrip(&value, NULL);
    if (pstrlen(&value) == 0) {
        *out = 0;
        return PSTRING_OK;
    }

    int64_t number;
    const char *chr = pstrbuf(&value);
    rc = pstr__read_int64(&number, &chr, pstrend(&value), 0);
    if ((rc && rc != PSTRING_ERANGE) || chr != pstrend(&value))
        return PSTREXPAND_BADVAL;

    *out = number;
    return PSTRING_OK;
}

static int default_expand_arithmetic(pstring_t *out, pstring_t *expr) {
    long long value;
    int rc = pstreval(&value, expr, arith_get, NULL, NULL);
    if (rc)
        return rc == PSTRING_EINVAL ? PSTREXPAND_SYNTAX : rc;
    return pstrfmt(out, "%lld", value);
}

/** The actual pattern-removal logic behind `${var#pattern}` and its
    three siblings, and the default implementation of the
    `PSTREXPAND_TRIM` hook. `pstrglob_match` is a whole-string matcher,
    so "does the pattern match a prefix/suffix of length n" is checked
    by matching it against just that slice of `value`; trying every
    length from empty up to the whole string (or the other way around
    for the greedy `##`/`%%` forms) finds the shortest/longest matching
    prefix or suffix directly, with no need for a dedicated
    prefix-of-a-glob matcher. If nothing matches at all -- including
    the empty slice, which is what makes `${var#*}` a no-op, since `*`
    matches zero characters too -- `value` is returned unchanged, same
    as a real shell. */
static int default_expand_trim(pstring_t *out, const pstrexpand_trim_t *req) {
    char patBuf[256];
    const char *pattern = pstrterms(req->pattern, patBuf, sizeof(patBuf));
    if (!pattern)
        return PSTRING_ENOMEM;

    const pstring_t *value = req->value;
    long len = (long)pstrlen(value);
    long best = -1;

    long start = req->greedy ? len : 0;
    long stop = req->greedy ? -1 : len + 1;
    long step = req->greedy ? -1 : 1;

    for (long n = start; n != stop; n += step) {
        /* don't split a UTF-8 character */
        long at = req->suffix ? len - n : n;
        if (at > 0 && at < len
            && ((unsigned char)pstrbuf(value)[at] & 0xC0) == 0x80)
            continue;

        pstring_t piece;
        if (req->suffix)
            pstrrange(&piece, value, pstrend(value) - n, pstrend(value));
        else
            pstrrange(&piece, value, pstrbuf(value), pstrbuf(value) + n);

        int rc = pstrglob_match(pattern, &piece, PSTRGLOB_PERIOD);
        if (rc < 0)
            return rc;
        if (rc == PSTRING_TRUE) {
            best = n;
            break;
        }
    }

    pstring_t remaining;
    if (best < 0) {
        remaining = *value;
    } else if (req->suffix) {
        pstrrange(&remaining, value, pstrbuf(value), pstrend(value) - best);
    } else {
        pstrrange(&remaining, value, pstrbuf(value) + best, pstrend(value));
    }

    return pstrcat(out, &remaining);
}

/** Implements the common POSIX `${...}` parameter-expansion operators:
    `${var}` (plain), `${var:-word}` (use default), `${var:=word}`
    (assign default -- accepted syntactically, but since pstring has no
    variable *store* to write back to, this behaves like `:-`),
    `${var:+word}` (use alternate value), `${var:?word}` (error if
    unset), `${#var}` (length in characters), and the pattern-removal family
    `${var#pattern}`/`${var##pattern}` (strip the shortest/longest
    matching prefix) and `${var%pattern}`/`${var%%pattern}` (strip the
    shortest/longest matching suffix). Nested `$`/backtick expansion
    inside `word`/`pattern` is deliberately not attempted. */
static int default_expand_brace(pstring_t *out, pstring_t *body, int flags) {
    int wantLength = pstrget(body, 0) == '#';
    if (wantLength)
        pstrldrop(body, 1);

    const char *nameEnd = pstrcpbrk(body, PF_CTYPE_ALNUM "_");
    pstring_t name;
    pstrrange(&name, NULL, pstrbuf(body), nameEnd ? nameEnd : pstrend(body));

    pstring_t value;
    int rc = pstrenv(&value, &name);
    int isSet = (rc == PSTRING_OK);

    if (wantLength) {
        if (!isSet) {
            if (flags & PSTREXPAND_UNDEF)
                return PSTREXPAND_BADVAL;
            return pstrcatc(out, '0');
        }

        /* characters, as `pstrglob_match` sees them in the patterns */
        size_t count = 0;
        for (const char *chr = pstrbuf(&value); chr < pstrend(&value); count++)
            chr += pstr__utf8_len(chr, pstrend(&value));
        return pstrfmt(out, "%zu", count);
    }

    if (!nameEnd || nameEnd == pstrend(body)) {
        /* bare ${var}, nothing following the name */
        if (isSet)
            return pstrcat(out, &value);
        return (flags & PSTREXPAND_UNDEF) ? PSTREXPAND_BADVAL : PSTRING_OK;
    }

    char op = *nameEnd;

    if (op == '#' || op == '%') {
        if (!isSet)
            return (flags & PSTREXPAND_UNDEF) ? PSTREXPAND_BADVAL : PSTRING_OK;

        pstring_t pattern;
        pstrrange(&pattern, NULL, nameEnd + 1, pstrend(body));

        int greedy = pstrget(&pattern, 0) == op;
        if (greedy)
            pstrldrop(&pattern, 1);

        pstrexpand_trim_t req = {
            .value = &value,
            .pattern = &pattern,
            .suffix = (op == '%'),
            .greedy = greedy,
        };
        return default_expand_trim(out, &req);
    }

    if (op != ':') {
        /* unrecognised ${var<op>...} */
        return PSTRING_ENOSYS;
    }

    pstring_t rest;
    pstrrange(&rest, NULL, nameEnd + 1, pstrend(body));
    char sub = pstrget(&rest, 0);
    pstrldrop(&rest, 1);

    switch (sub) {
    case '-': /* use default if unset or empty */
        if (isSet && pstrlen(&value) > 0)
            return pstrcat(out, &value);
        return pstrcat(out, &rest);
    case '=': /* assign default -- no variable store, so behaves as ':-' */
        if (isSet && pstrlen(&value) > 0)
            return pstrcat(out, &value);
        return pstrcat(out, &rest);
    case '+': /* use alternate value if set and non-empty */
        if (isSet && pstrlen(&value) > 0)
            return pstrcat(out, &rest);
        return PSTRING_OK;
    case '?': /* error with message if unset or empty */
        if (isSet && pstrlen(&value) > 0)
            return pstrcat(out, &value);
        return PSTREXPAND_BADVAL;
    default:
        return PSTRING_ENOSYS;
    }
}

static int default_expand_named(pstring_t *out, pstring_t *name, int flags) {
    pstring_t value;
    int rc = pstrenv(&value, name);

    if (rc == PSTRING_ENOENT)
        return (flags & PSTREXPAND_UNDEF) ? PSTREXPAND_BADVAL : PSTRING_OK;

    if (rc == PSTRING_OK)
        return pstrcat(out, &value);
    return rc;
}

static int default_expand_glob(pstrarray_t *result, pstring_t *pattern) {
    pstrarray_t matches = { 0 };
    int rc = pstrglob(&matches, pattern, 0, NULL);

    if (rc == PSTRING_ENOENT) {
        /* the word itself, without the escapes added for `pstrglob` */
        pstring_t word = { 0 };
        rc = PSTRING_OK;

        for (const char *p = pstrbuf(pattern); !rc && p < pstrend(pattern);
             p++) {
            if (*p == '\\' && p + 1 < pstrend(pattern))
                p++;
            rc = pstrcatc(&word, *p);
        }

        if (!rc)
            rc = pstrarray_add(result, &word);
        pstrfree(&word);
        return rc;
    }

    if (rc)
        return rc;

    for (size_t i = 0; i < matches.length; i++) {
        if (pstrarray_add(result, &matches.items[i])) {
            pstrarray_free(&matches);
            return PSTRING_ENOMEM;
        }
    }
    pstrarray_free(&matches);
    return PSTRING_OK;
}

static int default_cb(void *dst, void *src, int flags, int kind) {
    switch (kind) {
    case PSTREXPAND_NONE:
        return PSTRING_OK;
    case PSTREXPAND_NAMED:
        return default_expand_named(dst, src, flags);
    case PSTREXPAND_TILDE:
        return default_expand_tilde(dst, src, flags);
    case PSTREXPAND_STATUS:
        return pstrcatc(dst, '0');
    case PSTREXPAND_PID:
        return default_expand_pid(dst);
    case PSTREXPAND_IFS:
        return pstrenv(dst, PSTR("IFS"));
    case PSTREXPAND_BRACE:
        return default_expand_brace(dst, src, flags);
    case PSTREXPAND_CMD_PAREN:
    case PSTREXPAND_CMD_TICK:
        if (!(flags & PSTREXPAND_CMD))
            return PSTREXPAND_CMDSUB;
        return default_expand_command(dst, src);
    case PSTREXPAND_ARITHMETIC:
        return default_expand_arithmetic(dst, src);
    case PSTREXPAND_GLOB:
        return default_expand_glob(dst, src);
    case PSTREXPAND_TRIM:
        return default_expand_trim(dst, src);
    }

    return PSTRTHROW_EINVAL;
}

int pstrexpand_default_cb(
    void *dst, void *src, int flags, int kind, void *user
) {
    (void)user;

    /* the expansions free their temporaries if something they call throws */
    pstr__guard_t guard;
    pstr__guard_begin(&guard);

    int rc = default_cb(dst, src, flags, kind);
    return pstr__guard_return(&guard, rc);
}
