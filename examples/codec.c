/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

/* Encodes or decodes a file or standard input with an encoding chosen by
   name, like base64(1) for every encoding pstring knows, plus a custom one.

       ./codec enc|dec ENCODING [FILE]
       printf 'Hello' | ./codec enc base64          # SGVsbG8=
       printf 'SGVsbG8=' | ./codec dec base64       # Hello
       printf 'a b&c' | ./codec enc url             # a%20b%26c
       printf 'it'"'"'s' | ./codec enc shell        # 'it'\''s'
       printf 'Hello' | ./codec enc rot13           # Uryyb

   Shows: reading a whole stream, pstrenc/pstrdec by name and
   pstrenc_register.
*/

#include <pstring/pstring.h>

#include <cpolyfill/io.h>

#include <stdio.h>
#include <string.h>

/* An encoder appends the result to dst. */
static int rot13(pstring_t *dst, const pstring_t *src) {
    int rc = pstrreserve(dst, pstrlen(src));

    for (size_t i = 0; !rc && i < pstrlen(src); i++) {
        char c = pstrget(src, i);

        if ((c >= 'a' && c <= 'm') || (c >= 'A' && c <= 'M'))
            c += 13;
        else if ((c >= 'n' && c <= 'z') || (c >= 'N' && c <= 'Z'))
            c -= 13;
        rc = pstrcatc(dst, c);
    }
    return rc;
}

/* Appends everything that is left in stream to out. */
static int read_stream(pstring_t *out, pf_stream_t *stream) {
    char block[4096];
    pf_ssize_t n;

    while ((n = pf_stream_read(stream, block, sizeof(block))) > 0)
        if (pstrcatb(out, block, (size_t)n))
            return PSTRING_ENOMEM;
    return n < 0 ? (int)n : PSTRING_OK;
}

int main(int argc, char **argv) {
    pstring_t input = { 0 };
    pstring_t output = { 0 };
    pf_stream_t in, out;
    int rc;

    if (argc < 3 || argc > 4
        || (strcmp(argv[1], "enc") && strcmp(argv[1], "dec"))) {
        fprintf(stderr, "usage: %s enc|dec ENCODING [FILE]\n", argv[0]);
        fprintf(
            stderr,
            "encodings: base32 base64 base64url base64url-nopad "
            "cstring hex html json shell url xml rot13\n"
        );
        return 2;
    }

    /* rot13 is its own inverse, so it decodes with the same function. */
    rc = pstrenc_register("rot13", rot13, rot13);

    /* A file can be read whole with pstrreadall. Standard input needs a
       stream, which works for files too. */
    if (!rc && argc == 4)
        rc = pstrreadall(&input, argv[3]);
    else if (!rc) {
        rc = pf_stream_from_file(&in, stdin, false);
        if (!rc) {
            rc = read_stream(&input, &in);
            pf_stream_close(&in);
        }
    }

    if (!rc)
        rc = argv[1][0] == 'e' ? pstrenc(&output, &input, argv[2])
                               : pstrdec(&output, &input, argv[2]);

    /* Binary output, so write it as it is, without formatting. */
    if (!rc)
        rc = pf_stream_from_file(&out, stdout, false);
    if (!rc) {
        rc = pf_stream_putp(&out, &output);
        pf_stream_close(&out);
    }

    if (rc == PSTRING_ENOSYS)
        fprintf(stderr, "codec: unknown encoding %s\n", argv[2]);
    else if (rc == PSTRING_EDECODE)
        fprintf(stderr, "codec: the input is not valid %s\n", argv[2]);
    else if (rc)
        fprintf(stderr, "codec: error %d\n", rc);

    pstrfree(&output);
    pstrfree(&input);
    return rc ? 1 : 0;
}
