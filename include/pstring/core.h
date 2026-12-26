/*  pstring - fully-featured string library for C

    Copyright 2025-2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#ifndef PSTRING_CORE_H
#define PSTRING_CORE_H

/** Module: Core functions for interacting with pstrings

    The `pstring_t` structure describes strings using 4 variables:
    - string's character buffer (`pstrbuf`),
    - the number of bytes inside the buffer (`pstrlen`),
    - buffer's size/capacity (`pstrcap`),
    - allocator which owns the buffer's memory (`pstrallocator`).

    Strings initialized with `{0}` or created using `pstrnew`, `pstralloc`,
    `pstrdup` and others, own their buffers and can be resized and expanded,
    but require calling `pstrfree` to free memory resources.

    Strings can also be initialized as slices using `pstrwrap`, `pstrslice` and
    `pstrrange`. Since slices represent chunks of other strings, they don't
    need to be freed, but their buffer needs to be valid during their usage.

    Shorter strings can be stored directly in the `pstring_t` using SSO,
    provided they have been allocated using the default allocator. This mechanism
    is not noticable most of the time, but can cause obscure bugs if misused.

    Strings are expected to hold UTF-8, but lengths and indices always count
    bytes, so they take constant time. An index can point inside of a UTF-8
    character, so functions that take one, such as `pstrslice`, `pstrcut`,
    `pstrinsert` and `pstrremove`, can split it. Indices returned by other
    functions are never inside of a character. To move between characters,
    see `pstrnextcode`, `pstrprevcode` and `pstrtruncate`.

    Functions whose name ends in `c`, such as `pstrcatc`, take a single byte.
    Sets of characters (`pstrpbrk`, `pstrstrip`), `pstrdistance` and the
    `unicode` and `casing` modules work with whole UTF-8 characters, and say
    so.
*/

#ifndef PSTR_INLINE
    #define PSTR_INLINE static inline
#endif

#ifndef PSTR_API
    #define PSTR_API
#endif

#ifndef PSTR_NORETURN
    #define PSTR_NORETURN
#endif

#include <stdarg.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Version of the headers. `PSTRING_VERSION_NUMBER` can be used to compare
    versions: it's `20103` for version 2.1.3.
*/
#define PSTRING_VERSION_MAJOR 2
#define PSTRING_VERSION_MINOR 2
#define PSTRING_VERSION_PATCH 1
#define PSTRING_VERSION_NUMBER                                   \
    (PSTRING_VERSION_MAJOR * 10000 + PSTRING_VERSION_MINOR * 100 \
     + PSTRING_VERSION_PATCH)

/** Returns the version of the library that is used by the program, in the same
    format as `PSTRING_VERSION_NUMBER`. With a shared library, it can be newer
    than the headers.
*/
PSTR_API int pstrversion(void);

/* Forward declarations */
typedef struct allocator_t allocator_t;
typedef struct pf_exception_t pf_exception_t;

/* Changes the layout of `pstring_t`, so it has to be the same in the library and
   its users. Don't define it by hand, use the `sso_extend` build option. */
#ifndef PSTRING_SSO_EXTEND
    #define PSTRING_SSO_EXTEND 0
#endif

#define PSTRING_SSO_SIZE (sizeof(struct pstring_base) + PSTRING_SSO_EXTEND - 2)
#define PSTRING_BLEND(x, y, mask) ((x) ^ (((x) ^ (y)) & (mask)))

/* Declared separately, since C++ doesn't allow it inside of the union. */
struct pstring_base {
    size_t length;
    size_t capacity;
    allocator_t *allocator;
};

struct pstring_sso {
    char buffer[PSTRING_SSO_SIZE + 1];
    unsigned char length;
};

typedef struct pstring_t {
    char *buffer;
    union {
        struct pstring_base base;
        struct pstring_sso sso;
    };
} pstring_t;

typedef struct pstrarray_t {
    size_t capacity;
    size_t length;
    pstring_t *items;
    allocator_t *allocator;
} pstrarray_t;

enum pstring_bool {
    PSTRING_TRUE = 1,
    PSTRING_FALSE = 0,
};

