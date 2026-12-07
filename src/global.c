/*  pstring - fully-featured string library for C

    Copyright 2025-2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include <pstring/core.h>

#include <cpolyfill/exception.h>

/* Exceptions are thrown on the calling thread's cpolyfill exception stack,
   shared with other libraries, as module PSTRING_EXCEPTION. Without a
   matching PF_TRY block, a throw only returns its code. */

int pstrversion(void) { return PSTRING_VERSION_NUMBER; }

int pstrthrow(int code, const char *func, const char *msg) {
    return pf_throw_at(
        pf_exception_thread_stack(), PSTRING_EXCEPTION, code, NULL, 0, func, msg
    );
}

int pstrthrowf(int code, const char *func, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int rc = pstrvthrowf(code, func, fmt, args);
    va_end(args);

    return rc;
}

int pstrvthrowf(int code, const char *func, const char *fmt, va_list args) {
    return pf_vthrowf_at(
        pf_exception_thread_stack(),
        PSTRING_EXCEPTION,
        code,
        NULL,
        0,
        func,
        fmt,
        args
    );
}

int pstrrethrow(const pf_exception_t *e) {
    return pf_rethrow(pf_exception_thread_stack(), e);
}
