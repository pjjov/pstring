/*  pstring - fully-featured string library for C

    Copyright 2025-2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#ifndef PSTRING_OBJECT_H
#define PSTRING_OBJECT_H

/** Module: Dynamic object handling and serialization.

    This module is a part of the `pstring-serde` library, which has to be linked
    in addition to `pstring`. It isn't included by `<pstring/pstring.h>`.

    `pstrobj_t` represents a dynamically typed object which can be saved to and
    loaded from various formats. The whole object is kept in memory.

    When a document fails to load, `pserde_last_error()` from
    `<pstring/serde.h>` gives the reason and its line, such as `duplicate key
    at line 3`. The cpolyfill exception carries the same message.

    Loading, saving, cloning, comparing and merging walk the tree recursively
    and refuse trees nested deeper than `PSTROBJ_MAX_DEPTH` levels (ERANGE, or
    EOBJECT for a document that fails to load). `pstrobj_free` has no limit.
*/

#ifndef PSTR_INLINE
    #define PSTR_INLINE static inline
#endif

#ifndef PSTR_API
    #define PSTR_API
#endif

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Deepest nesting of lists and dicts that loading and saving accept. */
#define PSTROBJ_MAX_DEPTH 512

/* Forward declarations */
typedef struct allocator_t allocator_t;
typedef struct pstring_t pstring_t;
typedef struct pstrobj_t pstrobj_t;
typedef struct pf_stream_t pf_stream_t;

/* Copied to avoid header inclusion for inline functions */
enum pstrobj_error {
    PSTROBJ_OK = 0,
    PSTROBJ_ENOENT = -2,
    PSTROBJ_EINTR = -4,
    PSTROBJ_ENOMEM = -12,
    PSTROBJ_EEXIST = -17,
    PSTROBJ_EINVAL = -22,
};

/** Types of values held by `pstrobj_t`. */
enum pstrobj_type {
    PSTROBJ_NULL,
    PSTROBJ_BOOL,
    PSTROBJ_LONG,
    /** An integer larger than `INT64_MAX`. The others are `PSTROBJ_LONG`. */
    PSTROBJ_ULONG,
    PSTROBJ_DOUBLE,
    PSTROBJ_STRING,
    PSTROBJ_LIST,
    PSTROBJ_DICT,
    PSTROBJ_POINTER,
    /** A TOML date, time or date-time, in `as.toml_datetime`. */
    PSTROBJ_TOML_DATETIME,
};

/** Kinds of `pstrobj_toml_datetime_t`, after the four TOML types. */
enum pstrobj_toml_datetime_kind {
    /** `1979-05-27T07:32:00Z` or `1979-05-27T00:32:00-07:00`. */
    PSTROBJ_TOML_OFFSET_DATETIME,
    /** `1979-05-27T07:32:00`. */
    PSTROBJ_TOML_LOCAL_DATETIME,
    /** `1979-05-27`. */
    PSTROBJ_TOML_LOCAL_DATE,
    /** `07:32:00`. */
    PSTROBJ_TOML_LOCAL_TIME,
};

enum pstrobj_flag {
    PSTROBJ_FLAG_WRAP = 1,
    PSTROBJ_FLAG_WRAP_KEY = 2,
};

struct pstrobj__table;

/** A TOML date, time or date-time. The fields that `kind` doesn't use are
    0: a local date has no time, a local time has no date, and only an offset
    date-time has an offset.
*/
typedef struct pstrobj_toml_datetime_t {
    /** 0 to 9999. */
    int16_t year;
    /** 1 to 12, and 1 to the length of the month. */
    uint8_t month, day;
    /** 0 to 23, 0 to 59, and 0 to 60 (a leap second). */
    uint8_t hour, minute, second;
    /** A `pstrobj_toml_datetime_kind`. */
    uint8_t kind;
    /** Minutes east of UTC, -1439 to 1439. `Z` is 0. */
    int16_t offset;
    /** Fraction of the second, 0 to 999999999. */
    uint32_t nanosecond;
} pstrobj_toml_datetime_t;

/** Longest text of a `pstrobj_toml_datetime_t`, without the terminator. */
#define PSTROBJ_TOML_DATETIME_MAX 35

/** A node of a dynamic object tree.

    The fields are read-only: change a node only through the `pstrobj_*`
    functions. `child` is the first item of a list or dict, `next` and `prev`
    link its siblings in insertion order, and `parent` is the list or dict
    that holds it (NULL for a detached object, which its owner must free).
*/
struct pstrobj_t {
    pstrobj_t *next;
    pstrobj_t *prev;
    pstrobj_t *child;
    pstrobj_t *parent;
    allocator_t *allocator;