#define PSTRING_EXCEPTION (('P' << 8) | 'S')

/** Error codes are negated versions of POSIX ones. */
enum pstring_error {
    PSTRING_OK = 0,
    PSTRING_ENOENT = -2,
    PSTRING_EINTR = -4,
    PSTRING_EIO = -5,
    PSTRING_ENOMEM = -12,
    PSTRING_EEXIST = -17,
    PSTRING_EINVAL = -22,
    PSTRING_EDOM = -33,
    PSTRING_ERANGE = -34,
    PSTRING_ENOSYS = -38,
    PSTRING_ENODATA = -61,
    PSTRING_EENCODE = -192,
    PSTRING_EDECODE = -193,
    PSTRING_EOBJECT = -194,
};

/** These macros emit an exception with the given error code and message.

    Exceptions are thrown with cpolyfill's `<cpolyfill/exception.h>`, as
    module `PSTRING_EXCEPTION`, on the calling thread's stack returned by
    `pf_exception_thread_stack()`. Without a try block, a throw only returns
    its error code. To catch them:

    ```c
        PF_TRY(pf_exception_thread_stack(), PSTRING_EXCEPTION, 0) {
            ...
        } PF_CATCH(e) {
            fprintf(stderr, "%s: %s\n", e->func, e->msg);
        } PF_TRY_END;
    ```

    A function that holds memory, a lock or a stream doesn't let the
    exceptions of the functions and callbacks it calls jump past it: they
    return their code, the function cleans up, and then it throws the same
    exception, with its message and module. This also holds for exceptions of
    other libraries thrown on the same stack, so a callback that throws has to
    return the code that the throw returned.
*/
#define PSTRTHROW(code, msg) pstrthrow((code), __func__, (msg))
#define PSTRTHROWF(code, fmt, ...)                   \
    pstrthrowf((code), __func__, (fmt), __VA_ARGS__)
#define PSTRVTHROWF(code, fmt, args)             \
    pstrvthrowf((code), __func__, (fmt), (args))
#define PSTRTHROW_NULL(code) (PSTRTHROW(code, NULL), NULL)
#define PSTRTHROW_ENOENT PSTRTHROW(PSTRING_ENOENT, NULL)
#define PSTRTHROW_EINTR PSTRTHROW(PSTRING_EINTR, NULL)
#define PSTRTHROW_EIO PSTRTHROW(PSTRING_EIO, NULL)
#define PSTRTHROW_ENOMEM PSTRTHROW(PSTRING_ENOMEM, NULL)
#define PSTRTHROW_EEXIST PSTRTHROW(PSTRING_EEXIST, NULL)
#define PSTRTHROW_EINVAL PSTRTHROW(PSTRING_EINVAL, NULL)
#define PSTRTHROW_EDOM PSTRTHROW(PSTRING_EDOM, NULL)
#define PSTRTHROW_ERANGE PSTRTHROW(PSTRING_ERANGE, NULL)
#define PSTRTHROW_ENOSYS PSTRTHROW(PSTRING_ENOSYS, NULL)
#define PSTRTHROW_ENODATA PSTRTHROW(PSTRING_ENODATA, NULL)
#define PSTRTHROW_EENCODE PSTRTHROW(PSTRING_EENCODE, NULL)
#define PSTRTHROW_EDECODE PSTRTHROW(PSTRING_EDECODE, NULL)
#define PSTRTHROW_EOBJECT PSTRTHROW(PSTRING_EOBJECT, NULL)

/** Emits an exception with given message. */
PSTR_NORETURN PSTR_API int pstrthrow(
    int code, const char *func, const char *msg
);

/** Emits an exception with given formatting. */
PSTR_NORETURN PSTR_API int pstrthrowf(
    int code, const char *func, const char *fmt, ...
);

/** Emits an exception with given formatting. */
PSTR_NORETURN PSTR_API int pstrvthrowf(
    int code, const char *func, const char *fmt, va_list args
);

/** Emits the exception `e` for the next catcher. */
PSTR_NORETURN PSTR_API int pstrrethrow(const pf_exception_t *e);

