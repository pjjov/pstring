/*  pstring - fully-featured string library for C

    Stream helpers private to the library.

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#ifndef PSTRING_STREAM_H
#define PSTRING_STREAM_H

#include <cpolyfill/attribute.h>
#include <cpolyfill/io.h>

#include <stdarg.h>

/** pf_stream_printf returning 0 or a negative error code, instead of the
    number of bytes written. */
PF_PRINTF(2, 3)
static inline int pstr__stream_printf(pf_stream_t *s, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int rc = pf_stream_vprintf(s, fmt, args);
    va_end(args);
    return rc < 0 ? rc : 0;
}

#endif /* PSTRING_STREAM_H */