    pstring_t *key;
    int type;
    int flags;

    union {
        char bool_;
        int64_t long_;
        uint64_t ulong_;
        double double_;
        pstring_t *string;
        void *pointer;
        pstrobj_toml_datetime_t toml_datetime;
        struct {
            pstrobj_t *tail;
            size_t count;
            struct pstrobj__table *table;
        } container;
    } as;
};

typedef pstrobj_t *(pstrobj_load_fn)(pf_stream_t * stream, allocator_t *alloc);
typedef int(pstrobj_save_fn)(const pstrobj_t *obj, pf_stream_t *stream);

/** Allocates a new object with NULL type. */
PSTR_API pstrobj_t *pstrobj_new(allocator_t *allocator);

/** Loads an object from `source` that is in specified `format`. */
PSTR_API pstrobj_t *pstrobj_from_buffer(
    const char *format, const pstring_t *source, allocator_t *allocator
);

/** Loads an object in `format` by reading from `stream`. */
PSTR_API pstrobj_t *pstrobj_from_stream(
    const char *format, pf_stream_t *stream, allocator_t *allocator
);

/** Loads a JSON document (RFC 8259) from `stream`. Integers that fit
    in neither `int64_t` nor `uint64_t` become doubles, and duplicate keys fail.
    Errors: EINVAL, ENOMEM, EOBJECT (invalid or too deeply nested).
*/
PSTR_API pstrobj_t *pstrobj_load_json(
    pf_stream_t *stream, allocator_t *allocator
);

/** Loads an XML document from `stream`. The content of the root element
    becomes the object, and the root's name is dropped. An element becomes:

    - null when it is empty, and otherwise a scalar read from its trimmed
      text when it has no attributes and no child elements: `true`, `false`,
      a JSON number, or else a string;
    - a list when all of its child elements are named `item` and it has no
      attributes;
    - a dict otherwise. Attributes become keys prefixed with `@`, child
      elements become keys named after them, a name that repeats becomes a
      list of the elements, and text next to child elements or attributes
      becomes the `#text` key.

    `<field key="name">` sets the key `name`, which the writer uses for keys
    that aren't valid XML names. Comments, processing instructions and the
    doctype are skipped, CDATA sections are text, and entities are decoded.

    ```xml
    <root id="7"><tag>a</tag><tag>b</tag><note lang="en">hi</note></root>
    ```
    loads as `{"@id":7,"tag":["a","b"],"note":{"@lang":"en","#text":"hi"}}`.
    Errors: EINVAL, ENOMEM, EOBJECT (invalid or too deeply nested).
*/
PSTR_API pstrobj_t *pstrobj_load_xml(
    pf_stream_t *stream, allocator_t *allocator
);

/** Loads a TOML 1.1 document from `stream` into a dict. Integers become
    `PSTROBJ_LONG`, floats `PSTROBJ_DOUBLE` (`inf` and `nan` included), and
    dates and times `PSTROBJ_TOML_DATETIME`. Arrays of tables are lists of
    dicts. A table defined twice, a key that repeats, an integer outside
    `int64_t` and invalid UTF-8 fail.
    Errors: EINVAL, ENOMEM, EIO, EOBJECT (invalid or too deeply nested).
*/
PSTR_API pstrobj_t *pstrobj_load_toml(
    pf_stream_t *stream, allocator_t *allocator
);

/** Loads an object in `format` by reading from the file at `path`. */
PSTR_API pstrobj_t *pstrobj_from_path(
    const char *format, const char *path, allocator_t *allocator
);

/** Saves an object to `source` in specified `format`. */
PSTR_API int pstrobj_to_buffer(
    const pstrobj_t *obj, const char *format, pstring_t *source
);

/** Saves an object in `format` by writing to `stream`. Saving a pointer
    value gives EINVAL, and a value the format can't represent gives EDOM,
    such as an infinity or NaN in JSON and XML.
    Errors: EINVAL, ENOSYS (unknown format), EDOM, ERANGE (too deep), EIO.
*/
PSTR_API int pstrobj_to_stream(
    const pstrobj_t *obj, const char *format, pf_stream_t *stream
);

