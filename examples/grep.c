/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

/* Prints the lines that match a pattern, like grep(1). The library has no
   regex engine of its own: this program plugs in the POSIX one from the C
   library, through a header-only adapter.

       ./grep [-F] [--color] PATTERN [FILE...]
       ./grep '/^#include/' examples/hello.c examples/grep.c
       ./grep --color '/[0-9]+/' examples/data/languages.txt
       ./grep '/pstr(cat|cpy)/i' examples/hello.c
       ./grep -F 'a.b' notes.txt      # -F: the pattern is plain text

   A pattern is written as /BODY/FLAGS, where the flags of the POSIX engine
   are i (ignore case), n (newline-sensitive) and b (basic syntax).

   Shows: registering an engine, compiling a pattern with error reporting,
   quoting literal text, and replacing matches with a callback.
*/

#include <pstring/pattern.h>
#include <pstring/pattern/posix.h>
#include <pstring/pstring.h>

#include <cpolyfill/io.h>

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

typedef struct options {
    bool color;
    bool names; /* prefix lines with the file name */
} options;

/* Appends one highlighted match to out. groups->items[0] is the whole match,
   a slice of the line. */
static int highlight(
    pstring_t *out, const pstrarray_t *groups, size_t index, void *user
) {
    (void)index;
    (void)user;
    return pstrfmt(out, "\033[1;31m%P\033[0m", &groups->items[0]);
}

static int grep_stream(
    const pstrexpr_t *expr,
    pf_stream_t *stream,
    const char *name,
    const options *opts,
    size_t *found
) {
    pstrreader_t reader;
    pstring_t line;
    pstring_t colored = { 0 };
    size_t number = 0;
    int rc = pstrreader_init(&reader, stream, 1 << 20, NULL);

    while (!rc && (rc = pstrreader_getline(&reader, &line)) == PSTRING_OK) {
        number++;

        int match = pstrexpr_match(expr, &line, NULL);
        if (match < 0) {
            rc = match;
            break;
        }
        if (match != PSTRING_TRUE)
            continue;
        (*found)++;

        const pstring_t *shown = &line;
        if (opts->color) {
            /* Replacing needs an owned string, and the line is a slice of
               the reader's buffer. Reusing one string avoids allocating for
               every line. */
            pstrclear(&colored);
            rc = pstrcat(&colored, &line);
            if (!rc) {
                int n = pstrexpr_repl_with(expr, highlight, NULL, &colored, 0);
                rc = n < 0 ? n : PSTRING_OK;
            }
            shown = &colored;
        }

        if (!rc && opts->names)
            rc = pstrprintf("%s:%Us:", name, number);
        if (!rc)
            rc = pstrprintf("%P\n", shown);
    }

    pstrfree(&colored);
    pstrreader_free(&reader);
    return rc == PSTRING_ENOENT ? PSTRING_OK : rc;
}

static int grep_path(
    const pstrexpr_t *expr, const char *path, const options *opts, size_t *found
) {
    pf_stream_t stream;
    int rc = pf_stream_fopen(&stream, path, "rb");

    if (rc) {
        fprintf(stderr, "grep: cannot open %s\n", path);
        return rc;
    }
    rc = grep_stream(expr, &stream, path, opts, found);
    pf_stream_close(&stream);
    return rc;
}

/* Compiles the pattern, or prints where it is wrong:

       grep: unmatched ( or \(
         /a(b/
            ^
*/
static int compile(pstrexpr_t **expr, const char *text, bool fixed) {
    pstring_t pattern = { 0 };
    pstrexpr_error_t error;
    int rc;

    /* pstrexpr_quote makes a pattern that matches the text literally, with a
       delimiter that doesn't occur in it. */
    if (fixed) {
        /* PSTR only works on literals and arrays: wrap pointers. */
        pstring_t literal;
        rc = pstrwrap(&literal, (char *)text, 0, 0)
            || pstrexpr_quote(&pattern, "re", &literal, NULL);
    } else
        rc = pstrcats(&pattern, text, 0);

    /* Owned strings are NUL-terminated, so pstrbuf is a C string here. */
    if (!rc) {
        rc = pstrexpr_compile_error(expr, pstrbuf(&pattern), NULL, &error);
        if (rc) {
            fprintf(
                stderr,
                "grep: %s\n",
                error.message[0] ? error.message : "invalid pattern"
            );
            if (error.offset != PSTREXPR_NOSPAN)
                fprintf(
                    stderr,
                    "  %s\n  %*s^\n",
                    pstrbuf(&pattern),
                    (int)error.offset,
                    ""
                );
        }
    }

    pstrfree(&pattern);
    return rc;
}

int main(int argc, char **argv) {
    options opts = { 0 };
    pstrexpr_t *expr = NULL;
    bool fixed = false;
    size_t found = 0;
    int arg = 1;
    int rc;

    for (; arg < argc && argv[arg][0] == '-'; arg++) {
        if (strcmp(argv[arg], "-F") == 0)
            fixed = true;
        else if (strcmp(argv[arg], "--color") == 0)
            opts.color = true;
        else
            break;
    }
    if (arg >= argc) {
        fprintf(
            stderr, "usage: %s [-F] [--color] PATTERN [FILE...]\n", argv[0]
        );
        return 2;
    }

    /* Registers "posix", and "re" for the patterns without a prefix. */
    rc = pstrexpr_register_posix(NULL);
    if (!rc)
        rc = compile(&expr, argv[arg++], fixed);

    opts.names = argc - arg > 1;
    if (!rc && arg == argc) {
        pf_stream_t in;
        rc = pf_stream_from_file(&in, stdin, false);
        if (!rc) {
            rc = grep_stream(expr, &in, "-", &opts, &found);
            pf_stream_close(&in);
        }
    }
    for (; !rc && arg < argc; arg++)
        rc = grep_path(expr, argv[arg], &opts, &found);

    pstrexpr_free(expr);
    if (rc)
        return 2;
    return found > 0 ? 0 : 1; /* like grep: 1 when nothing matched */
}
