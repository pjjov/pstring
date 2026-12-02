/*  pstring - fully-featured string library for C

    Minimal resizable array, private to the library. It comes from
    cpolyfill 1.x (pf_array.h), which version 2.0 no longer provides.

    The array counts bytes internally; the macros convert to and from items
    using the element type given to PSTR_ARRAY(TYPE). Memory comes from the
    array's allocator_t. Define PSTR_ARRAY_DEFAULT_ALLOCATOR before including
    this header to set the allocator PSTR_ARRAY_INIT and PSTR_ARRAY_MAKE use.

    SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#ifndef PSTRING_ARRAY_H
#define PSTRING_ARRAY_H

#include <allocator.h>
#include <cpolyfill/macro.h>
#include <cpolyfill/stdc.h>

#include <stddef.h>
#include <string.h>

#ifndef PSTR_ARRAY_DEFAULT_ALLOCATOR
    #define PSTR_ARRAY_DEFAULT_ALLOCATOR NULL
#endif

enum pstr__array_error {
    PSTR_ARRAY_OK = 0,
    PSTR_ARRAY_ENOMEM = -12,
    PSTR_ARRAY_EINVAL = -22,
};

struct pstr__array {
    size_t capacity;
    size_t length;
    void *items;
    allocator_t *alloc;
};

#define PSTR_ARRAY(TYPE)          \
    union {                       \
        struct pstr__array base;  \
        TYPE *type;               \
    }

#define PSTR__ARRAY_SIZE(array) sizeof(*(array)->type)
#define PSTR__ARRAY_TYPE(array) PF_TYPEOF((array)->type)
#define PSTR__ARRAY_BASE(array) (&(array)->base)

#define PSTR_ARRAY_INIT(array, capacity)                     \
    pstr__array_init(                                        \
        PSTR__ARRAY_BASE(array), (capacity) * PSTR__ARRAY_SIZE(array) \
    )
#define PSTR_ARRAY_WITH_ALLOCATOR(array, allocator)                \
    pstr__array_with_allocator(PSTR__ARRAY_BASE(array), (allocator))
#define PSTR_ARRAY_MAKE(array, items, length, capacity) \
    pstr__array_make(                                   \
        PSTR__ARRAY_BASE(array),                        \
        (items),                                        \
        (length) * PSTR__ARRAY_SIZE(array),             \
        (capacity) * PSTR__ARRAY_SIZE(array)            \
    )
#define PSTR_ARRAY_FREE(array) pstr__array_free(PSTR__ARRAY_BASE(array))
#define PSTR_ARRAY_LEN(array)                                          \
    (pstr__array_len(PSTR__ARRAY_BASE(array)) / PSTR__ARRAY_SIZE(array))
#define PSTR_ARRAY_CAP(array)                                          \
    (pstr__array_cap(PSTR__ARRAY_BASE(array)) / PSTR__ARRAY_SIZE(array))
#define PSTR_ARRAY_GET(array, index)                               \
    ((PSTR__ARRAY_TYPE(array))pstr__array_get(                     \
        PSTR__ARRAY_BASE(array), (index) * PSTR__ARRAY_SIZE(array) \
    ))
#define PSTR_ARRAY_SLOT(array, index)                              \
    ((PSTR__ARRAY_TYPE(array))pstr__array_slot(                    \
        PSTR__ARRAY_BASE(array), (index) * PSTR__ARRAY_SIZE(array) \
    ))
#define PSTR_ARRAY_PUSH(array, item, count)                                \
    pstr__array_push(                                                      \
        PSTR__ARRAY_BASE(array), (item), (count) * PSTR__ARRAY_SIZE(array) \
    )
#define PSTR_ARRAY_INCR(array, count)                              \
    ((PSTR__ARRAY_TYPE(array))pstr__array_incr(                    \
        PSTR__ARRAY_BASE(array), (count) * PSTR__ARRAY_SIZE(array) \
    ))
#define PSTR_ARRAY_DECR(array, count)                              \
    ((PSTR__ARRAY_TYPE(array))pstr__array_decr(                    \
        PSTR__ARRAY_BASE(array), (count) * PSTR__ARRAY_SIZE(array) \
    ))
#define PSTR_ARRAY_POP(array, out, count)                                 \
    pstr__array_pop(                                                      \
        PSTR__ARRAY_BASE(array), (out), (count) * PSTR__ARRAY_SIZE(array) \
    )
#define PSTR_ARRAY_RESERVE(array, count)                           \
    pstr__array_reserve(                                           \
        PSTR__ARRAY_BASE(array), (count) * PSTR__ARRAY_SIZE(array) \
    )
#define PSTR_ARRAY_RESIZE(array, capacity)                            \
    pstr__array_resize(                                               \
        PSTR__ARRAY_BASE(array), (capacity) * PSTR__ARRAY_SIZE(array) \
    )
#define PSTR_ARRAY_SETLEN(array, length)                            \
    pstr__array_setlen(                                             \
        PSTR__ARRAY_BASE(array), (length) * PSTR__ARRAY_SIZE(array) \
    )

#ifndef PSTR_ARRAY_GROW
    #define PSTR_ARRAY_GROW(old, req) (((old) + (req)) * 2)
#endif

static inline int pstr__array_init(struct pstr__array *a, size_t capacity) {
    if (!a || capacity == 0)
        return PSTR_ARRAY_EINVAL;

    a->alloc = PSTR_ARRAY_DEFAULT_ALLOCATOR;
    void *buf = allocate(a->alloc, capacity);
    if (!buf)
        return PSTR_ARRAY_ENOMEM;

    a->items = buf;
    a->length = 0;
    a->capacity = capacity;
    return PSTR_ARRAY_OK;
}

static inline int pstr__array_with_allocator(
    struct pstr__array *a, allocator_t *allocator
) {
    if (!a || !allocator)
        return PSTR_ARRAY_EINVAL;

    a->items = NULL;
    a->length = 0;
    a->capacity = 0;
    a->alloc = allocator;
    return PSTR_ARRAY_OK;
}

static inline int pstr__array_make(
    struct pstr__array *a, void *items, size_t length, size_t capacity
) {
    if (!a)
        return PSTR_ARRAY_EINVAL;

    a->items = items;
    a->length = length;
    a->capacity = capacity;
    a->alloc = PSTR_ARRAY_DEFAULT_ALLOCATOR;
    return PSTR_ARRAY_OK;
}

static inline void pstr__array_free(struct pstr__array *a) {
    if (a)
        deallocate(a->alloc, a->items, a->capacity);
}

static inline size_t pstr__array_len(struct pstr__array *a) {
    return a ? a->length : 0;
}

static inline size_t pstr__array_cap(struct pstr__array *a) {
    return a ? a->capacity : 0;
}

static inline void *pstr__array_get(struct pstr__array *a, size_t index) {
    if (!a || index >= a->length)
        return NULL;
    return PF_OFFSET(a->items, index);
}

static inline void *pstr__array_slot(struct pstr__array *a, size_t index) {
    if (!a || index >= a->capacity)
        return NULL;
    return PF_OFFSET(a->items, index);
}

static inline int pstr__array_setlen(struct pstr__array *a, size_t length) {
    if (!a || length > a->capacity)
        return PSTR_ARRAY_EINVAL;

    a->length = length;
    return PSTR_ARRAY_OK;
}

static inline int pstr__array_resize(struct pstr__array *a, size_t capacity) {
    if (!a || capacity == 0)
        return PSTR_ARRAY_EINVAL;

    void *buf = reallocate(a->alloc, a->items, a->capacity, capacity);
    if (!buf)
        return PSTR_ARRAY_ENOMEM;

    a->capacity = capacity;
    a->items = buf;
    if (a->length > capacity)
        a->length = capacity;
    return PSTR_ARRAY_OK;
}

static inline int pstr__array_reserve(struct pstr__array *a, size_t size) {
    if (!a || size == 0)
        return PSTR_ARRAY_EINVAL;

    if (a->length + size <= a->capacity)
        return PSTR_ARRAY_OK;

    return pstr__array_resize(a, PSTR_ARRAY_GROW(a->length, size));
}

static inline int pstr__array_push(
    struct pstr__array *a, const void *item, size_t size
) {
    if (!a || size == 0)
        return PSTR_ARRAY_EINVAL;
    if (pstr__array_reserve(a, size))
        return PSTR_ARRAY_ENOMEM;

    memcpy(PF_OFFSET(a->items, a->length), item, size);
    a->length += size;
    return PSTR_ARRAY_OK;
}

static inline int pstr__array_pop(
    struct pstr__array *a, void *out, size_t size
) {
    if (!a || size == 0 || a->length < size)
        return PSTR_ARRAY_EINVAL;

    a->length -= size;
    if (out)
        memcpy(out, PF_OFFSET(a->items, a->length), size);
    return PSTR_ARRAY_OK;
}

static inline void *pstr__array_incr(struct pstr__array *a, size_t size) {
    if (!a || size == 0 || pstr__array_reserve(a, size))
        return NULL;

    void *out = PF_OFFSET(a->items, a->length);
    a->length += size;
    return out;
}

static inline void *pstr__array_decr(struct pstr__array *a, size_t size) {
    if (!a || size == 0 || size > a->length)
        return NULL;

    a->length -= size;
    return PF_OFFSET(a->items, a->length);
}

#endif /* PSTRING_ARRAY_H */
