/*  pstring - fully-featured string library for C

    Guards: scopes in which exceptions don't jump.

    A throw jumps to the caller's try block, skipping the clean-up of every
    function in between. A function that holds resources (memory, a lock, a
    stream) while it calls something that may throw (another public function
    or a callback) runs that part in a guard. Throws in it only return their
    code, the function cleans up through its return paths, and the exception
    is thrown again at the end:

        pstr__guard_t guard;
        pstr__guard_begin(&guard);
        int rc = work(&tmp);
        pstrfree(&tmp);
        return pstr__guard_return(&guard, rc);

    Every guard must be ended on every path, in reverse order, as for
    `pf_exception_suspend`. Guards nest: only the outermost one throws to
    the caller, so a public function can guard its body and still be called
    from another one.

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#ifndef PSTRING_GUARD_H
#define PSTRING_GUARD_H

#include <pstring/core.h>

#include <cpolyfill/exception.h>

typedef pf_exception_suspend_t pstr__guard_t;

static inline void pstr__guard_begin(pstr__guard_t *guard) {
    pf_exception_suspend(pf_exception_thread_stack(), guard);
}

/** Ends `guard`, dropping what was thrown in it. For callers that report the
    error in their own way. */
static inline void pstr__guard_end(pstr__guard_t *guard) {
    pf_exception_resume(pf_exception_thread_stack(), guard);
}

/** Ends `guard` and returns `rc`. If `rc` is an error and the last exception
    thrown in the guard has its code, that exception is thrown again, with its
    message. An error that was never thrown is only returned. */
static inline int pstr__guard_return(pstr__guard_t *guard, int rc) {
    const pf_exception_t *e = pf_exception_resume(
        pf_exception_thread_stack(), guard
    );

    if (rc < 0 && e && e->code == rc)
        return pstrrethrow(e);
    return rc;
}

/** Like `pstr__guard_return`, but throws an error that was never thrown,
    from `func`. */
static inline int pstr__guard_throw(
    pstr__guard_t *guard, int rc, const char *func
) {
    const pf_exception_t *e = pf_exception_resume(
        pf_exception_thread_stack(), guard
    );

    if (rc >= 0)
        return rc;
    if (e && e->code == rc)
        return pstrrethrow(e);
    return pstrthrow(rc, func, NULL);
}

#define PSTR__GUARD_THROW(guard, rc) pstr__guard_throw((guard), (rc), __func__)

/** Ends `guard` and returns `ptr`. If it's `NULL`, the last exception thrown
    in the guard is thrown again. */
static inline void *pstr__guard_return_ptr(pstr__guard_t *guard, void *ptr) {
    const pf_exception_t *e = pf_exception_resume(
        pf_exception_thread_stack(), guard
    );

    if (!ptr && e)
        pstrrethrow(e);
    return ptr;
}

#endif
