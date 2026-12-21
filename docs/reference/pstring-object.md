# Dynamic object handling and serialization.

This module is a part of the `pstring-serde` library, which has to be linked
in addition to `pstring`. It isn't included by `<pstring/pstring.h>`.

[`pstrobj_t`](#pstrobj_t) represents a dynamically typed object which can be saved to and
loaded from various formats. The whole object is kept in memory.

When a document fails to load, `pserde_last_error()` from
`<pstring/serde.h>` gives the reason and its line, such as `duplicate key
at line 3`. The cpolyfill exception carries the same message.

Loading, saving, cloning, comparing and merging walk the tree recursively
and refuse trees nested deeper than [`PSTROBJ_MAX_DEPTH`](#pstrobj_max_depth) levels (ERANGE, or
EOBJECT for a document that fails to load). [`pstrobj_free`](#pstrobj_free) has no limit.

- [`PSTROBJ_MAX_DEPTH`](#pstrobj_max_depth) — Deepest nesting of lists and dicts that loading and saving accept.
- [`pstrobj_type`](#pstrobj_type) — Types of values held by `pstrobj_t`.
- [`pstrobj_toml_datetime_kind`](#pstrobj_toml_datetime_kind) — Kinds of `pstrobj_toml_datetime_t`, after the four TOML types.
- [`pstrobj_toml_datetime_t`](#pstrobj_toml_datetime_t) — A TOML date, time or date-time.
- [`PSTROBJ_TOML_DATETIME_MAX`](#pstrobj_toml_datetime_max) — Longest text of a `pstrobj_toml_datetime_t`, without the terminator.
- [`pstrobj_t`](#pstrobj_t) — A node of a dynamic object tree.
- [`pstrobj_new`](#pstrobj_new) — Allocates a new object with NULL type.
- [`pstrobj_from_buffer`](#pstrobj_from_buffer) — Loads an object from `source` that is in specified `format`.
- [`pstrobj_from_stream`](#pstrobj_from_stream) — Loads an object in `format` by reading from `stream`.
- [`pstrobj_load_json`](#pstrobj_load_json) — Loads a JSON document (RFC 8259) from `stream`.
- [`pstrobj_load_xml`](#pstrobj_load_xml) — Loads an XML document from `stream`.
- [`pstrobj_load_toml`](#pstrobj_load_toml) — Loads a TOML 1.1 document from `stream` into a dict.
- [`pstrobj_from_path`](#pstrobj_from_path) — Loads an object in `format` by reading from the file at `path`.
- [`pstrobj_to_buffer`](#pstrobj_to_buffer) — Saves an object to `source` in specified `format`.
- [`pstrobj_to_stream`](#pstrobj_to_stream) — Saves an object in `format` by writing to `stream`.
- [`pstrobj_save_json`](#pstrobj_save_json) — Saves `obj` as compact JSON, or indented by `indent` spaces per level.
- [`pstrobj_save_xml`](#pstrobj_save_xml) — Saves `obj` as XML inside a `<root>` element, the reverse of `pstrobj_load_xml`: dict items become elements named after their keys, list items become `<item>` elements, and null becomes an empty element.
- [`pstrobj_save_toml`](#pstrobj_save_toml) — Saves the dict `obj` as a TOML document: first its scalars and arrays as `key = value`, then a `[table]` section for each dict and `[[name]]` sections for each non-empty list that holds only dicts.
- [`pstrobj_free`](#pstrobj_free) — Frees `obj` and everything it holds.
- [`pstrobj_detach`](#pstrobj_detach) — Removes `obj` from the list or dict that holds it, if any, and returns it.
- [`pstrobj_clone`](#pstrobj_clone) — Returns a deep copy of `obj`, including its key, allocated with `allocator` (NULL for the allocator of `obj`).
- [`pstrobj_equal`](#pstrobj_equal) — Compares the values of `a` and `b` deeply; their own keys are ignored.
- [`pstrobj_merge`](#pstrobj_merge) — Applies `patch` to `target` as a JSON Merge Patch (RFC 7386): a dict patch sets each of its keys in `target` recursively and removes the keys whose value is null; any other patch replaces `target` with a copy of itself.
- [`pstrobj_query`](#pstrobj_query) — Finds an object using the JSON Pointer format (RFC 6901).
- [`pstrobj_query_create`](#pstrobj_query_create) — Finds the object at the JSON Pointer `query`, creating what is missing.
- [`pstrobj_count`](#pstrobj_count) — Returns the number of items in a list or dict, and 0 for anything else.
- [`pstrobj_set_*`](#pstrobj_set_) — Following functions set the object's value and type.
- [`pstrobj_set_toml_datetime`](#pstrobj_set_toml_datetime) — Sets a TOML date, time or date-time.
- [`pstrobj_toml_datetime_parse`](#pstrobj_toml_datetime_parse) — Parses `text` as one of the TOML date and time forms into `out`: RFC 3339 with a space allowed for `T`, a lowercase `t` and `z`, and seconds optional (TOML 1.1).
- [`pstrobj_toml_datetime_format`](#pstrobj_toml_datetime_format) — Writes `value` as RFC 3339 text to `buf`, which holds at least `PSTROBJ_TOML_DATETIME_MAX + 1` bytes, and returns its length.
- [`pstrobj_set_pointer`](#pstrobj_set_pointer) — Sets a pointer value.
- [`pstrobj_expect_*`](#pstrobj_expect_) — Following functions return the object's value if `obj` has a matching type.
- [`pstrobj_query_*`](#pstrobj_query_) — Following functions query `obj` for a child and return the child's value if `obj` has a matching type.
- [`pstrobj_get_*`](#pstrobj_get_) — Following functions return the object's value or the default value `def`, depending on the type of `obj`, converting between types if necessary.
- [`pstrobj_copy_string`](#pstrobj_copy_string) — Copies the contents of `str` as the value or key of `obj`.
- [`pstrobj_wrap_string`](#pstrobj_wrap_string) — Wraps the contents of `str` as the value or key of `obj`, without copying.
- [`pstrobj_list_insert`](#pstrobj_list_insert) — Inserts the detached `item` at index `i` inside `list`.
- [`pstrobj_list_push`](#pstrobj_list_push) — Appends the detached `item` to `list`.
- [`pstrobj_list_add`](#pstrobj_list_add) — Appends a new null item to `list` and returns it, to be set in place.
- [`pstrobj_list_get`](#pstrobj_list_get) — Returns the item at index `i` of a list or dict, or NULL past the end.
- [`pstrobj_list_remove`](#pstrobj_list_remove) — Removes item at index `i` in `list` (or dict) and returns it.
- [`pstrobj_list_free`](#pstrobj_list_free) — Removes item at index `i` in `list` and frees it.
- [`pstrobj_dict_get`](#pstrobj_dict_get) — Finds an item in `dict` with specified `key`.
- [`pstrobj_dict_insert`](#pstrobj_dict_insert) — Appends the detached `item` to `dict` with its previously set key.
- [`pstrobj_dict_put`](#pstrobj_dict_put) — Returns the item with `key` in `dict`, appending a new null item with a copy of the key when there is none.
- [`pstrobj_dict_remove`](#pstrobj_dict_remove) — Removes item with specified key in `dict` and returns it, or NULL if there is none.
- [`pstrobj_dict_free`](#pstrobj_dict_free) — Removes item with specified key in `dict` and frees it.

<a id="pstrobj_max_depth"></a>

## `PSTROBJ_MAX_DEPTH`

```c
#define PSTROBJ_MAX_DEPTH 512
```

Deepest nesting of lists and dicts that loading and saving accept.

<a id="pstrobj_type"></a>

## `pstrobj_type`

```c
enum pstrobj_type {
    PSTROBJ_NULL,
    PSTROBJ_BOOL,
    PSTROBJ_LONG,
    PSTROBJ_ULONG,
    PSTROBJ_DOUBLE,
    PSTROBJ_STRING,
    PSTROBJ_LIST,
    PSTROBJ_DICT,
    PSTROBJ_POINTER,
    PSTROBJ_TOML_DATETIME,
};
```

Types of values held by [`pstrobj_t`](#pstrobj_t).

**Values**

- `PSTROBJ_ULONG` — An integer larger than `INT64_MAX`. The others are `PSTROBJ_LONG`.
- `PSTROBJ_TOML_DATETIME` — A TOML date, time or date-time, in `as.toml_datetime`.

<a id="pstrobj_toml_datetime_kind"></a>

## `pstrobj_toml_datetime_kind`

```c
enum pstrobj_toml_datetime_kind {
    PSTROBJ_TOML_OFFSET_DATETIME,
    PSTROBJ_TOML_LOCAL_DATETIME,
    PSTROBJ_TOML_LOCAL_DATE,
    PSTROBJ_TOML_LOCAL_TIME,
};
```

Kinds of [`pstrobj_toml_datetime_t`](#pstrobj_toml_datetime_t), after the four TOML types.

**Values**

- `PSTROBJ_TOML_OFFSET_DATETIME` — `1979-05-27T07:32:00Z` or `1979-05-27T00:32:00-07:00`.
- `PSTROBJ_TOML_LOCAL_DATETIME` — `1979-05-27T07:32:00`.
- `PSTROBJ_TOML_LOCAL_DATE` — `1979-05-27`.
- `PSTROBJ_TOML_LOCAL_TIME` — `07:32:00`.

<a id="pstrobj_toml_datetime_t"></a>

## `pstrobj_toml_datetime_t`

```c
typedef struct pstrobj_toml_datetime_t {
    int16_t year;
    uint8_t month, day;
    uint8_t hour, minute, second;
    uint8_t kind;
    int16_t offset;
    uint32_t nanosecond;
} pstrobj_toml_datetime_t;
```

A TOML date, time or date-time. The fields that `kind` doesn't use are
0: a local date has no time, a local time has no date, and only an offset
date-time has an offset.

**Members**

- `year` — 0 to 9999.
- `month` — 1 to 12, and 1 to the length of the month.
- `day` — 1 to 12, and 1 to the length of the month.
- `hour` — 0 to 23, 0 to 59, and 0 to 60 (a leap second).
- `minute` — 0 to 23, 0 to 59, and 0 to 60 (a leap second).
- `second` — 0 to 23, 0 to 59, and 0 to 60 (a leap second).
- `kind` — A [`pstrobj_toml_datetime_kind`](#pstrobj_toml_datetime_kind).
- `offset` — Minutes east of UTC, -1439 to 1439. `Z` is 0.
- `nanosecond` — Fraction of the second, 0 to 999999999.

<a id="pstrobj_toml_datetime_max"></a>

## `PSTROBJ_TOML_DATETIME_MAX`

```c
#define PSTROBJ_TOML_DATETIME_MAX 35
```

Longest text of a [`pstrobj_toml_datetime_t`](#pstrobj_toml_datetime_t), without the terminator.

<a id="pstrobj_t"></a>

## `pstrobj_t`

```c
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
```

A node of a dynamic object tree.

The fields are read-only: change a node only through the `pstrobj_*`
functions. `child` is the first item of a list or dict, `next` and `prev`
link its siblings in insertion order, and `parent` is the list or dict
that holds it (NULL for a detached object, which its owner must free).

<a id="pstrobj_new"></a>

## `pstrobj_new`

```c
pstrobj_t *pstrobj_new(allocator_t *allocator);
```

Allocates a new object with NULL type.

<a id="pstrobj_from_buffer"></a>

## `pstrobj_from_buffer`

```c
pstrobj_t *pstrobj_from_buffer(
    const char *format, const pstring_t *source, allocator_t *allocator
);
```

Loads an object from `source` that is in specified `format`.

<a id="pstrobj_from_stream"></a>

## `pstrobj_from_stream`

```c
pstrobj_t *pstrobj_from_stream(
    const char *format, pf_stream_t *stream, allocator_t *allocator
);
```

Loads an object in `format` by reading from `stream`.

<a id="pstrobj_load_json"></a>

## `pstrobj_load_json`

```c
pstrobj_t *pstrobj_load_json(
    pf_stream_t *stream, allocator_t *allocator
);
```

Loads a JSON document (RFC 8259) from `stream`. Integers that fit
in neither `int64_t` nor `uint64_t` become doubles, and duplicate keys fail.

**Errors**

EINVAL, ENOMEM, EOBJECT (invalid or too deeply nested).

<a id="pstrobj_load_xml"></a>

## `pstrobj_load_xml`

```c
pstrobj_t *pstrobj_load_xml(
    pf_stream_t *stream, allocator_t *allocator
);
```

Loads an XML document from `stream`. The content of the root element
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

**Errors**

EINVAL, ENOMEM, EOBJECT (invalid or too deeply nested).

<a id="pstrobj_load_toml"></a>

## `pstrobj_load_toml`

```c
pstrobj_t *pstrobj_load_toml(
    pf_stream_t *stream, allocator_t *allocator
);
```

Loads a TOML 1.1 document from `stream` into a dict. Integers become
`PSTROBJ_LONG`, floats `PSTROBJ_DOUBLE` (`inf` and `nan` included), and
dates and times `PSTROBJ_TOML_DATETIME`. Arrays of tables are lists of
dicts. A table defined twice, a key that repeats, an integer outside
`int64_t` and invalid UTF-8 fail.

**Errors**

EINVAL, ENOMEM, EIO, EOBJECT (invalid or too deeply nested).

<a id="pstrobj_from_path"></a>

## `pstrobj_from_path`

```c
pstrobj_t *pstrobj_from_path(
    const char *format, const char *path, allocator_t *allocator
);
```

Loads an object in `format` by reading from the file at `path`.

<a id="pstrobj_to_buffer"></a>

## `pstrobj_to_buffer`

```c
int pstrobj_to_buffer(
    const pstrobj_t *obj, const char *format, pstring_t *source
);
```

Saves an object to `source` in specified `format`.

<a id="pstrobj_to_stream"></a>

## `pstrobj_to_stream`

```c
int pstrobj_to_stream(
    const pstrobj_t *obj, const char *format, pf_stream_t *stream
);
```

Saves an object in `format` by writing to `stream`. Saving a pointer
value gives EINVAL, and a value the format can't represent gives EDOM,
such as an infinity or NaN in JSON and XML.

**Errors**

EINVAL, ENOSYS (unknown format), EDOM, ERANGE (too deep), EIO.

<a id="pstrobj_save_json"></a>

## `pstrobj_save_json`

```c
int pstrobj_save_json(const pstrobj_t *obj, pf_stream_t *stream);
int pstrobj_save_json_pretty(
    const pstrobj_t *obj, pf_stream_t *stream, int indent
);
```

Saves `obj` as compact JSON, or indented by `indent` spaces per level.

**Errors**

EINVAL, EDOM, ERANGE, EIO.

<a id="pstrobj_save_xml"></a>

## `pstrobj_save_xml`

```c
int pstrobj_save_xml(const pstrobj_t *obj, pf_stream_t *stream);
int pstrobj_save_xml_pretty(
    const pstrobj_t *obj, pf_stream_t *stream, int indent
);
```

Saves `obj` as XML inside a `<root>` element, the reverse of
[`pstrobj_load_xml`](#pstrobj_load_xml): dict items become elements named after their keys,
list items become `<item>` elements, and null becomes an empty element.
In a dict, a scalar under an `@name` key becomes an attribute and a
scalar under `#text` becomes text. Keys that aren't valid XML names are
written as `<field key="...">`.

Not everything survives a round trip: an empty string, list or dict
reads back as null, a string such as `"12"` or `"true"` reads back as a
number or bool, and a dict holding only `#text` reads back as its text.

**Errors**

EINVAL, EDOM, ERANGE, EIO.

<a id="pstrobj_save_toml"></a>

## `pstrobj_save_toml`

```c
int pstrobj_save_toml(const pstrobj_t *obj, pf_stream_t *stream);
```

Saves the dict `obj` as a TOML document: first its scalars and arrays
as `key = value`, then a `[table]` section for each dict and `[[name]]`
sections for each non-empty list that holds only dicts. Dicts and lists
inside arrays are written inline. A dict item that is null is left out,
as TOML has no null.

The root must be a dict, and a null in a list or an integer larger
than `INT64_MAX` can't be saved (EDOM).

**Errors**

EINVAL, EDOM, ERANGE, EIO.

<a id="pstrobj_free"></a>

## `pstrobj_free`

```c
void pstrobj_free(pstrobj_t *obj);
```

Frees `obj` and everything it holds. An object that is still inside a
list or dict is removed from it first.

<a id="pstrobj_detach"></a>

## `pstrobj_detach`

```c
pstrobj_t *pstrobj_detach(pstrobj_t *obj);
```

Removes `obj` from the list or dict that holds it, if any, and returns it.
The caller owns the returned object.

<a id="pstrobj_clone"></a>

## `pstrobj_clone`

```c
pstrobj_t *pstrobj_clone(const pstrobj_t *obj, allocator_t *allocator);
```

Returns a deep copy of `obj`, including its key, allocated with
`allocator` (NULL for the allocator of `obj`). Wrapped strings are copied.
A pointer value is copied as a pointer.

**Errors**

EINVAL, ENOMEM, ERANGE.

<a id="pstrobj_equal"></a>

## `pstrobj_equal`

```c
int pstrobj_equal(const pstrobj_t *a, const pstrobj_t *b);
```

Compares the values of `a` and `b` deeply; their own keys are ignored.
Dicts are equal when they hold the same keys with equal values, in any
order. Integers and doubles compare by numeric value. TOML date-times
compare field by field, so the same instant at two offsets differs.

<a id="pstrobj_merge"></a>

## `pstrobj_merge`

```c
int pstrobj_merge(pstrobj_t *target, const pstrobj_t *patch);
```

Applies `patch` to `target` as a JSON Merge Patch (RFC 7386): a dict patch
sets each of its keys in `target` recursively and removes the keys whose
value is null; any other patch replaces `target` with a copy of itself.
`patch` is not modified and must not belong to the tree of `target`.

```c
// target {"a":1,"b":{"c":2}}, patch {"a":null,"b":{"d":3}}
pstrobj_merge(target, patch); // target {"b":{"c":2,"d":3}}
```

**Errors**

EINVAL, ENOMEM, ERANGE.

<a id="pstrobj_query"></a>

## `pstrobj_query`

```c
pstrobj_t *pstrobj_query(const pstrobj_t *obj, const char *query);
void *pstrobj_query_value(const pstrobj_t *obj, const char *query);
```

Finds an object using the JSON Pointer format (RFC 6901). As an
extension, `-` refers to the last item of a list.

Like with `strchr`, the result is not `const` even if `obj` is. This is the
same for all functions that return a part of an object.

<a id="pstrobj_query_create"></a>

## `pstrobj_query_create`

```c
pstrobj_t *pstrobj_query_create(pstrobj_t *obj, const char *query);
```

Finds the object at the JSON Pointer `query`, creating what is missing.
A missing dict key is added with a null value, a null object on the way
becomes a dict, and `-` or the index one past the last item appends a new
item to a list. Objects created before a failure are kept.

```c
pstrobj_set_int(pstrobj_query_create(config, "/server/port"), 8080);
```

**Errors**

EINVAL, ENOMEM, ENOENT (a scalar or index in the way).

<a id="pstrobj_count"></a>

## `pstrobj_count`

```c
size_t pstrobj_count(const pstrobj_t *obj);
```

Returns the number of items in a list or dict, and 0 for anything else.

<a id="pstrobj_set_"></a>

## `pstrobj_set_*`

```c
int pstrobj_set_null(pstrobj_t *obj);
int pstrobj_set_bool(pstrobj_t *obj, char value);
int pstrobj_set_int(pstrobj_t *obj, int value);
int pstrobj_set_long(pstrobj_t *obj, long value);
int pstrobj_set_int64(pstrobj_t *obj, int64_t value);
int pstrobj_set_uint64(pstrobj_t *obj, uint64_t value);
int pstrobj_set_float(pstrobj_t *obj, float value);
int pstrobj_set_double(pstrobj_t *obj, double value);
int pstrobj_set_list(pstrobj_t *obj);
int pstrobj_set_dict(pstrobj_t *obj);
```

Following functions set the object's value and type. The previous value
is released first: a list or dict loses all of its items, so
`pstrobj_set_list` and `pstrobj_set_dict` always leave an empty container.

**Errors**

EINVAL, ENOMEM.

<a id="pstrobj_set_toml_datetime"></a>

## `pstrobj_set_toml_datetime`

```c
int pstrobj_set_toml_datetime(
    pstrobj_t *obj, const pstrobj_toml_datetime_t *value
);
```

Sets a TOML date, time or date-time. The fields that `value->kind`
doesn't use are stored as 0.

```c
pstrobj_toml_datetime_t date = { 1979, 5, 27 };
date.kind = PSTROBJ_TOML_LOCAL_DATE;
pstrobj_set_toml_datetime(obj, &date);
```

**Errors**

EINVAL (NULL, or a field out of range for its kind).

<a id="pstrobj_toml_datetime_parse"></a>

## `pstrobj_toml_datetime_parse`

```c
int pstrobj_toml_datetime_parse(
    pstrobj_toml_datetime_t *out, const char *text, size_t length
);
```

Parses `text` as one of the TOML date and time forms into `out`: RFC
3339 with a space allowed for `T`, a lowercase `t` and `z`, and seconds
optional (TOML 1.1). Digits past nanoseconds are dropped.

**Errors**

EINVAL.

<a id="pstrobj_toml_datetime_format"></a>

## `pstrobj_toml_datetime_format`

```c
int pstrobj_toml_datetime_format(
    char *buf, const pstrobj_toml_datetime_t *value
);
```

Writes `value` as RFC 3339 text to `buf`, which holds at least
`PSTROBJ_TOML_DATETIME_MAX + 1` bytes, and returns its length. An offset
of 0 is written as `Z`, and the fraction without trailing zeros.
JSON and XML save a TOML date-time as this text, in a string.

**Errors**

EINVAL (an invalid value).

<a id="pstrobj_set_pointer"></a>

## `pstrobj_set_pointer`

```c
int pstrobj_set_pointer(pstrobj_t *obj, void *value);
```

Sets a pointer value. The object does not own it: freeing the object
leaves the pointer alone. Saving an object with a pointer fails.

**Errors**

EINVAL.

<a id="pstrobj_expect_"></a>

## `pstrobj_expect_*`

```c
void pstrobj_expect_null(const pstrobj_t *obj, int *status);
int pstrobj_expect_bool(const pstrobj_t *obj, int *status);
int pstrobj_expect_int(const pstrobj_t *obj, int *status);
long pstrobj_expect_long(const pstrobj_t *obj, int *status);
int64_t pstrobj_expect_int64(const pstrobj_t *obj, int *status);
uint64_t pstrobj_expect_uint64(const pstrobj_t *obj, int *status);
float pstrobj_expect_float(const pstrobj_t *obj, int *status);
double pstrobj_expect_double(const pstrobj_t *obj, int *status);
const char *pstrobj_expect_string(const pstrobj_t *obj, int *status);
pstring_t *pstrobj_expect_pstring(const pstrobj_t *obj, int *status);
pstrobj_t *pstrobj_expect_list(const pstrobj_t *obj, int *status);
pstrobj_t *pstrobj_expect_dict(const pstrobj_t *obj, int *status);
void *pstrobj_expect_pointer(const pstrobj_t *obj, int *status);
const pstrobj_toml_datetime_t *pstrobj_expect_toml_datetime(
    const pstrobj_t *obj, int *status
);
```

Following functions return the object's value if `obj` has a matching type.
Otherwise a default value is returned and `status` is set to an error code.
`status` is left unchanged on success.

Numbers convert between integer and floating point types when no
information is lost: `2.0` is a valid integer, `2.5` is not (EINVAL), and
an integer outside the range of the requested type gives ERANGE.

<a id="pstrobj_query_"></a>

## `pstrobj_query_*`

```c
#define PSTROBJ__IMPL_QUERY(NAME, TYPE)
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
#undef PSTROBJ__IMPL_QUERY;
```

Following functions query `obj` for a child and return the child's value
if `obj` has a matching type. Otherwise a default value is returned and
`status` is set to an error code.

<a id="pstrobj_get_"></a>

## `pstrobj_get_*`

```c
int pstrobj_get_int(const pstrobj_t *obj, int def);
long pstrobj_get_long(const pstrobj_t *obj, long def);
int64_t pstrobj_get_int64(const pstrobj_t *obj, int64_t def);
uint64_t pstrobj_get_uint64(const pstrobj_t *obj, uint64_t def);
float pstrobj_get_float(const pstrobj_t *obj, float def);
double pstrobj_get_double(const pstrobj_t *obj, double def);
int pstrobj_get_bool(const pstrobj_t *obj, int def);
const char *pstrobj_get_string(const pstrobj_t *obj, const char *def);
```

Following functions return the object's value or the default value `def`,
depending on the type of `obj`, converting between types if necessary.

<a id="pstrobj_copy_string"></a>

## `pstrobj_copy_string`

```c
int pstrobj_copy_string(pstrobj_t *obj, const char *str, size_t len);
int pstrobj_copy_pstring(pstrobj_t *obj, const pstring_t *str);
int pstrobj_copy_key(pstrobj_t *obj, const pstring_t *str);
int pstrobj_copy_keys(pstrobj_t *obj, const char *str, size_t len);
```

Copies the contents of `str` as the value or key of `obj`.

Changing the key of an item inside a dict fails with EEXIST when another
item already has that key.

**Errors**

EINVAL, ENOMEM, EEXIST.

<a id="pstrobj_wrap_string"></a>

## `pstrobj_wrap_string`

```c
int pstrobj_wrap_string(pstrobj_t *obj, const char *str, size_t len);
int pstrobj_wrap_pstring(pstrobj_t *obj, const pstring_t *str);
int pstrobj_wrap_key(pstrobj_t *obj, const pstring_t *str);
int pstrobj_wrap_keys(pstrobj_t *obj, const char *str, size_t len);
```

Wraps the contents of `str` as the value or key of `obj`, without copying.
`str` must outlive the object.

**Errors**

EINVAL, ENOMEM, EEXIST.

<a id="pstrobj_list_insert"></a>

## `pstrobj_list_insert`

```c
int pstrobj_list_insert(pstrobj_t *list, pstrobj_t *item, size_t i);
```

Inserts the detached `item` at index `i` inside `list`. `i` may be the
number of items, which appends.
list), ERANGE (`i` past the end).

**Errors**

EINVAL (`item` is in a container or holds `list`), EOBJECT (not a

<a id="pstrobj_list_push"></a>

## `pstrobj_list_push`

```c
int pstrobj_list_push(pstrobj_t *list, pstrobj_t *item);
```

Appends the detached `item` to `list`.

**Errors**

EINVAL, EOBJECT.

<a id="pstrobj_list_add"></a>

## `pstrobj_list_add`

```c
pstrobj_t *pstrobj_list_add(pstrobj_t *list);
```

Appends a new null item to `list` and returns it, to be set in place.

```c
pstrobj_copy_string(pstrobj_list_add(list), "item", 0);
```

**Errors**

EINVAL, EOBJECT, ENOMEM.

<a id="pstrobj_list_get"></a>

## `pstrobj_list_get`

```c
pstrobj_t *pstrobj_list_get(const pstrobj_t *list, size_t i);
```

Returns the item at index `i` of a list or dict, or NULL past the end.
Items are linked, so this takes up to `count / 2` steps.

<a id="pstrobj_list_remove"></a>

## `pstrobj_list_remove`

```c
pstrobj_t *pstrobj_list_remove(pstrobj_t *list, size_t i);
```

Removes item at index `i` in `list` (or dict) and returns it. The caller
owns the returned item.

<a id="pstrobj_list_free"></a>

## `pstrobj_list_free`

```c
PSTR_INLINE int pstrobj_list_free(pstrobj_t *list, size_t i);
```

Removes item at index `i` in `list` and frees it.

**Errors**

EINVAL.

<a id="pstrobj_dict_get"></a>

## `pstrobj_dict_get`

```c
pstrobj_t *pstrobj_dict_get(
    const pstrobj_t *dict, const pstring_t *key
);
pstrobj_t *pstrobj_dict_gets(
    const pstrobj_t *dict, const char *key, size_t length
);
```

Finds an item in `dict` with specified `key`.

<a id="pstrobj_dict_insert"></a>

## `pstrobj_dict_insert`

```c
int pstrobj_dict_insert(pstrobj_t *dict, pstrobj_t *item);
```

Appends the detached `item` to `dict` with its previously set key.

**Errors**

EINVAL, EOBJECT (not a dict), EEXIST (key already present).

<a id="pstrobj_dict_put"></a>

## `pstrobj_dict_put`

```c
pstrobj_t *pstrobj_dict_put(pstrobj_t *dict, const pstring_t *key);
pstrobj_t *pstrobj_dict_puts(
    pstrobj_t *dict, const char *key, size_t length
);
```

Returns the item with `key` in `dict`, appending a new null item with a
copy of the key when there is none.

```c
pstrobj_set_int(pstrobj_dict_puts(dict, "port", 0), 8080);
```

**Errors**

EINVAL, EOBJECT, ENOMEM.

<a id="pstrobj_dict_remove"></a>

## `pstrobj_dict_remove`

```c
pstrobj_t *pstrobj_dict_remove(
    pstrobj_t *dict, const char *key, size_t length
);
```

Removes item with specified key in `dict` and returns it, or NULL if
there is none. The caller owns the returned item.

<a id="pstrobj_dict_free"></a>

## `pstrobj_dict_free`

```c
PSTR_INLINE int pstrobj_dict_free(
    pstrobj_t *dict, const char *key, size_t length
);
```

Removes item with specified key in `dict` and frees it.

**Errors**

EINVAL.