/** Chooses the SIMD code for the CPU. With GCC and Clang on x86 this
    happens when the library is loaded, so there's no need to call it;
    elsewhere the compiler flags decide and it does nothing.
*/
PSTR_API void pstrdetect(void);

/** Returns the character buffer of `str`. If `str` is resized after calling
    this function, the returned pointer should be considered invalid.
*/
PSTR_INLINE char *pstrbuf(const pstring_t *str) {
#ifndef PSTRING_SKIP_NULL_CHECKS
    if (!str)
        return NULL;
#endif
    return str->buffer ? str->buffer : (char *)str->sso.buffer;
}

/** Returns the length, number of bytes, of `str`. */
PSTR_INLINE size_t pstrlen(const pstring_t *str) {
#ifndef PSTRING_SKIP_NULL_CHECKS
    if (!str)
        return 0;
#endif
    size_t mask = (str->buffer == NULL) - 1;
    return PSTRING_BLEND(str->sso.length, str->base.length, mask);
}

/** Returns the number of bytes allocated by `str`. */
PSTR_INLINE size_t pstrcap(const pstring_t *str) {
#ifndef PSTRING_SKIP_NULL_CHECKS
    if (!str)
        return 0;
#endif
    size_t mask = (str->buffer == NULL) - 1;
    return PSTRING_BLEND(PSTRING_SSO_SIZE, str->base.capacity, mask);
}

/** Returns the allocator used by `str` or `NULL` if it's a slice. */
PSTR_INLINE allocator_t *pstrallocator(const pstring_t *str) {
    return str && str->buffer ? str->base.allocator : NULL;
}

/** Checks if `str` is stored on the stack. */
PSTR_INLINE int pstrsso(const pstring_t *str) {
    return str && str->buffer == NULL;
}

/** Checks if `str` can be resized (not a slice). */
PSTR_INLINE int pstrowned(const pstring_t *str) {
    return pstrsso(str) || pstrallocator(str) != NULL;
}

/** Returns the address pointing to the end of the character buffer,
    which, if `str` is owned, points to a `\0` character.
*/
PSTR_INLINE char *pstrend(const pstring_t *str) {
    return &pstrbuf(str)[pstrlen(str)];
}

/** Returns the byte at index `i` or `'\0'` if out of bounds */
PSTR_INLINE char pstrget(const pstring_t *str, size_t i) {
    return (i < pstrlen(str)) ? pstrbuf(str)[i] : '\0';
}

/** Returns the pointer to the slot `i` or `NULL` if out of bounds */
PSTR_INLINE char *pstrslot(const pstring_t *str, size_t i) {
    return (i < pstrcap(str)) ? &pstrbuf(str)[i] : NULL;
}

/** Initializes `out` by copying the contents of `str`.
    If `len` is `0` and `str` is not empty, `strlen` is called. In the `pstrnewb`
    variant, it means that `str` is empty, so it can also be `NULL`.
    If `alloc` is `NULL`, the standard allocator is used.
    Errors: EINVAL, ENOMEM.
*/
PSTR_API int pstrnew(
    pstring_t *out, const char *str, size_t len, allocator_t *alloc
);
PSTR_API int pstrnewb(
    pstring_t *out, const char *str, size_t len, allocator_t *alloc
);

/** Copies the contents of `str` into `out`, like `pstrnew`.
    You can use this function to turn slices into owned pstrings.
    Errors: EINVAL, ENOMEM.
*/
PSTR_API int pstrdup(
    pstring_t *out, const pstring_t *str, allocator_t *allocator
);

/** Initializes `out` and reserves `capacity` bytes.
    Errors: EINVAL, ENOMEM.
*/
PSTR_API int pstralloc(pstring_t *out, size_t capacity, allocator_t *alloc);

/** Frees all resources used by `str`, if it is owned. */
PSTR_API void pstrfree(pstring_t *str);

/** Frees all strings in `array`, if they are owned, and the array itself. */
PSTR_API void pstrarray_free(pstrarray_t *array);