/** Saves `obj` as compact JSON, or indented by `indent` spaces per level.
    Errors: EINVAL, EDOM, ERANGE, EIO.
*/
PSTR_API int pstrobj_save_json(const pstrobj_t *obj, pf_stream_t *stream);
PSTR_API int pstrobj_save_json_pretty(
    const pstrobj_t *obj, pf_stream_t *stream, int indent
);

/** Saves `obj` as XML inside a `<root>` element, the reverse of
    `pstrobj_load_xml`: dict items become elements named after their keys,
    list items become `<item>` elements, and null becomes an empty element.
    In a dict, a scalar under an `@name` key becomes an attribute and a
    scalar under `#text` becomes text. Keys that aren't valid XML names are
    written as `<field key="...">`.

    Not everything survives a round trip: an empty string, list or dict
    reads back as null, a string such as `"12"` or `"true"` reads back as a
    number or bool, and a dict holding only `#text` reads back as its text.
    Errors: EINVAL, EDOM, ERANGE, EIO.
*/
PSTR_API int pstrobj_save_xml(const pstrobj_t *obj, pf_stream_t *stream);
PSTR_API int pstrobj_save_xml_pretty(
    const pstrobj_t *obj, pf_stream_t *stream, int indent
);

/** Saves the dict `obj` as a TOML document: first its scalars and arrays
    as `key = value`, then a `[table]` section for each dict and `[[name]]`
    sections for each non-empty list that holds only dicts. Dicts and lists
    inside arrays are written inline. A dict item that is null is left out,
    as TOML has no null.

    The root must be a dict, and a null in a list or an integer larger
    than `INT64_MAX` can't be saved (EDOM).
    Errors: EINVAL, EDOM, ERANGE, EIO.
*/
PSTR_API int pstrobj_save_toml(const pstrobj_t *obj, pf_stream_t *stream);

/** Frees `obj` and everything it holds. An object that is still inside a
    list or dict is removed from it first.
*/
PSTR_API void pstrobj_free(pstrobj_t *obj);

/** Removes `obj` from the list or dict that holds it, if any, and returns it.
    The caller owns the returned object.
*/
PSTR_API pstrobj_t *pstrobj_detach(pstrobj_t *obj);

/** Returns a deep copy of `obj`, including its key, allocated with
    `allocator` (NULL for the allocator of `obj`). Wrapped strings are copied.
    A pointer value is copied as a pointer.
    Errors: EINVAL, ENOMEM, ERANGE.
*/
PSTR_API pstrobj_t *pstrobj_clone(const pstrobj_t *obj, allocator_t *allocator);

/** Compares the values of `a` and `b` deeply; their own keys are ignored.
    Dicts are equal when they hold the same keys with equal values, in any
    order. Integers and doubles compare by numeric value. TOML date-times
    compare field by field, so the same instant at two offsets differs.
*/
PSTR_API int pstrobj_equal(const pstrobj_t *a, const pstrobj_t *b);

/** Applies `patch` to `target` as a JSON Merge Patch (RFC 7386): a dict patch
    sets each of its keys in `target` recursively and removes the keys whose
    value is null; any other patch replaces `target` with a copy of itself.
    `patch` is not modified and must not belong to the tree of `target`.

    ```c
    // target {"a":1,"b":{"c":2}}, patch {"a":null,"b":{"d":3}}
    pstrobj_merge(target, patch); // target {"b":{"c":2,"d":3}}
    ```
    Errors: EINVAL, ENOMEM, ERANGE.
*/
PSTR_API int pstrobj_merge(pstrobj_t *target, const pstrobj_t *patch);

/** Finds an object using the JSON Pointer format (RFC 6901). As an
    extension, `-` refers to the last item of a list.

    Like with `strchr`, the result is not `const` even if `obj` is. This is the
    same for all functions that return a part of an object.
*/
PSTR_API pstrobj_t *pstrobj_query(const pstrobj_t *obj, const char *query);
PSTR_API void *pstrobj_query_value(const pstrobj_t *obj, const char *query);

/** Finds the object at the JSON Pointer `query`, creating what is missing.
    A missing dict key is added with a null value, a null object on the way
    becomes a dict, and `-` or the index one past the last item appends a new
    item to a list. Objects created before a failure are kept.

    ```c
    pstrobj_set_int(pstrobj_query_create(config, "/server/port"), 8080);
    ```
    Errors: EINVAL, ENOMEM, ENOENT (a scalar or index in the way).
*/
PSTR_API pstrobj_t *pstrobj_query_create(pstrobj_t *obj, const char *query);

