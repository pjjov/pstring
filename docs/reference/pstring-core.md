# Core functions for interacting with pstrings

The `pstring_t` structure describes strings using 4 variables:
- string's character buffer ([`pstrbuf`](#pstrbuf)),
- the number of bytes inside the buffer ([`pstrlen`](#pstrlen)),
- buffer's size/capacity ([`pstrcap`](#pstrcap)),
- allocator which owns the buffer's memory ([`pstrallocator`](#pstrallocator)).

Strings initialized with `{0}` or created using [`pstrnew`](#pstrnew), [`pstralloc`](#pstralloc),
[`pstrdup`](#pstrdup) and others, own their buffers and can be resized and expanded,
but require calling [`pstrfree`](#pstrfree) to free memory resources.

Strings can also be initialized as slices using [`pstrwrap`](#pstrwrap), [`pstrslice`](#pstrslice) and
[`pstrrange`](#pstrrange). Since slices represent chunks of other strings, they don't
need to be freed, but their buffer needs to be valid during their usage.

Shorter strings can be stored directly in the `pstring_t` using SSO,
provided they have been allocated using the default allocator. This mechanism
is not noticable most of the time, but can cause obscure bugs if misused.

Strings are expected to hold UTF-8, but lengths and indices always count
bytes, so they take constant time. An index can point inside of a UTF-8
character, so functions that take one, such as [`pstrslice`](#pstrslice), [`pstrcut`](#pstrcut),
`pstrinsert` and `pstrremove`, can split it. Indices returned by other
functions are never inside of a character. To move between characters,
see `pstrnextcode`, `pstrprevcode` and `pstrtruncate`.

Functions whose name ends in `c`, such as `pstrcatc`, take a single byte.
Sets of characters (`pstrpbrk`, `pstrstrip`), [`pstrdistance`](#pstrdistance) and the
`unicode` and `casing` modules work with whole UTF-8 characters, and say
so.

- [`PSTRING_VERSION_MAJOR`](#pstring_version_major) — Version of the headers.
- [`pstrversion`](#pstrversion) — Returns the version of the library that is used by the program, in the same format as `PSTRING_VERSION_NUMBER`.
- [`pstring_error`](#pstring_error) — Error codes are negated versions of POSIX ones.
- [`PSTRTHROW`](#pstrthrow) — These macros emit an exception with the given error code and message.
- [`pstrthrow`](#pstrthrow-2) — Emits an exception with given message.
- [`pstrthrowf`](#pstrthrowf) — Emits an exception with given formatting.
- [`pstrvthrowf`](#pstrvthrowf) — Emits an exception with given formatting.
- [`pstrrethrow`](#pstrrethrow) — Emits the exception `e` for the next catcher.
- [`pstrdetect`](#pstrdetect) — Chooses the SIMD code for the CPU.
- [`pstrbuf`](#pstrbuf) — Returns the character buffer of `str`.
- [`pstrlen`](#pstrlen) — Returns the length, number of bytes, of `str`.
- [`pstrcap`](#pstrcap) — Returns the number of bytes allocated by `str`.
- [`pstrallocator`](#pstrallocator) — Returns the allocator used by `str` or `NULL` if it's a slice.
- [`pstrsso`](#pstrsso) — Checks if `str` is stored on the stack.
- [`pstrowned`](#pstrowned) — Checks if `str` can be resized (not a slice).
- [`pstrend`](#pstrend) — Returns the address pointing to the end of the character buffer, which, if `str` is owned, points to a `\0` character.
- [`pstrget`](#pstrget) — Returns the byte at index `i` or `'\0'` if out of bounds
- [`pstrslot`](#pstrslot) — Returns the pointer to the slot `i` or `NULL` if out of bounds
- [`pstrnew`](#pstrnew) — Initializes `out` by copying the contents of `str`.
- [`pstrdup`](#pstrdup) — Copies the contents of `str` into `out`, like `pstrnew`.
- [`pstralloc`](#pstralloc) — Initializes `out` and reserves `capacity` bytes.
- [`pstrfree`](#pstrfree) — Frees all resources used by `str`, if it is owned.
- [`pstrarray_free`](#pstrarray_free) — Frees all strings in `array`, if they are owned, and the array itself.
- [`pstrarray_reserve`](#pstrarray_reserve) — Makes room for `count` more strings in `array`.
- [`pstrarray_push`](#pstrarray_push) — Adds `str` to the end of `array` without copying its contents.
- [`pstrarray_add`](#pstrarray_add) — Adds an owned copy of `str` to the end of `array`.
- [`pstrarray_insert`](#pstrarray_insert) — Inserts `str` at `index` in `array`, moving the strings after it up.
- [`pstrarray_remove`](#pstrarray_remove) — Removes `count` strings from `array`, starting at `index`, and moves the strings after them down.
- [`pstrarray_pop`](#pstrarray_pop) — Removes the last string of `array` and moves it to `out`, which becomes its owner.
- [`pstrarray_split`](#pstrarray_split) — Adds the parts of `src` separated by `sep` to the end of `array`.
- [`pstrarray_find`](#pstrarray_find) — Returns the first string in `array` that is equal to `str`, or `NULL`.
- [`pstrcmp_fn`](#pstrcmp_fn) — Compares two strings, like `pstrcmp`.
- [`pstrarray_sort`](#pstrarray_sort) — Sorts the strings in `array` using `cmp`, or `pstrcmp` if it's `NULL`.
- [`pstrarray_bsearch`](#pstrarray_bsearch) — Looks for `str` in `array`, which has to be sorted with `cmp`, or with `pstrcmp` if it's `NULL`.
- [`pstrdump`](#pstrdump) — Copies the contents of `str` to `buffer` as a null-terminated string.
- [`pstrterm`](#pstrterm) — Ensures that `str` is null-terminated by copying it's content to a new buffer and appending '\0', if it's not currently null-terminated.
- [`pstrterms`](#pstrterms) — Ensures that `str` is null-terminated by copying it's content to the given buffer and appending '\0', if it's not currently null-terminated.
- [`pstristerm`](#pstristerm) — Checks if `str` is null-terminated.
- [`pstrwrap`](#pstrwrap) — Initializes `out` as a slice, using the `buffer` for storage.
- [`pstrwrapb`](#pstrwrapb) — Initializes `out` as a slice, using the `buffer` for storage.
- [`pstrslice`](#pstrslice) — Initializes `out` as a slice of bytes from `str`, starting at `from` (inclusive) and ending at `to` (exclusive).
- [`pstrcut`](#pstrcut) — Removes characters around the specified slice of bytes from `str`, starting at `from` (inclusive) and ending at `to` (exclusive).
- [`pstrrange`](#pstrrange) — Initializes `out` as a range of bytes from `str`, starting at `from` (inclusive) and ending at `to` (exclusive).
- [`PSTRWRAP`](#pstrwrap-2) — Initializes a `pstring_t` as a slice of `str`, which is assumed to be a null-terminated statically allocated string/array.
- [`PSTR`](#pstr) — Returns a reference to `pstring_t` that is initialized as a slice of `str`, which is assumed to be a null-terminated statically allocated string/array.
- [`pstrreserve`](#pstrreserve) — Reserves space to fit additional `count` items in `str`
- [`pstrgrow`](#pstrgrow) — Extends `str`'s buffer by at least `count` bytes.
- [`pstrshrink`](#pstrshrink) — Shrinks `str`'s buffer to use as little space as possible.
- [`pstrclear`](#pstrclear) — Removes all characters from `str`, setting it's length to 0.
- [`pstrequal`](#pstrequal) — Checks if `left` and `right` pstring are equal.
- [`pstrequals`](#pstrequals) — Checks if `left` pstring and `right` string are equal.
- [`pstrcaseequal_ascii`](#pstrcaseequal_ascii) — Checks if `left` and `right` are equal, ignoring the case of ASCII letters.
- [`pstrcmp`](#pstrcmp) — Compares `left` and `right` lexicographically, returning: - a negative number if `left` should appear before `right`.
- [`pstrnatcmp`](#pstrnatcmp) — Compares `left` and `right` in natural order, where runs of ASCII digits are compared by their numeric value, so `file2` comes before `file10`.
- [`pstrcpy`](#pstrcpy) — Copies the contents of `src` into `dst`
- [`pstrhash`](#pstrhash) — Returns a non-unique integer value representing the contents of `str`.
- [`pstrdistance`](#pstrdistance) — Returns the Damerau–Levenshtein distance between `left` and `right`: the number of characters that have to be inserted, removed, replaced or swapped with the next one to turn one into the other.
- [`pstrdrop`](#pstrdrop) — Removes `start` bytes from the start and `end` bytes from the end of `str`, which must be a slice.
- [`pstrprefix`](#pstrprefix) — Checks if `str` starts with a `prefix`.
- [`pstrsuffix`](#pstrsuffix) — Checks if `str` ends with a `suffix`.
- [`pstrenv`](#pstrenv) — Gets the value of the environment variable `name` and slices it as `out`.
- [`pstr__setlen`](#pstr__setlen) — Naively sets the length of `str` to `length`

<a id="pstring_version_major"></a>

## `PSTRING_VERSION_MAJOR`

```c
#define PSTRING_VERSION_MAJOR 2
#define PSTRING_VERSION_MINOR 1
#define PSTRING_VERSION_PATCH 0
#define PSTRING_VERSION_NUMBER (PSTRING_VERSION_MAJOR * 10000 + PSTRING_VERSION_MINOR * 100 + PSTRING_VERSION_PATCH)
```

Version of the headers. `PSTRING_VERSION_NUMBER` can be used to compare
versions: it's `20103` for version 2.1.3.

<a id="pstrversion"></a>

## `pstrversion`

```c
int pstrversion(void);
```

Returns the version of the library that is used by the program, in the same
format as [`PSTRING_VERSION_NUMBER`](#pstring_version_major). With a shared library, it can be newer
than the headers.

<a id="pstring_error"></a>

## `pstring_error`

```c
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
```

Error codes are negated versions of POSIX ones.

<a id="pstrthrow"></a>

## `PSTRTHROW`

```c
#define PSTRTHROW(code, msg)
#define PSTRTHROWF(code, fmt, ...)
#define PSTRVTHROWF(code, fmt, args)
#define PSTRTHROW_NULL(code)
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
```

These macros emit an exception with the given error code and message.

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

<a id="pstrthrow-2"></a>

## `pstrthrow`

```c
PSTR_NORETURN   int pstrthrow(
    int code, const char *func, const char *msg
);
```

Emits an exception with given message.

<a id="pstrthrowf"></a>

## `pstrthrowf`

```c
PSTR_NORETURN   int pstrthrowf(
    int code, const char *func, const char *fmt, ...
);
```

Emits an exception with given formatting.

<a id="pstrvthrowf"></a>

## `pstrvthrowf`

```c
PSTR_NORETURN   int pstrvthrowf(
    int code, const char *func, const char *fmt, va_list args
);
```

Emits an exception with given formatting.

<a id="pstrrethrow"></a>

## `pstrrethrow`

```c
PSTR_NORETURN   int pstrrethrow(const pf_exception_t *e);
```

Emits the exception `e` for the next catcher.

<a id="pstrdetect"></a>

## `pstrdetect`

```c
void pstrdetect(void);
```

Chooses the SIMD code for the CPU. With GCC and Clang on x86 this
happens when the library is loaded, so there's no need to call it;
elsewhere the compiler flags decide and it does nothing.

<a id="pstrbuf"></a>

## `pstrbuf`

```c
PSTR_INLINE char *pstrbuf(const pstring_t *str);
```

Returns the character buffer of `str`. If `str` is resized after calling
this function, the returned pointer should be considered invalid.

<a id="pstrlen"></a>

## `pstrlen`

```c
PSTR_INLINE size_t pstrlen(const pstring_t *str);
```

Returns the length, number of bytes, of `str`.

<a id="pstrcap"></a>

## `pstrcap`

```c
PSTR_INLINE size_t pstrcap(const pstring_t *str);
```

Returns the number of bytes allocated by `str`.

<a id="pstrallocator"></a>

## `pstrallocator`

```c
PSTR_INLINE allocator_t *pstrallocator(const pstring_t *str);
```

Returns the allocator used by `str` or `NULL` if it's a slice.

<a id="pstrsso"></a>

## `pstrsso`

```c
PSTR_INLINE int pstrsso(const pstring_t *str);
```

Checks if `str` is stored on the stack.

<a id="pstrowned"></a>

## `pstrowned`

```c
PSTR_INLINE int pstrowned(const pstring_t *str);
```

Checks if `str` can be resized (not a slice).

<a id="pstrend"></a>

## `pstrend`

```c
PSTR_INLINE char *pstrend(const pstring_t *str);
```

Returns the address pointing to the end of the character buffer,
which, if `str` is owned, points to a `\0` character.

<a id="pstrget"></a>

## `pstrget`

```c
PSTR_INLINE char pstrget(const pstring_t *str, size_t i);
```

Returns the byte at index `i` or `'\0'` if out of bounds

<a id="pstrslot"></a>

## `pstrslot`

```c
PSTR_INLINE char *pstrslot(const pstring_t *str, size_t i);
```

Returns the pointer to the slot `i` or `NULL` if out of bounds

<a id="pstrnew"></a>

## `pstrnew`

```c
int pstrnew(
    pstring_t *out, const char *str, size_t len, allocator_t *alloc
);
int pstrnewb(
    pstring_t *out, const char *str, size_t len, allocator_t *alloc
);
```

Initializes `out` by copying the contents of `str`.
If `len` is `0` and `str` is not empty, `strlen` is called. In the `pstrnewb`
variant, it means that `str` is empty, so it can also be `NULL`.
If `alloc` is `NULL`, the standard allocator is used.

**Errors**

EINVAL, ENOMEM.

<a id="pstrdup"></a>

## `pstrdup`

```c
int pstrdup(
    pstring_t *out, const pstring_t *str, allocator_t *allocator
);
```

Copies the contents of `str` into `out`, like [`pstrnew`](#pstrnew).
You can use this function to turn slices into owned pstrings.

**Errors**

EINVAL, ENOMEM.

<a id="pstralloc"></a>

## `pstralloc`

```c
int pstralloc(pstring_t *out, size_t capacity, allocator_t *alloc);
```

Initializes `out` and reserves `capacity` bytes.

**Errors**

EINVAL, ENOMEM.

<a id="pstrfree"></a>

## `pstrfree`

```c
void pstrfree(pstring_t *str);
```

Frees all resources used by `str`, if it is owned.

<a id="pstrarray_free"></a>

## `pstrarray_free`

```c
void pstrarray_free(pstrarray_t *array);
```

Frees all strings in `array`, if they are owned, and the array itself.

<a id="pstrarray_reserve"></a>

## `pstrarray_reserve`

```c
int pstrarray_reserve(pstrarray_t *array, size_t count);
```

Makes room for `count` more strings in `array`.

An array initialized with `{ 0 }` is allocated when needed, using its
`allocator` or the standard one if it's `NULL`. If `items` points to a
buffer provided by the user, with no `allocator`, the array can't grow and
`ERANGE` is returned if it's too small.

**Errors**

EINVAL, ENOMEM, ERANGE.

<a id="pstrarray_push"></a>

## `pstrarray_push`

```c
int pstrarray_push(pstrarray_t *array, const pstring_t *str);
```

Adds `str` to the end of `array` without copying its contents. The array
becomes the owner of an owned string, which shouldn't be used or freed
afterwards. A slice is added as a slice. On error, nothing changes.

**Errors**

EINVAL, ENOMEM, ERANGE.

<a id="pstrarray_add"></a>

## `pstrarray_add`

```c
int pstrarray_add(pstrarray_t *array, const pstring_t *str);
int pstrarray_adds(pstrarray_t *array, const char *str, size_t length);
```

Adds an owned copy of `str` to the end of `array`.

**Errors**

EINVAL, ENOMEM, ERANGE.

<a id="pstrarray_insert"></a>

## `pstrarray_insert`

```c
int pstrarray_insert(
    pstrarray_t *array, size_t index, const pstring_t *str
);
```

Inserts `str` at `index` in `array`, moving the strings after it up. Like
[`pstrarray_push`](#pstrarray_push), it doesn't copy the contents of `str`. `index` can be the
length of the array. On error, nothing changes.

```c
size_t index;
if (pstrarray_bsearch(&names, &name, NULL, &index) == PSTRING_FALSE)
    pstrarray_insert(&names, index, &name);
```

**Errors**

EINVAL (also if `index` is past the end), ENOMEM, ERANGE.

<a id="pstrarray_remove"></a>

## `pstrarray_remove`

```c
int pstrarray_remove(pstrarray_t *array, size_t index, size_t count);
```

Removes `count` strings from `array`, starting at `index`, and moves the
strings after them down. The removed strings are freed if they are owned.
On error, nothing changes.

**Errors**

EINVAL (also if the strings are past the end).

<a id="pstrarray_pop"></a>

## `pstrarray_pop`

```c
int pstrarray_pop(pstrarray_t *array, pstring_t *out);
```

Removes the last string of `array` and moves it to `out`, which becomes
its owner. If `out` is `NULL`, the string is freed instead. `ENOENT` is
returned, without throwing, if the array is empty.

```c
pstring_t str;
while (pstrarray_pop(&stack, &str) == PSTRING_OK) {
    ...
    pstrfree(&str);
}
```

**Errors**

EINVAL, ENOENT.

<a id="pstrarray_split"></a>

## `pstrarray_split`

```c
int pstrarray_split(
    pstrarray_t *array, const pstring_t *src, const pstring_t *sep
);
```

Adds the parts of `src` separated by `sep` to the end of `array`. They are
slices of `src`, which has to outlive them. Empty parts are included, like
in `pstrsplit`. On error, nothing is added.

```c
pstrarray_t fields = { 0 };
pstrarray_split(&fields, &line, PSTR(","));
```

**Errors**

EINVAL (also if `sep` is empty), ENOMEM, ERANGE.

<a id="pstrarray_find"></a>

## `pstrarray_find`

```c
pstring_t *pstrarray_find(
    const pstrarray_t *array, const pstring_t *str
);
```

Returns the first string in `array` that is equal to `str`, or `NULL`.

<a id="pstrcmp_fn"></a>

## `pstrcmp_fn`

```c
typedef int(pstrcmp_fn)(const pstring_t *left, const pstring_t *right);
```

Compares two strings, like [`pstrcmp`](#pstrcmp).

<a id="pstrarray_sort"></a>

## `pstrarray_sort`

```c
int pstrarray_sort(pstrarray_t *array, pstrcmp_fn *cmp);
```

Sorts the strings in `array` using `cmp`, or [`pstrcmp`](#pstrcmp) if it's `NULL`. Equal
strings stay in the same order.

```c
pstrarray_sort(&names, pstrcasecmp);
```

**Errors**

EINVAL, ENOMEM.

<a id="pstrarray_bsearch"></a>

## `pstrarray_bsearch`

```c
int pstrarray_bsearch(
    const pstrarray_t *array,
    const pstring_t *str,
    pstrcmp_fn *cmp,
    size_t *index
);
```

Looks for `str` in `array`, which has to be sorted with `cmp`, or with
[`pstrcmp`](#pstrcmp) if it's `NULL`. Returns `PSTRING_TRUE` if it's found, and
`PSTRING_FALSE` if not. If `index` isn't `NULL`, it's set to the position
of the first equal string, or to the position where `str` would be
inserted to keep the array sorted.

```c
size_t index;
if (pstrarray_bsearch(&names, PSTR("bob"), NULL, &index) == PSTRING_TRUE)
    printf("found at %zu\n", index);
```

**Errors**

EINVAL.

<a id="pstrdump"></a>

## `pstrdump`

```c
int pstrdump(const pstring_t *str, char *buffer, size_t size);
```

Copies the contents of `str` to `buffer` as a null-terminated string.

**Errors**

EINVAL, ENOMEM.

<a id="pstrterm"></a>

## `pstrterm`

```c
int pstrterm(pstring_t *str, allocator_t *allocator);
```

Ensures that `str` is null-terminated by copying it's content to a new
buffer and appending '\0', if it's not currently null-terminated.

**Errors**

EINVAL, ENOMEM.

<a id="pstrterms"></a>

## `pstrterms`

```c
char *pstrterms(const pstring_t *str, char *buffer, size_t size);
```

Ensures that `str` is null-terminated by copying it's content to the given
buffer and appending '\0', if it's not currently null-terminated.
Returned string is either `buffer` or `pstrbuf(str)`.

<a id="pstristerm"></a>

## `pstristerm`

```c
PSTR_INLINE int pstristerm(const pstring_t *str);
```

Checks if `str` is null-terminated.

<a id="pstrwrap"></a>

## `pstrwrap`

```c
int pstrwrap(
    pstring_t *out, char *buffer, size_t length, size_t capacity
);
```

Initializes `out` as a slice, using the `buffer` for storage.
If `length` is `0`, `strlen` is used to calculate it's length.
If `length` is `0` and capacity is not, `strnlen` is used instead.
If `capacity` is `0` it is set to the computed length.

**Errors**

EINVAL.

<a id="pstrwrapb"></a>

## `pstrwrapb`

```c
int pstrwrapb(
    pstring_t *out, char *buffer, size_t length, size_t capacity
);
```

Initializes `out` as a slice, using the `buffer` for storage.
No `strlen` is performed by this variant.

**Errors**

EINVAL.

<a id="pstrslice"></a>

## `pstrslice`

```c
int pstrslice(
    pstring_t *out, const pstring_t *str, size_t from, size_t to
);
```

Initializes `out` as a slice of bytes from `str`, starting at `from`
(inclusive) and ending at `to` (exclusive). Both indices are set to
the length of `str` if they are larger. If `to` is smaller than
`from`, a zero-length slice at `to` is taken.

**Errors**

EINVAL.

<a id="pstrcut"></a>

## `pstrcut`

```c
int pstrcut(pstring_t *str, size_t from, size_t to);
```

Removes characters around the specified slice of bytes from `str`,
starting at `from` (inclusive) and ending at `to` (exclusive).
Both indices are set to the length of `str` if they are larger.
If `to` is smaller than `from`, the length of `str` is set to zero.

> If `str` is a slice, it is repositioned instead.

**Errors**

EINVAL.

<a id="pstrrange"></a>

## `pstrrange`

```c
int pstrrange(
    pstring_t *out, const pstring_t *str, const char *from, const char *to
);
```

Initializes `out` as a range of bytes from `str`, starting
at `from` (inclusive) and ending at `to` (exclusive).
If `from` is `NULL` or invalid, it's set to the start of the pstring.
If `to` is `NULL` or invalid, it's set to the end of the pstring.

**Errors**

EINVAL.

<a id="pstrwrap-2"></a>

## `PSTRWRAP`

```c
#define PSTRWRAP(str)
```

Initializes a `pstring_t` as a slice of `str`, which is assumed
to be a null-terminated statically allocated string/array.

<a id="pstr"></a>

## `PSTR`

```c
#define PSTR(str)
```

Returns a reference to `pstring_t` that is initialized as a slice of `str`,
which is assumed to be a null-terminated statically allocated string/array.

In C++, the reference is only valid until the end of the full expression.
Use it for arguments and [`PSTRWRAP`](#pstrwrap-2) for variables.

<a id="pstrreserve"></a>

## `pstrreserve`

```c
int pstrreserve(pstring_t *str, size_t count);
```

Reserves space to fit additional `count` items in `str`

**Errors**

EINVAL, ENOMEM.

<a id="pstrgrow"></a>

## `pstrgrow`

```c
int pstrgrow(pstring_t *str, size_t count);
```

Extends `str`'s buffer by at least `count` bytes.

**Errors**

EINVAL, ENOMEM.

<a id="pstrshrink"></a>

## `pstrshrink`

```c
int pstrshrink(pstring_t *str);
```

Shrinks `str`'s buffer to use as little space as possible.

**Errors**

EINVAL, ENOMEM.

<a id="pstrclear"></a>

## `pstrclear`

```c
#define pstrclear(str)
```

Removes all characters from `str`, setting it's length to 0.

<a id="pstrequal"></a>

## `pstrequal`

```c
int pstrequal(const pstring_t *left, const pstring_t *right);
int pstrequalb(
    const pstring_t *left, const char *right, size_t length
);
```

Checks if `left` and `right` pstring are equal.

<a id="pstrequals"></a>

## `pstrequals`

```c
int pstrequals(
    const pstring_t *left, const char *right, size_t length
);
```

Checks if `left` pstring and `right` string are equal.
If `length` is zero, `right` is treated as a null-terminated string.

<a id="pstrcaseequal_ascii"></a>

## `pstrcaseequal_ascii`

```c
int pstrcaseequal_ascii(const pstring_t *left, const pstring_t *right);
int pstrcaseequals_ascii(
    const pstring_t *left, const char *right, size_t length
);
int pstrcaseequalb_ascii(
    const pstring_t *left, const char *right, size_t length
);
```

Checks if `left` and `right` are equal, ignoring the case of ASCII letters.
All other bytes have to be the same, so the strings can hold any data.

Use these for names that are ASCII by definition, such as protocol headers,
schemes and keywords. `pstrcaseequal` follows Unicode, where the Kelvin sign
(`U+212A`) is equal to `k`, so names that others see as different would match:

```c
pstrcaseequals_ascii(&name, "Content-Type", 0);
```

If `length` is zero, `pstrcaseequals_ascii` uses `strlen` to calculate it,
while `pstrcaseequalb_ascii` treats `right` as empty.

<a id="pstrcmp"></a>

## `pstrcmp`

```c
int pstrcmp(const pstring_t *left, const pstring_t *right);
int pstrcmps(const pstring_t *left, const char *right, size_t length);
int pstrcmpb(const pstring_t *left, const char *right, size_t length);
```

Compares `left` and `right` lexicographically, returning:
- a negative number if `left` should appear before `right`.
- a positive number if `left` should appear after `right`.
- `0` if they are equal.

If `length` is zero, `pstrcmps` uses `strlen` to calculate it, while
`pstrcmpb` treats `right` as empty.

<a id="pstrnatcmp"></a>

## `pstrnatcmp`

```c
int pstrnatcmp(const pstring_t *left, const pstring_t *right);
int pstrnatcasecmp(const pstring_t *left, const pstring_t *right);
```

Compares `left` and `right` in natural order, where runs of ASCII digits
are compared by their numeric value, so `file2` comes before `file10`.
Other bytes are compared like in [`pstrcmp`](#pstrcmp), and `pstrnatcasecmp` also
ignores the case of ASCII letters. Numbers of any length are supported.

Numbers that only differ in leading zeros (`7` and `007`) are equal at
first, and the strings are then ordered by [`pstrcmp`](#pstrcmp) (or by [`pstrcmp`](#pstrcmp) of
the ASCII lowercase forms), so only equal strings compare as `0`. Signs,
decimal points and digit grouping are not interpreted.

Both functions can be used with [`pstrarray_sort`](#pstrarray_sort):

```c
pstrarray_sort(&files, pstrnatcmp); // a1, a2, a10, b
```

<a id="pstrcpy"></a>

## `pstrcpy`

```c
int pstrcpy(pstring_t *dst, const pstring_t *src);
```

Copies the contents of `src` into `dst`

**Errors**

EINVAL, ENOMEM.

<a id="pstrhash"></a>

## `pstrhash`

```c
size_t pstrhash(const pstring_t *str);
```

Returns a non-unique integer value representing the contents of `str`.

**Errors**

EINVAL, ENOMEM.

<a id="pstrdistance"></a>

## `pstrdistance`

```c
int pstrdistance(const pstring_t *left, const pstring_t *right);
```

Returns the Damerau–Levenshtein distance between `left` and `right`: the
number of characters that have to be inserted, removed, replaced or swapped
with the next one to turn one into the other. Each character is only
changed once.

Characters are UTF-8 sequences, compared by their bytes, so `é` and `e`
followed by a combining accent differ. Each byte that is not part of a
valid sequence is a character of its own.

```c
pstrdistance(PSTR("čaj"), PSTR("caj")); // 1
```

**Errors**

EINVAL, ENOMEM.

<a id="pstrdrop"></a>

## `pstrdrop`

```c
PSTR_INLINE int pstrdrop(pstring_t *str, size_t start, size_t end);
PSTR_INLINE int pstrldrop(pstring_t *str, size_t count);
PSTR_INLINE int pstrrdrop(pstring_t *str, size_t count);
```

Removes `start` bytes from the start and `end` bytes from the end of `str`,
which must be a slice. If there are fewer of them, `str` becomes empty. For
strings that aren't slices, see [`pstrcut`](#pstrcut).

The `pstrldrop` variant only removes bytes from the start, while
`pstrrdrop` only removes them from the end.

```c
pstring_t str = PSTRWRAP("[text];");
pstrdrop(&str, 1, 2); // text
```

**Errors**

EINVAL (also if `str` is not a slice).

<a id="pstrprefix"></a>

## `pstrprefix`

```c
int pstrprefix(
    const pstring_t *str, const char *prefix, size_t length
);
int pstrprefixb(
    const pstring_t *str, const char *prefix, size_t length
);
int pstrprefixp(const pstring_t *str, const pstring_t *prefix);
```

Checks if `str` starts with a `prefix`.

If `length` is `0`, `strlen` is used to calculate it. In the `pstrprefixb`
variant, it means that `prefix` is empty, so it doesn't have to be
null-terminated. The `pstrprefixp` variant takes a `pstring_t` instead.
Every string starts with an empty one.

**Errors**

EINVAL.

<a id="pstrsuffix"></a>

## `pstrsuffix`

```c
int pstrsuffix(
    const pstring_t *str, const char *suffix, size_t length
);
int pstrsuffixb(
    const pstring_t *str, const char *suffix, size_t length
);
int pstrsuffixp(const pstring_t *str, const pstring_t *suffix);
```

Checks if `str` ends with a `suffix`.

If `length` is `0`, `strlen` is used to calculate it. In the `pstrsuffixb`
variant, it means that `suffix` is empty, so it doesn't have to be
null-terminated. The `pstrsuffixp` variant takes a `pstring_t` instead.
Every string ends with an empty one.

**Errors**

EINVAL.

<a id="pstrenv"></a>

## `pstrenv`

```c
int pstrenv(pstring_t *out, const pstring_t *name);
```

Gets the value of the environment variable `name` and slices it as `out`.
Object `name` can be a slice, i.e. null termination is not required.

**Errors**

EINVAL, ENOENT, ENOMEM.

<a id="pstr__setlen"></a>

## `pstr__setlen`

```c
PSTR_INLINE void pstr__setlen(pstring_t *str, size_t length);
```

Naively sets the length of `str` to `length`