/** Makes room for `count` more strings in `array`.

    An array initialized with `{ 0 }` is allocated when needed, using its
    `allocator` or the standard one if it's `NULL`. If `items` points to a
    buffer provided by the user, with no `allocator`, the array can't grow and
    `ERANGE` is returned if it's too small.

    Errors: EINVAL, ENOMEM, ERANGE.
*/
PSTR_API int pstrarray_reserve(pstrarray_t *array, size_t count);

/** Adds `str` to the end of `array` without copying its contents. The array
    becomes the owner of an owned string, which shouldn't be used or freed
    afterwards. A slice is added as a slice. On error, nothing changes.
    Errors: EINVAL, ENOMEM, ERANGE.
*/
PSTR_API int pstrarray_push(pstrarray_t *array, const pstring_t *str);

/** Adds an owned copy of `str` to the end of `array`.
    Errors: EINVAL, ENOMEM, ERANGE.
*/
PSTR_API int pstrarray_add(pstrarray_t *array, const pstring_t *str);
PSTR_API int pstrarray_adds(pstrarray_t *array, const char *str, size_t length);

/** Inserts `str` at `index` in `array`, moving the strings after it up. Like
    `pstrarray_push`, it doesn't copy the contents of `str`. `index` can be the
    length of the array. On error, nothing changes.

    ```c
    size_t index;
    if (pstrarray_bsearch(&names, &name, NULL, &index) == PSTRING_FALSE)
        pstrarray_insert(&names, index, &name);
    ```
    Errors: EINVAL (also if `index` is past the end), ENOMEM, ERANGE.
*/
PSTR_API int pstrarray_insert(
    pstrarray_t *array, size_t index, const pstring_t *str
);

/** Removes `count` strings from `array`, starting at `index`, and moves the
    strings after them down. The removed strings are freed if they are owned.
    On error, nothing changes.
    Errors: EINVAL (also if the strings are past the end).
*/
PSTR_API int pstrarray_remove(pstrarray_t *array, size_t index, size_t count);

/** Removes the last string of `array` and moves it to `out`, which becomes
    its owner. If `out` is `NULL`, the string is freed instead. `ENOENT` is
    returned, without throwing, if the array is empty.

    ```c
    pstring_t str;
    while (pstrarray_pop(&stack, &str) == PSTRING_OK) {
        ...
        pstrfree(&str);
    }
    ```
    Errors: EINVAL, ENOENT.
*/
PSTR_API int pstrarray_pop(pstrarray_t *array, pstring_t *out);

/** Adds the parts of `src` separated by `sep` to the end of `array`. They are
    slices of `src`, which has to outlive them. Empty parts are included, like
    in `pstrsplit`. On error, nothing is added.

    ```c
    pstrarray_t fields = { 0 };
    pstrarray_split(&fields, &line, PSTR(","));
    ```
    Errors: EINVAL (also if `sep` is empty), ENOMEM, ERANGE.
*/
PSTR_API int pstrarray_split(
    pstrarray_t *array, const pstring_t *src, const pstring_t *sep
);

/** Returns the first string in `array` that is equal to `str`, or `NULL`. */
PSTR_API pstring_t *pstrarray_find(
    const pstrarray_t *array, const pstring_t *str
);

/** Compares two strings, like `pstrcmp`. */
typedef int(pstrcmp_fn)(const pstring_t *left, const pstring_t *right);

/** Sorts the strings in `array` using `cmp`, or `pstrcmp` if it's `NULL`. Equal
    strings stay in the same order.

    ```c
    pstrarray_sort(&names, pstrcasecmp);
    ```
    Errors: EINVAL, ENOMEM.
*/
PSTR_API int pstrarray_sort(pstrarray_t *array, pstrcmp_fn *cmp);

/** Looks for `str` in `array`, which has to be sorted with `cmp`, or with
    `pstrcmp` if it's `NULL`. Returns `PSTRING_TRUE` if it's found, and
    `PSTRING_FALSE` if not. If `index` isn't `NULL`, it's set to the position
    of the first equal string, or to the position where `str` would be
    inserted to keep the array sorted.

    ```c
    size_t index;
    if (pstrarray_bsearch(&names, PSTR("bob"), NULL, &index) == PSTRING_TRUE)
        printf("found at %zu\n", index);
    ```
    Errors: EINVAL.
*/
PSTR_API int pstrarray_bsearch(
    const pstrarray_t *array,
    const pstring_t *str,
    pstrcmp_fn *cmp,
    size_t *index
);

