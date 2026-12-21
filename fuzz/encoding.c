/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

/* Decoders must accept any input, and decoding must undo encoding. */

#include "fuzz.h"

static const char *const names[] = {
    "base32",  "base64", "base64url", "base64url-nopad",
    "cstring", "hex",    "html",      "json",
    "shell",   "url",    "xml",
};

static void fuzz_utf(const pstring_t *src, int endian) {
    uint32_t codes[64];
    pstring_t out = { 0 };

    size_t length = 64;
    if (pstrdec_utf8(codes, &length, src) == PSTRING_OK) {
        CHECK(length <= 64);
        CHECK(0 == pstrenc_utf8(&out, codes, length));
    }

    length = 64;
    if (pstrdec_utf16(codes, &length, src, endian) == PSTRING_OK) {
        CHECK(length <= 64);
        CHECK(0 == pstrenc_utf16(&out, codes, length, endian));
    }

    pstrfree(&out);
}

/* the strict decoder accepts exactly what the encoder writes */
static void fuzz_base64_strict(const pstring_t *src) {
    pstring_t decoded = { 0 }, encoded = { 0 };

    if (pstrdec_base64_strict(&decoded, src) == PSTRING_OK) {
        CHECK(0 == pstrenc_base64(&encoded, &decoded));
        CHECK(pstrequal(&encoded, src));
    }

    pstrfree(&decoded);
    pstrfree(&encoded);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size == 0)
        return 0;

    const char *name = names[data[0] % (sizeof(names) / sizeof(names[0]))];
    pstring_t src = fuzz_input(data + 1, size - 1);
    pstring_t encoded = { 0 }, decoded = { 0 };

    /* a failure must not change the string, or overwrite its terminator */
    if (pstrdec(&decoded, &src, name) != PSTRING_OK) {
        CHECK(pstrlen(&decoded) == 0);
        CHECK(*pstrbuf(&decoded) == '\0');
    }
    pstrclear(&decoded);

    int rc = pstrenc(&encoded, &src, name);
    CHECK(rc == PSTRING_OK || rc == PSTRING_EENCODE);

    if (rc == PSTRING_OK) {
        CHECK(0 == pstrdec(&decoded, &encoded, name));
        CHECK(pstrequal(&decoded, &src));
    }

    fuzz_utf(&src, data[0] & 1);
    fuzz_base64_strict(&src);
    pstrfree(&encoded);
    pstrfree(&decoded);
    return 0;
}
