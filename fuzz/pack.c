/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

/* Unpacking must accept any data, return slices inside of it, and give values
   that pack into the same bytes. Formats may be anything as well. */

#include "fuzz.h"

#include <string.h>

/* Every string must be inside of `src`. */
static void check_slice(const pstring_t *src, const pstring_t *str) {
    CHECK(pstrbuf(str) >= pstrbuf(src) && pstrend(str) <= pstrend(src));
}

static void check_format(const pstring_t *input) {
    char fmt[64];
    size_t size;

    if (pstrlen(input) >= sizeof(fmt))
        return;
    if (pstrlen(input) > 0)
        memcpy(fmt, pstrbuf(input), pstrlen(input));
    fmt[pstrlen(input)] = '\0';

    pstring_t none = { 0 };
    if (pstrpacksize(&size, fmt) == PSTRING_OK && !strpbrk(fmt, "bBhHiIqQ?fds"))
        CHECK(
            pstrunpack(&none, NULL, fmt)
            == (size > 0 ? PSTRING_ENODATA : PSTRING_OK)
        );
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    pstring_t src = fuzz_input(data, size);
    check_format(&src);

    for (int big = 0; big < 2; big++) {
        const char *fmt = big ? ">BhB/s3H5sIqH/sdI/s2iQ/s"
                              : "<BhB/s3H5sIqH/sdI/s2iQ/s";
        uint8_t B;
        int16_t h;
        uint16_t H[3];
        uint32_t I;
        int64_t q;
        double d;
        int32_t i[2];
        pstring_t s[5];
        size_t length;

        int rc = pstrunpack(
            &src,
            &length,
            fmt,
            &B,
            &h,
            &s[0],
            H,
            &s[1],
            &I,
            &q,
            &s[2],
            &d,
            &s[3],
            i,
            &s[4]
        );
        if (rc) {
            CHECK(rc == PSTRING_ENODATA);
            continue;
        }

        CHECK(length <= size);
        for (int n = 0; n < 5; n++)
            check_slice(&src, &s[n]);

        pstring_t out = { 0 };
        CHECK(
            0
            == pstrpack(
                &out,
                fmt,
                B,
                h,
                &s[0],
                H,
                &s[1],
                I,
                q,
                &s[2],
                d,
                &s[3],
                i,
                &s[4]
            )
        );
        CHECK(pstrequalb(&out, (const char *)data, length));
        pstrfree(&out);
    }
    return 0;
}