/** Copies the contents of `str` to `buffer` as a null-terminated string.
    Errors: EINVAL, ENOMEM.
*/
PSTR_API int pstrdump(const pstring_t *str, char *buffer, size_t size);

/** Ensures that `str` is null-terminated by copying it's content to a new
    buffer and appending '\0', if it's not currently null-terminated.
    Errors: EINVAL, ENOMEM.
*/
PSTR_API int pstrterm(pstring_t *str, allocator_t *allocator);

/** Ensures that `str` is null-terminated by copying it's content to the given
    buffer and appending '\0', if it's not currently null-terminated.
    Returned string is either `buffer` or `pstrbuf(str)`.
*/
PSTR_API char *pstrterms(const pstring_t *str, char *buffer, size_t size);

/** Checks if `str` is null-terminated. */
PSTR_INLINE int pstristerm(const pstring_t *str) { return pstrowned(str); }

/** Initializes `out` as a slice, using the `buffer` for storage.
    If `length` is `0`, `strlen` is used to calculate it's length.
    If `length` is `0` and capacity is not, `strnlen` is used instead.
    If `capacity` is `0` it is set to the computed length.
    Errors: EINVAL.
*/
PSTR_API int pstrwrap(
    pstring_t *out, char *buffer, size_t length, size_t capacity
);

/** Initializes `out` as a slice, using the `buffer` for storage.
    No `strlen` is performed by this variant.
    Errors: EINVAL.
*/
PSTR_API int pstrwrapb(
    pstring_t *out, char *buffer, size_t length, size_t capacity
);

/** Initializes `out` as a slice of bytes from `str`, starting at `from`
    (inclusive) and ending at `to` (exclusive). Both indices are set to
    the length of `str` if they are larger. If `to` is smaller than
    `from`, a zero-length slice at `to` is taken.
    Errors: EINVAL.
*/
PSTR_API int pstrslice(
    pstring_t *out, const pstring_t *str, size_t from, size_t to
);

/** Removes characters around the specified slice of bytes from `str`,
    starting at `from` (inclusive) and ending at `to` (exclusive).
    Both indices are set to the length of `str` if they are larger.
    If `to` is smaller than `from`, the length of `str` is set to zero.

    > If `str` is a slice, it is repositioned instead.

    Errors: EINVAL.
*/
PSTR_API int pstrcut(pstring_t *str, size_t from, size_t to);

/** Initializes `out` as a range of bytes from `str`, starting
    at `from` (inclusive) and ending at `to` (exclusive).
    If `from` is `NULL` or invalid, it's set to the start of the pstring.
    If `to` is `NULL` or invalid, it's set to the end of the pstring.
    Errors: EINVAL.
*/
PSTR_API int pstrrange(
    pstring_t *out, const pstring_t *str, const char *from, const char *to
);

/** Initializes a `pstring_t` as a slice of `str`, which is assumed
    to be a null-terminated statically allocated string/array.
*/
#define PSTRWRAP(str)                                  \
    ((pstring_t) { .buffer = (str),                    \
                   .base.length = sizeof((str)) - 1,   \
                   .base.capacity = sizeof((str)) - 1, \
                   .base.allocator = 0 })

/** Returns a reference to `pstring_t` that is initialized as a slice of `str`,
    which is assumed to be a null-terminated statically allocated string/array.

    In C++, the reference is only valid until the end of the full expression.
    Use it for arguments and `PSTRWRAP` for variables.
*/
#define PSTR(str) (&PSTRWRAP((str)))

#ifdef __cplusplus
/* C++ has neither compound literals nor nested designated initializers. */
PSTR_INLINE pstring_t pstr__literal(const char *str, size_t length) {
    pstring_t out = pstring_t();
    out.buffer = const_cast<char *>(str);
    out.base.length = length;
    out.base.capacity = length;
    out.base.allocator = 0;
    return out;
}

