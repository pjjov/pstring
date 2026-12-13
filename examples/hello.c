/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

/* A tour of the string model: owned strings, slices, formatting, encodings
   and the two ways of handling errors.

       ./hello
*/

#include <pstring/pstring.h>

#include <cpolyfill/exception.h>

#include <stdio.h>

/* Every call that can allocate returns 0 or a negative error code, so the
   calls can be chained with `||`: the first error stops the chain, and the
   result is 1 instead of the code. */
static int build_greeting(pstring_t *out, const char *name) {
    return pstrcats(out, "Hi, ", 0) || pstrcats(out, name, 0)
        || pstrcatc(out, '!')
        || pstrrepl(out, PSTR("Hi"), PSTR("Hello"), 0); /* 0: replace all */
}

static int owned_strings(void) {
    /* A zeroed pstring_t is an empty owned string. Owned strings grow as
       needed and must be freed with pstrfree. */
    pstring_t greeting = { 0 };
    pstring_t encoded = { 0 };
    int rc = build_greeting(&greeting, "world");

    /* Encoders append to their output. */
    if (!rc)
        rc = pstrenc_base64(&encoded, &greeting);

    /* %P prints a pstring_t *, %Us a size_t. */
    if (!rc)
        rc = pstrprintf(
            "%P (%Us bytes)\nbase64: %P\n",
            &greeting,
            pstrlen(&greeting),
            &encoded
        );

    /* %!name encodes the next conversion. */
    if (!rc)
        rc = pstrprintf("html: %!html%s\n", "<b>Tom & Jerry</b>");

    pstrfree(&encoded);
    pstrfree(&greeting);
    return rc;
}

static int slices(void) {
    /* A slice points into memory it doesn't own, so it is never freed. PSTR
       wraps a string literal, pstrwrap a char pointer. */
    const pstring_t *path = PSTR("/usr/local/share/doc/pstring/README.md");
    pstring_t part = { 0 };
    pstring_t file = { 0 };
    int count = 0;

    /* pstrsplits returns each part as a slice of path. */
    while (pstrsplits(&part, path, "/", 0) == PSTRING_OK)
        if (pstrlen(&part) > 0)
            count++;

    /* pstrrchr returns a pointer, as strrchr does. The slice from there to
       the end is the file name. */
    const char *slash = pstrrchr(path, '/');
    int rc = pstrrange(&file, path, slash + 1, pstrend(path));

    if (!rc)
        rc = pstrprintf(
            "%P has %d parts, the file is %P\n", path, count, &file
        );

    /* A slice is not NUL-terminated. pstrterms copies it to a buffer when it
       has to, and returns the C string to use. */
    char buffer[32];
    const char *cstr = pstrterms(&file, buffer, sizeof(buffer));

    if (!rc && cstr)
        printf("as a C string: %s\n", cstr);
    return rc;
}

static void exceptions(void) {
    pstring_t text = { 0 };

    /* Inside a PF_TRY block, pstring errors jump to PF_CATCH instead of being
       returned. Never leave the block with return, break or goto. */
    PF_TRY(pf_exception_thread_stack(), PSTRING_EXCEPTION, 0) {
        pstrcats(&text, "a", 0);
        pstrdec_base64(&text, PSTR("not base64!"));
        printf("never printed\n");
    }
    PF_CATCH(e) {
        /* code is the error that the function would have returned. */
        printf(
            "caught error %d in %s%s%s\n",
            e->code,
            e->func,
            e->msg ? ": " : "",
            e->msg ? e->msg : ""
        );
    }
    PF_TRY_END;

    pstrfree(&text);
}

int main(void) {
    int rc = owned_strings() || slices();

    exceptions();

    if (rc)
        fprintf(stderr, "hello: error %d\n", rc);
    return rc ? 1 : 0;
}