/** Returns the number of items in a list or dict, and 0 for anything else. */
PSTR_API size_t pstrobj_count(const pstrobj_t *obj);

#define PSTROBJ_FOREACH(OBJ, CHILD)                                    \
    for (CHILD = ((OBJ) != NULL ? (OBJ)->child : NULL); CHILD != NULL; \
         CHILD = (CHILD)->next)

/** Name: pstrobj_set_*

    Following functions set the object's value and type. The previous value
    is released first: a list or dict loses all of its items, so
    `pstrobj_set_list` and `pstrobj_set_dict` always leave an empty container.
    Errors: EINVAL, ENOMEM.
*/
PSTR_API int pstrobj_set_null(pstrobj_t *obj);
PSTR_API int pstrobj_set_bool(pstrobj_t *obj, char value);
PSTR_API int pstrobj_set_int(pstrobj_t *obj, int value);
PSTR_API int pstrobj_set_long(pstrobj_t *obj, long value);
PSTR_API int pstrobj_set_int64(pstrobj_t *obj, int64_t value);
PSTR_API int pstrobj_set_uint64(pstrobj_t *obj, uint64_t value);
PSTR_API int pstrobj_set_float(pstrobj_t *obj, float value);
PSTR_API int pstrobj_set_double(pstrobj_t *obj, double value);
PSTR_API int pstrobj_set_list(pstrobj_t *obj);
PSTR_API int pstrobj_set_dict(pstrobj_t *obj);

/** Sets a TOML date, time or date-time. The fields that `value->kind`
    doesn't use are stored as 0.

    ```c
    pstrobj_toml_datetime_t date = { 1979, 5, 27 };
    date.kind = PSTROBJ_TOML_LOCAL_DATE;
    pstrobj_set_toml_datetime(obj, &date);
    ```
    Errors: EINVAL (NULL, or a field out of range for its kind).
*/
PSTR_API int pstrobj_set_toml_datetime(
    pstrobj_t *obj, const pstrobj_toml_datetime_t *value
);

/** Parses `text` as one of the TOML date and time forms into `out`: RFC
    3339 with a space allowed for `T`, a lowercase `t` and `z`, and seconds
    optional (TOML 1.1). Digits past nanoseconds are dropped.
    Errors: EINVAL.
*/
PSTR_API int pstrobj_toml_datetime_parse(
    pstrobj_toml_datetime_t *out, const char *text, size_t length
);

/** Writes `value` as RFC 3339 text to `buf`, which holds at least
    `PSTROBJ_TOML_DATETIME_MAX + 1` bytes, and returns its length. An offset
    of 0 is written as `Z`, and the fraction without trailing zeros.
    JSON and XML save a TOML date-time as this text, in a string.
    Errors: EINVAL (an invalid value).
*/
PSTR_API int pstrobj_toml_datetime_format(
    char *buf, const pstrobj_toml_datetime_t *value
);

/** Sets a pointer value. The object does not own it: freeing the object
    leaves the pointer alone. Saving an object with a pointer fails.
    Errors: EINVAL.
*/
PSTR_API int pstrobj_set_pointer(pstrobj_t *obj, void *value);

/** Name: pstrobj_expect_*

    Following functions return the object's value if `obj` has a matching type.
    Otherwise a default value is returned and `status` is set to an error code.
    `status` is left unchanged on success.

    Numbers convert between integer and floating point types when no
    information is lost: `2.0` is a valid integer, `2.5` is not (EINVAL), and
    an integer outside the range of the requested type gives ERANGE.
*/
PSTR_API void pstrobj_expect_null(const pstrobj_t *obj, int *status);
PSTR_API int pstrobj_expect_bool(const pstrobj_t *obj, int *status);
PSTR_API int pstrobj_expect_int(const pstrobj_t *obj, int *status);
PSTR_API long pstrobj_expect_long(const pstrobj_t *obj, int *status);
PSTR_API int64_t pstrobj_expect_int64(const pstrobj_t *obj, int *status);
PSTR_API uint64_t pstrobj_expect_uint64(const pstrobj_t *obj, int *status);
PSTR_API float pstrobj_expect_float(const pstrobj_t *obj, int *status);
PSTR_API double pstrobj_expect_double(const pstrobj_t *obj, int *status);
PSTR_API const char *pstrobj_expect_string(const pstrobj_t *obj, int *status);
PSTR_API pstring_t *pstrobj_expect_pstring(const pstrobj_t *obj, int *status);
PSTR_API pstrobj_t *pstrobj_expect_list(const pstrobj_t *obj, int *status);
PSTR_API pstrobj_t *pstrobj_expect_dict(const pstrobj_t *obj, int *status);
PSTR_API void *pstrobj_expect_pointer(const pstrobj_t *obj, int *status);
PSTR_API const pstrobj_toml_datetime_t *pstrobj_expect_toml_datetime(
    const pstrobj_t *obj, int *status
);