struct pstr__temporary {
    pstring_t str;
    pstring_t *get() { return &str; }
};

    #undef PSTRWRAP
    #undef PSTR
    #define PSTRWRAP(str) (pstr__literal((str), sizeof((str)) - 1))
    #define PSTR(str) (pstr__temporary { PSTRWRAP(str) }.get())
#endif

/** Reserves space to fit additional `count` items in `str`
    Errors: EINVAL, ENOMEM.
*/
PSTR_API int pstrreserve(pstring_t *str, size_t count);

/** Extends `str`'s buffer by at least `count` bytes.
    Errors: EINVAL, ENOMEM.
*/
PSTR_API int pstrgrow(pstring_t *str, size_t count);

/** Shrinks `str`'s buffer to use as little space as possible.
    Errors: EINVAL, ENOMEM.
*/
PSTR_API int pstrshrink(pstring_t *str);

/** Removes all characters from `str`, setting it's length to 0. */
#define pstrclear(str) pstr__setlen((str), 0)

/** Checks if `left` and `right` pstring are equal. */
PSTR_API int pstrequal(const pstring_t *left, const pstring_t *right);
PSTR_API int pstrequalb(
    const pstring_t *left, const char *right, size_t length
);

/** Checks if `left` pstring and `right` string are equal.
    If `length` is zero, `right` is treated as a null-terminated string.
*/
PSTR_API int pstrequals(
    const pstring_t *left, const char *right, size_t length
);

/** Checks if `left` and `right` are equal, ignoring the case of ASCII letters.
    All other bytes have to be the same, so the strings can hold any data.

    Use these for names that are ASCII by definition, such as protocol headers,
    schemes and keywords. `pstrcaseequal` follows Unicode, where the Kelvin sign
    (`U+212A`) is equal to `k`, so names that others see as different would match:

    ```c
    pstrcaseequals_ascii(&name, "Content-Type", 0);
    ```

    If `length` is zero, `pstrcaseequals_ascii` uses `strlen` to calculate it,
    while `pstrcaseequalb_ascii` treats `right` as empty.
*/
PSTR_API int pstrcaseequal_ascii(const pstring_t *left, const pstring_t *right);
PSTR_API int pstrcaseequals_ascii(
    const pstring_t *left, const char *right, size_t length
);
PSTR_API int pstrcaseequalb_ascii(
    const pstring_t *left, const char *right, size_t length
);

/** Compares `left` and `right` lexicographically, returning:
    - a negative number if `left` should appear before `right`.
    - a positive number if `left` should appear after `right`.
    - `0` if they are equal.

    If `length` is zero, `pstrcmps` uses `strlen` to calculate it, while
    `pstrcmpb` treats `right` as empty.
*/
PSTR_API int pstrcmp(const pstring_t *left, const pstring_t *right);
PSTR_API int pstrcmps(const pstring_t *left, const char *right, size_t length);
PSTR_API int pstrcmpb(const pstring_t *left, const char *right, size_t length);

/** Compares `left` and `right` in natural order, where runs of ASCII digits
    are compared by their numeric value, so `file2` comes before `file10`.
    Other bytes are compared like in `pstrcmp`, and `pstrnatcasecmp` also
    ignores the case of ASCII letters. Numbers of any length are supported.

    Numbers that only differ in leading zeros (`7` and `007`) are equal at
    first, and the strings are then ordered by `pstrcmp` (or by `pstrcmp` of
    the ASCII lowercase forms), so only equal strings compare as `0`. Signs,
    decimal points and digit grouping are not interpreted.

    Both functions can be used with `pstrarray_sort`:

    ```c
    pstrarray_sort(&files, pstrnatcmp); // a1, a2, a10, b
    ```
*/
PSTR_API int pstrnatcmp(const pstring_t *left, const pstring_t *right);
PSTR_API int pstrnatcasecmp(const pstring_t *left, const pstring_t *right);

/** Copies the contents of `src` into `dst`
    Errors: EINVAL, ENOMEM.
*/
PSTR_API int pstrcpy(pstring_t *dst, const pstring_t *src);

/** Returns a non-unique integer value representing the contents of `str`.
    Errors: EINVAL, ENOMEM.
*/
PSTR_API size_t pstrhash(const pstring_t *str);

