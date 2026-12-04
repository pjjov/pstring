/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#ifndef PSTRING_SRC_FORMAT_BACKEND_H
#define PSTRING_SRC_FORMAT_BACKEND_H

/* Private: the built-in formats and the bridge between `pstrobj_t` trees
   and formats. None of these throw. */

#include <pstring/serde.h>

extern const pserde_format_t pserde__json;
extern const pserde_format_t pserde__xml;

/* Loads a whole document of `format` into a new tree. On failure returns
   NULL and sets `*rc`: EOBJECT (invalid or too deep), ENOMEM or EIO. */
pstrobj_t *pserde__load_tree(
    const pserde_format_t *format,
    pf_stream_t *stream,
    allocator_t *allocator,
    int *rc
);

/* Saves the tree `obj` in `format`.
   Errors: EINVAL (a pointer value), EDOM, ERANGE (too deep), EIO, ENOMEM. */
int pserde__save_tree(
    const pstrobj_t *obj,
    const pserde_format_t *format,
    pf_stream_t *stream,
    int indent
);

/* pserde_save without throwing, for `%J`. */
int pserde__save(
    const char *format, pf_stream_t *stream, pserde_fn fn, const void *value
);

#endif