/** Name: pstrobj_query_*

    Following functions query `obj` for a child and return the child's value
    if `obj` has a matching type. Otherwise a default value is returned and
    `status` is set to an error code.
*/
#define PSTROBJ__IMPL_QUERY(NAME, TYPE)                                  \
    PSTR_INLINE TYPE pstrobj_query_##NAME(                               \
        const pstrobj_t *obj, const char *query, int *status             \
    ) {                                                                  \
        return pstrobj_expect_##NAME(pstrobj_query(obj, query), status); \
    }
PSTROBJ__IMPL_QUERY(bool, int)
PSTROBJ__IMPL_QUERY(int, int)
PSTROBJ__IMPL_QUERY(long, long)
PSTROBJ__IMPL_QUERY(int64, int64_t)
PSTROBJ__IMPL_QUERY(uint64, uint64_t)
PSTROBJ__IMPL_QUERY(float, float)
PSTROBJ__IMPL_QUERY(double, double)
PSTROBJ__IMPL_QUERY(string, const char *)
PSTROBJ__IMPL_QUERY(pstring, pstring_t *)
PSTROBJ__IMPL_QUERY(list, pstrobj_t *)
PSTROBJ__IMPL_QUERY(dict, pstrobj_t *)
PSTROBJ__IMPL_QUERY(pointer, void *)
PSTROBJ__IMPL_QUERY(toml_datetime, const pstrobj_toml_datetime_t *)
#undef PSTROBJ__IMPL_QUERY

/** Name: pstrobj_get_*

    Following functions return the object's value or the default value `def`,
    depending on the type of `obj`, converting between types if necessary.
*/
PSTR_API int pstrobj_get_int(const pstrobj_t *obj, int def);
PSTR_API long pstrobj_get_long(const pstrobj_t *obj, long def);
PSTR_API int64_t pstrobj_get_int64(const pstrobj_t *obj, int64_t def);
PSTR_API uint64_t pstrobj_get_uint64(const pstrobj_t *obj, uint64_t def);
PSTR_API float pstrobj_get_float(const pstrobj_t *obj, float def);
PSTR_API double pstrobj_get_double(const pstrobj_t *obj, double def);
PSTR_API int pstrobj_get_bool(const pstrobj_t *obj, int def);
PSTR_API const char *pstrobj_get_string(const pstrobj_t *obj, const char *def);

/** Copies the contents of `str` as the value or key of `obj`.

    Changing the key of an item inside a dict fails with EEXIST when another
    item already has that key.
    Errors: EINVAL, ENOMEM, EEXIST.
*/
PSTR_API int pstrobj_copy_string(pstrobj_t *obj, const char *str, size_t len);
PSTR_API int pstrobj_copy_pstring(pstrobj_t *obj, const pstring_t *str);
PSTR_API int pstrobj_copy_key(pstrobj_t *obj, const pstring_t *str);
PSTR_API int pstrobj_copy_keys(pstrobj_t *obj, const char *str, size_t len);

/** Wraps the contents of `str` as the value or key of `obj`, without copying.
    `str` must outlive the object.
    Errors: EINVAL, ENOMEM, EEXIST.
*/
PSTR_API int pstrobj_wrap_string(pstrobj_t *obj, const char *str, size_t len);
PSTR_API int pstrobj_wrap_pstring(pstrobj_t *obj, const pstring_t *str);
PSTR_API int pstrobj_wrap_key(pstrobj_t *obj, const pstring_t *str);
PSTR_API int pstrobj_wrap_keys(pstrobj_t *obj, const char *str, size_t len);

/** Inserts the detached `item` at index `i` inside `list`. `i` may be the
    number of items, which appends.
    Errors: EINVAL (`item` is in a container or holds `list`), EOBJECT (not a
    list), ERANGE (`i` past the end).
*/
PSTR_API int pstrobj_list_insert(pstrobj_t *list, pstrobj_t *item, size_t i);