/** Returns the Damerau–Levenshtein distance between `left` and `right`: the
    number of characters that have to be inserted, removed, replaced or swapped
    with the next one to turn one into the other. Each character is only
    changed once.

    Characters are UTF-8 sequences, compared by their bytes, so `é` and `e`
    followed by a combining accent differ. Each byte that is not part of a
    valid sequence is a character of its own.

    ```c
    pstrdistance(PSTR("čaj"), PSTR("caj")); // 1
    ```

    Errors: EINVAL, ENOMEM.
*/
PSTR_API int pstrdistance(const pstring_t *left, const pstring_t *right);

/** Removes `start` bytes from the start and `end` bytes from the end of `str`,
    which must be a slice. If there are fewer of them, `str` becomes empty. For
    strings that aren't slices, see `pstrcut`.

    The `pstrldrop` variant only removes bytes from the start, while
    `pstrrdrop` only removes them from the end.

    ```c
    pstring_t str = PSTRWRAP("[text];");
    pstrdrop(&str, 1, 2); // text
    ```
    Errors: EINVAL (also if `str` is not a slice).
*/
PSTR_INLINE int pstrdrop(pstring_t *str, size_t start, size_t end) {
    if (pstrowned(str))
        return PSTRING_EINVAL;
    if (end > pstrlen(str))
        end = pstrlen(str);
    return pstrslice(str, str, start, pstrlen(str) - end);
}
PSTR_INLINE int pstrldrop(pstring_t *str, size_t count) {
    return pstrdrop(str, count, 0);
}
PSTR_INLINE int pstrrdrop(pstring_t *str, size_t count) {
    return pstrdrop(str, 0, count);
}

/** Checks if `str` starts with a `prefix`.

    If `length` is `0`, `strlen` is used to calculate it. In the `pstrprefixb`
    variant, it means that `prefix` is empty, so it doesn't have to be
    null-terminated. The `pstrprefixp` variant takes a `pstring_t` instead.
    Every string starts with an empty one.

    Errors: EINVAL.
*/
PSTR_API int pstrprefix(
    const pstring_t *str, const char *prefix, size_t length
);
PSTR_API int pstrprefixb(
    const pstring_t *str, const char *prefix, size_t length
);
PSTR_API int pstrprefixp(const pstring_t *str, const pstring_t *prefix);

/** Checks if `str` ends with a `suffix`.

    If `length` is `0`, `strlen` is used to calculate it. In the `pstrsuffixb`
    variant, it means that `suffix` is empty, so it doesn't have to be
    null-terminated. The `pstrsuffixp` variant takes a `pstring_t` instead.
    Every string ends with an empty one.

    Errors: EINVAL.
*/
PSTR_API int pstrsuffix(
    const pstring_t *str, const char *suffix, size_t length
);
PSTR_API int pstrsuffixb(
    const pstring_t *str, const char *suffix, size_t length
);
PSTR_API int pstrsuffixp(const pstring_t *str, const pstring_t *suffix);

/** Gets the value of the environment variable `name` and slices it as `out`.
    Object `name` can be a slice, i.e. null termination is not required.
    Errors: EINVAL, ENOENT, ENOMEM.
*/
PSTR_API int pstrenv(pstring_t *out, const pstring_t *name);

/** Naively sets the length of `str` to `length` */
PSTR_INLINE void pstr__setlen(pstring_t *str, size_t length) {
    if (pstrsso(str))
        str->sso.length = length;
    else
        str->base.length = length;

    if (pstrowned(str))
        *pstrend(str) = '\0';
}

size_t pstr__nlen(const char *str, size_t max);

/* Returns the number of ASCII bytes at the start of `str`. */
size_t pstr__ascii_span(const char *str, size_t length);

/* Copies ASCII bytes from `src` to `dst`, changing the case of the 26 letters
   starting with `first` ('a' or 'A'). The buffers may overlap only if `dst`
   is not after `src`. */
void pstr__ascii_flip(char *dst, const char *src, size_t length, char first);

#ifdef __cplusplus
}
#endif

#endif /* PSTRING_CORE_H */