/** Appends the detached `item` to `list`.
    Errors: EINVAL, EOBJECT.
*/
PSTR_API int pstrobj_list_push(pstrobj_t *list, pstrobj_t *item);

/** Appends a new null item to `list` and returns it, to be set in place.

    ```c
    pstrobj_copy_string(pstrobj_list_add(list), "item", 0);
    ```
    Errors: EINVAL, EOBJECT, ENOMEM.
*/
PSTR_API pstrobj_t *pstrobj_list_add(pstrobj_t *list);

/** Returns the item at index `i` of a list or dict, or NULL past the end.
    Items are linked, so this takes up to `count / 2` steps.
*/
PSTR_API pstrobj_t *pstrobj_list_get(const pstrobj_t *list, size_t i);

/** Removes item at index `i` in `list` (or dict) and returns it. The caller
    owns the returned item.
*/
PSTR_API pstrobj_t *pstrobj_list_remove(pstrobj_t *list, size_t i);

/** Removes item at index `i` in `list` and frees it.
    Errors: EINVAL.
*/
PSTR_INLINE int pstrobj_list_free(pstrobj_t *list, size_t i) {
    pstrobj_t *obj = pstrobj_list_remove(list, i);
    pstrobj_free(obj);
    return obj ? PSTROBJ_OK : PSTROBJ_EINVAL;
}

/** Finds an item in `dict` with specified `key`. */
PSTR_API pstrobj_t *pstrobj_dict_get(
    const pstrobj_t *dict, const pstring_t *key
);
PSTR_API pstrobj_t *pstrobj_dict_gets(
    const pstrobj_t *dict, const char *key, size_t length
);

/** Appends the detached `item` to `dict` with its previously set key.
    Errors: EINVAL, EOBJECT (not a dict), EEXIST (key already present).
*/
PSTR_API int pstrobj_dict_insert(pstrobj_t *dict, pstrobj_t *item);

/** Returns the item with `key` in `dict`, appending a new null item with a
    copy of the key when there is none.

    ```c
    pstrobj_set_int(pstrobj_dict_puts(dict, "port", 0), 8080);
    ```
    Errors: EINVAL, EOBJECT, ENOMEM.
*/
PSTR_API pstrobj_t *pstrobj_dict_put(pstrobj_t *dict, const pstring_t *key);
PSTR_API pstrobj_t *pstrobj_dict_puts(
    pstrobj_t *dict, const char *key, size_t length
);

/** Removes item with specified key in `dict` and returns it, or NULL if
    there is none. The caller owns the returned item.
*/
PSTR_API pstrobj_t *pstrobj_dict_remove(
    pstrobj_t *dict, const char *key, size_t length
);

/** Removes item with specified key in `dict` and frees it.
    Errors: EINVAL.
*/
PSTR_INLINE int pstrobj_dict_free(
    pstrobj_t *dict, const char *key, size_t length
) {
    pstrobj_t *obj = pstrobj_dict_remove(dict, key, length);
    pstrobj_free(obj);
    return obj ? PSTROBJ_OK : PSTROBJ_EINVAL;
}

/* Internal, for the format loaders: never throw. */

/* Forcefully sets the string or key by dereferencing `str`. */
void pstrobj__set_string(pstrobj_t *obj, pstring_t *str);
void pstrobj__set_key(pstrobj_t *obj, pstring_t *key);

/* Removes the key of a detached object. */
void pstrobj__clear_key(pstrobj_t *obj);

/* Allocates an object without throwing on failure. */
pstrobj_t *pstrobj__new(allocator_t *allocator);

/* Replaces the value of `obj` with a copy of the value of `src`.
   Errors: ENOMEM, ERANGE. */
int pstrobj__assign(pstrobj_t *dst, const pstrobj_t *src);

/* `pstrobj_toml_datetime_parse` with an exact `length`, and
   `pstrobj_toml_datetime_format`. Errors: EINVAL. */
int pstrobj__toml_datetime_parse(
    pstrobj_toml_datetime_t *out, const char *text, size_t length
);
int pstrobj__toml_datetime_format(
    char *buf, const pstrobj_toml_datetime_t *value
);

/* Appends the detached `item` to a list or dict.
   Errors: EINVAL (no key for a dict), EEXIST, EOBJECT. */
int pstrobj__append(pstrobj_t *container, pstrobj_t *item);

#ifdef __cplusplus
}
#endif

#endif
