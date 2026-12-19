/*  pstring - fully-featured string library for C

    Copyright 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#ifndef PSTRING_SERDE_H
#define PSTRING_SERDE_H

/** Module: Serialization of C values through callbacks.

    This module is a part of the `pstring-serde` library, which has to be linked
    in addition to `pstring`. It isn't included by `<pstring/pstring.h>`.

    A `pserde_fn` describes the fields of one C struct, and the same callback
    saves, loads and releases it:

    | Mode | The callback runs | A field function | Returns |
    | ---- | ---- | ---- | ---- |
    | save | once | writes its key and value | false |
    | load | once per key, then once more at the end | reads the value if the key is its name | true when it took the key |
    | release | once | frees what loading allocated | false |

    Because a field function returns true only when it takes the pending key,
    a callback can chain them with `||` or test each one with `if`. While
    saving, every field returns false, so the whole chain runs and keys are
    written in the order of the callback.

    Field functions never throw and never return error codes. Errors are
    recorded in the `pserde_t`, with the JSON Pointer of the value
    (`/server/port: expected an integer in 1..65535`), and a run returns the
    first one. Loading continues after an invalid value or unknown key, so a
    document reports all of its mistakes at once; syntax errors, running out
    of memory and every error while saving stop the run.

    ```c
    struct server { pstring_t host; int port; int mode; };
    struct config { struct server server; int *ports; size_t nports; };

    static const pstrenum_t modes[] = { { "http", 0 }, { "https", 1 }, { 0 } };

    static int server_fields(pserde_t *s, void *user) {
        struct server *v = user;

        if (pserde_end(s)) { // loading: every key has been seen
            pserde_require(s, "host");
            return 0;
        }

        return pserde_pstring(s, "host", &v->host)
            || pserde_int_range(s, "port", 1, 65535, &v->port)
            || pserde_enum(s, "mode", modes, &v->mode);
    }

    static int config_fields(pserde_t *s, void *user) {
        struct config *c = user;

        return pserde_object(s, "server", server_fields, &c->server)
            || pserde_array(s, "ports", (void **)&c->ports, &c->nports,
                            sizeof(int), pserde_item_int)
            || pserde_skip(s, "legacy"); // accepted and ignored
    }

    struct config cfg = { .server = { PSTRWRAP("localhost"), 80, 0 } };

    if (pserde_load("json", stream, config_fields, &cfg))
        fprintf(stderr, "%s\n", pserde_last_error());
    pserde_save("json", out, config_fields, &cfg);
    pserde_release(config_fields, &cfg, NULL);
    ```

    Keys follow the naming of `pstrobj_load_xml`: in XML, `"@id"` is an
    attribute and `"#text"` the text of an element; in JSON both are plain
    keys. The `"obj"` backend (`pserde_save_obj`, `pserde_load_obj`) saves to
    and loads from a `pstrobj_t` tree, which allows overlays: load defaults,
    apply a patch with `pstrobj_merge`, then load the struct from the result.

    JSON is read token by token, without building a tree. XML and TOML are
    loaded into a `pstrobj_t` first, and saved from one. TOML has no null:
    saving leaves out a null value or an unset `pserde_any`, and a TOML
    date or time loads into a string field as its text. XML is untyped, so with it a
    string field also takes a number or bool as its text, and null (an empty
    element) is an empty string, list or object.
*/

#ifndef PSTR_INLINE
    #define PSTR_INLINE static inline
#endif

#ifndef PSTR_API
    #define PSTR_API
#endif

#include <pstring/core.h>

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Forward declarations */
typedef struct allocator_t allocator_t;
typedef struct pf_stream_t pf_stream_t;
typedef struct pstrobj_t pstrobj_t;
typedef struct pserde_t pserde_t;
typedef struct pserde_format_t pserde_format_t;
struct pserde__impl;

enum pserde_mode {
    PSERDE_SAVE,
    PSERDE_LOAD,
    PSERDE_RELEASE,
};

/** A name for an int value, for `pserde_enum` and `pserde_flags`. A table
    ends with a NULL name. The layout is the one of cpolyfill's
    `pf_option_enum_t`, so a table of either type can be cast to the other.
*/
typedef struct pstrenum_t {
    const char *name;
    int value;
} pstrenum_t;

/** Describes the fields of an object (a struct), or a single value for
    `pserde_value`, list items and `pserde_run_value`. An object callback
    runs once when saving and releasing, and once per key and then at the
    end when loading. The return value is ignored unless it is negative: an
    error code, which stops the run.
*/
typedef int (*pserde_fn)(pserde_t *s, void *value);

/** Handles item `index` of a list for `pserde_list`. */
typedef int (*pserde_item_fn)(pserde_t *s, size_t index, void *user);

/** Receives every error of a run: its code, the JSON Pointer of the value
    and the message without the path.
*/
typedef void (*pserde_error_fn)(
    pserde_t *s, int code, const char *path, const char *message, void *user
);

/** The state of one run. Initialize it with `pserde_init`, set the options,
    run it once and free it with `pserde_free`.
*/
struct pserde_t {
    /* Options, set between init and run. */
    allocator_t *allocator; /* for loaded strings, arrays and trees */
    bool allow_unknown;     /* load: skip unknown keys instead of failing */
    bool allow_null;        /* load: null leaves a scalar unchanged */
    int indent;             /* save: spaces per level, 0 for compact */
    int max_depth;          /* nesting limit, PSTROBJ_MAX_DEPTH by default */
    FILE *err;              /* where every message goes; NULL: nowhere */

    /* Results, after the run. */
    bool failed;
    int error;         /* the code of the first error */
    pstring_t message; /* the first message, with its path */

    /* For the hooks of a format. */
    pf_stream_t *stream;
    void *format_data;

    /* Private. */
    struct pserde__impl *impl;
};

/** Saves `value`, described by `fn`, in `format` ("json", "xml" or a
    registered format) to `stream`.
    Errors: EINVAL, ENOSYS (unknown format), ENOMEM, EIO, EDOM (infinity or
    NaN), ERANGE (too deep).
*/
PSTR_API int pserde_save(
    const char *format, pf_stream_t *stream, pserde_fn fn, const void *value
);

/** Loads `value`, described by `fn`, from a `format` document in `stream`.
    Fields that don't appear keep their values, so set the defaults first.
    On failure, `value` may be partly loaded: `pserde_release` frees what was
    loaded.
    Errors: EINVAL (invalid values or unknown keys), ENOSYS, EOBJECT
    (syntax), ENOMEM, EIO.
*/
PSTR_API int pserde_load(
    const char *format, pf_stream_t *stream, pserde_fn fn, void *value
);

/** Saves `value` in `format` to the end of the string `out`, which is left
    unchanged on failure, or loads it from the document in `in`.

    ```c
    pserde_save_buffer("json", &str, config_fields, &cfg);
    pserde_load_buffer("json", &str, config_fields, &cfg);
    ```
    Errors: the errors of `pserde_save` and `pserde_load`.
*/
PSTR_API int pserde_save_buffer(
    const char *format, pstring_t *out, pserde_fn fn, const void *value
);
PSTR_API int pserde_load_buffer(
    const char *format, const pstring_t *in, pserde_fn fn, void *value
);

/** Saves `value` in `format` to the file at `path`, replacing it, or loads it
    from there. The file is only opened after `value` was saved in memory, so an
    invalid value doesn't change it.
    Errors: the errors of `pserde_save` and `pserde_load`, ENOENT, other negated
    POSIX error codes.
*/
PSTR_API int pserde_save_path(
    const char *format, const char *path, pserde_fn fn, const void *value
);
PSTR_API int pserde_load_path(
    const char *format, const char *path, pserde_fn fn, void *value
);

/** Saves `value` into the object `out`, replacing its value but not its
    key, or loads it from the tree `in`.
    Errors: EINVAL, ENOMEM, ERANGE (too deep).
*/
PSTR_API int pserde_save_obj(pstrobj_t *out, pserde_fn fn, const void *value);
PSTR_API int pserde_load_obj(const pstrobj_t *in, pserde_fn fn, void *value);

/** Frees what loading allocated in `value`: owned strings, arrays and trees.
    Arrays must come from `allocator`. Pointers are set to NULL, counts to 0
    and owned strings to empty strings; slices are left alone.
    Errors: EINVAL.
*/
PSTR_API int pserde_release(pserde_fn fn, void *value, allocator_t *allocator);

/** The message of the last failed run or init on this thread, or "". */
PSTR_API const char *pserde_last_error(void);

/** Initializes `s` for one run in `mode` (`PSERDE_SAVE`, `PSERDE_LOAD` or
    `PSERDE_RELEASE`) with `format`, or with a `pstrobj_t` tree for
    `pserde_init_obj`: saving replaces the value of `obj`, loading reads it.
    Releasing needs neither a format nor a stream. Set the options, run it
    and free it:

    ```c
    pserde_t s;
    pserde_init(&s, "json", PSERDE_SAVE, stream);
    s.indent = 2;
    rc = pserde_run(&s, config_fields, &cfg);
    pserde_free(&s);
    ```
    Errors: EINVAL, ENOSYS (unknown format, or one that can't do `mode`),
    ENOMEM.
*/
PSTR_API int pserde_init(
    pserde_t *s, const char *format, int mode, pf_stream_t *stream
);
PSTR_API int pserde_init_obj(pserde_t *s, int mode, pstrobj_t *obj);
PSTR_API int pserde_init_format(
    pserde_t *s, const pserde_format_t *format, int mode, pf_stream_t *stream
);

/** Frees the state and message of `s`. */
PSTR_API void pserde_free(pserde_t *s);

/** Runs `fn` on the root object. `pserde_run_value` runs a value callback
    instead, for a root that is not an object. A `pserde_t` runs once.
    Errors: EINVAL, the errors of `pserde_save` or `pserde_load`.
*/
PSTR_API int pserde_run(pserde_t *s, pserde_fn fn, void *value);
PSTR_API int pserde_run_value(pserde_t *s, pserde_fn fn, void *value);

/** Sets a function that receives every error of the run. */
PSTR_API void pserde_set_error_fn(pserde_t *s, pserde_error_fn fn, void *user);

/** The mode of the run. */
PSTR_API bool pserde_saving(const pserde_t *s);
PSTR_API bool pserde_loading(const pserde_t *s);
PSTR_API bool pserde_releasing(const pserde_t *s);

/** Loading: whether this is the last call of an object callback, after all
    keys. Use it to check required keys, derive fields or validate
    combinations. Field functions do nothing in this call.
*/
PSTR_API bool pserde_end(const pserde_t *s);

/** Loading: the key waiting to be taken, or NULL. Lets a callback handle
    keys it doesn't know in advance (a map): take it with any field
    function, naming it with this key.

    ```c
    static int env_fields(pserde_t *s, void *user) {
        struct env *e = user;
        if (pserde_saving(s)) {
            for (size_t i = 0; i < e->count; i++)
                pserde_pstring(s, pstrbuf(&e->names[i]), &e->values[i]);
            return 0;
        }
        const pstring_t *key = pserde_key(s);
        return key && pserde_pstring(s, pstrbuf(key), env_add(e, key));
    }
    ```
*/
PSTR_API const pstring_t *pserde_key(const pserde_t *s);

/** Loading: the type of the pending value (`PSTROBJ_NULL` ...
    `PSTROBJ_DICT`), to accept several shapes for one key, or -1 when no
    value is pending.
*/
PSTR_API int pserde_type(const pserde_t *s);

/** The JSON Pointer of the current value, as used in messages. Valid until
    the next call. */
PSTR_API const char *pserde_path(pserde_t *s);

/** Records an error at the current path: EINVAL for `pserde_error`, `code`
    for `pserde_fail`. The run fails. While loading, later field functions
    keep going after EINVAL; any other code, and any error while saving,
    stops the run and later field functions do nothing.
*/
PSTR_API void pserde_error(pserde_t *s, const char *fmt, ...);
PSTR_API void pserde_verror(pserde_t *s, const char *fmt, va_list args);
PSTR_API void pserde_fail(pserde_t *s, int code, const char *fmt, ...);

/** Loading, inside `pserde_end`: whether `name` was taken in this object.
    `pserde_require` also reports `missing key "name"` when it wasn't. Both
    return true in other modes.
*/
PSTR_API bool pserde_seen(const pserde_t *s, const char *name);
PSTR_API bool pserde_require(pserde_t *s, const char *name);

/** Scalars. Integers must fit the target type, and `_range` also checks
    bounds. A number is accepted for an integer only without a fraction.
    All values of `pserde_uint64` can be saved and loaded.

    Like every field function, these name their key with `name`, and `NULL`
    stands for the value itself, which is what a value callback (a list
    item or a root value) uses. While loading, each returns true when it
    took the pending key, even when the value was invalid: the error is
    recorded and the key counts as handled. While saving or releasing, each
    returns false.
*/
PSTR_API bool pserde_bool(pserde_t *s, const char *name, bool *value);
PSTR_API bool pserde_int(pserde_t *s, const char *name, int *value);
PSTR_API bool pserde_int_range(
    pserde_t *s, const char *name, int min, int max, int *value
);
PSTR_API bool pserde_long(pserde_t *s, const char *name, long *value);
PSTR_API bool pserde_int64(pserde_t *s, const char *name, int64_t *value);
PSTR_API bool pserde_int64_range(
    pserde_t *s, const char *name, int64_t min, int64_t max, int64_t *value
);
PSTR_API bool pserde_size(pserde_t *s, const char *name, size_t *value);
PSTR_API bool pserde_int8(pserde_t *s, const char *name, int8_t *value);
PSTR_API bool pserde_int16(pserde_t *s, const char *name, int16_t *value);
PSTR_API bool pserde_int32(pserde_t *s, const char *name, int32_t *value);
PSTR_API bool pserde_uint8(pserde_t *s, const char *name, uint8_t *value);
PSTR_API bool pserde_uint16(pserde_t *s, const char *name, uint16_t *value);
PSTR_API bool pserde_uint32(pserde_t *s, const char *name, uint32_t *value);
PSTR_API bool pserde_uint64(pserde_t *s, const char *name, uint64_t *value);
PSTR_API bool pserde_float(pserde_t *s, const char *name, float *value);
PSTR_API bool pserde_double(pserde_t *s, const char *name, double *value);

/** A string. Loading replaces it with a new string from the `allocator` of
    the run, and frees the old one if it was owned. A string already from
    that allocator is reused, and so is every owned string if `allocator` is
    NULL. A slice, such as a wrapped default, is never written to.
    Releasing frees an owned string. A TOML date-time loads as its RFC 3339
    text.
*/
PSTR_API bool pserde_pstring(pserde_t *s, const char *name, pstring_t *value);

/** A string in a fixed array of `size` bytes, always NUL-terminated. A
    longer string is an error.
*/
PSTR_API bool pserde_buffer(
    pserde_t *s, const char *name, char *buffer, size_t size
);

/** An int stored as one of the names in `values`. `pserde_flags` stores
    OR-ed values as a list of names, and every bit must have a name.
*/
PSTR_API bool pserde_enum(
    pserde_t *s, const char *name, const pstrenum_t *values, int *value
);
PSTR_API bool pserde_flags(
    pserde_t *s, const char *name, const pstrenum_t *values, int *value
);

/** A nested object described by `fn`. */
PSTR_API bool pserde_object(
    pserde_t *s, const char *name, pserde_fn fn, void *value
);

/** A value handled by `fn`, which uses unnamed field functions. This is how
    a type gets a custom encoding (a time as text, a struct as a list).

    ```c
    static int time_value(pserde_t *s, void *user) {
        time_t *t = user;
        char buf[32] = "";
        if (pserde_saving(s))
            strftime(buf, sizeof(buf), "%FT%TZ", gmtime(t));
        if (pserde_buffer(s, NULL, buf, sizeof(buf)) && !parse_iso(buf, t))
            pserde_error(s, "expected a time");
        return 0;
    }
    ... || pserde_value(s, "created", time_value, &v->created) || ...
    ```
*/
PSTR_API bool pserde_value(
    pserde_t *s, const char *name, pserde_fn fn, void *value
);

/** A list in a growable array: `*items` holds `*count` elements of `size`
    bytes, each handled by the value callback `fn`. A loaded list replaces
    the array: the old items are released, and new items start zeroed.
    Loading reallocates `*items` with the allocator, so it must be NULL or
    come from it. Releasing frees the array.

    `pserde_fixed` uses a caller array of `capacity` elements, and more
    items are an error. Releasing releases the items and sets `*count` to 0.
*/
PSTR_API bool pserde_array(
    pserde_t *s,
    const char *name,
    void **items,
    size_t *count,
    size_t size,
    pserde_fn fn
);
PSTR_API bool pserde_fixed(
    pserde_t *s,
    const char *name,
    void *items,
    size_t *count,
    size_t capacity,
    size_t size,
    pserde_fn fn
);

/** A list in any container: `fn(s, index, user)` handles item `index`
    with unnamed field functions. Saving and releasing call it for 0 to
    `*count - 1`, and releasing then sets `*count` to 0. Loading calls it
    as the items arrive, with `*count` the number of items so far, and
    leaves the total in `*count`.
*/
PSTR_API bool pserde_list(
    pserde_t *s, const char *name, size_t *count, pserde_item_fn fn, void *user
);

/** Value callbacks for arrays of scalars, for `pserde_array`. */
PSTR_API int pserde_item_bool(pserde_t *s, void *item);
PSTR_API int pserde_item_int(pserde_t *s, void *item);
PSTR_API int pserde_item_int64(pserde_t *s, void *item);
PSTR_API int pserde_item_double(pserde_t *s, void *item);
PSTR_API int pserde_item_pstring(pserde_t *s, void *item);

/** A subtree kept as a dynamic object. Loading sets `*value` to a new tree,
    freeing the old one. Saving writes `*value`, or null for NULL.
    Releasing frees it.
*/
PSTR_API bool pserde_any(pserde_t *s, const char *name, pstrobj_t **value);

/** Loading: takes any key, so call it last. It adds the key and value to
    the dict `*rest`, created on the first key. Saving writes the items of
    `*rest` as keys of the object, and releasing frees it. Unknown keys
    survive a load and a save.
*/
PSTR_API bool pserde_rest(pserde_t *s, pstrobj_t **rest);

/** Loading: takes the key `name` and ignores its value (renamed or retired
    keys). Saving writes nothing.
*/
PSTR_API bool pserde_skip(pserde_t *s, const char *name);

/** Saving: writes null under `name`. Loading: takes `name` only if its
    value is null. Together with `pserde_type`, this handles optional
    values.
*/
PSTR_API bool pserde_null(pserde_t *s, const char *name);

/** Tokens of the reader of a format. */
enum pserde_token {
    PSERDE_TOKEN_END, /* end of input */
    PSERDE_TOKEN_BEGIN_DICT,
    PSERDE_TOKEN_BEGIN_LIST,
    PSERDE_TOKEN_CLOSE,  /* of the innermost dict or list */
    PSERDE_TOKEN_KEY,    /* text in `key` */
    PSERDE_TOKEN_SCALAR, /* type and value in `scalar` */
};

/** Format flags. */
enum pserde_format_flag {
    /** Scalars are text: a string field takes any scalar as its text, and
        null is an empty string, list or object. */
    PSERDE_FORMAT_TEXT = 1,
};

/** One token from a reader. Before each `read`, `key` and `scalar` point
    to storage of the serializer that the reader may fill; it may also
    point them to its own storage. Either stays valid until the next token.
*/
typedef struct pserde_scan_t {
    int token;
    pstring_t *key;
    pstrobj_t *scalar;
} pserde_scan_t;

/** A format: a writer of events and a reader of tokens, or `load` and
    `save` for whole `pstrobj_t` trees. A format whose `read` is NULL is
    loaded into a tree with `load` and read from there; one whose `begin` is
    NULL is saved by building a tree and calling `save`.

    Hooks return 0 or a negative error code, and must not throw. The
    streaming hooks find the stream, options and their own state in the
    `pserde_t`, and may report a detailed message with `pserde_fail` before
    returning its code.
*/
struct pserde_format_t {
    const char *name;
    int flags;

    /* State in `s->format_data`, for the streaming hooks. */
    int (*open)(pserde_t *s);
    void (*close)(pserde_t *s);

    /* Writer: `kind` is PSTROBJ_DICT or PSTROBJ_LIST. An integer is either a
       PSTROBJ_LONG or, if it's larger than INT64_MAX, a PSTROBJ_ULONG. */
    int (*begin)(pserde_t *s, int kind);
    int (*end)(pserde_t *s, int kind);
    int (*key)(pserde_t *s, const pstring_t *key);
    int (*scalar)(pserde_t *s, const pstrobj_t *value);

    /* Reader: a syntax error is EOBJECT. */
    int (*read)(pserde_t *s, pserde_scan_t *token);

    /* Whole trees. `load` reads `s->stream` into a tree allocated with
       `s->allocator`, and may report where a syntax error is with
       `pserde_fail`, as in "syntax error at line 3". */
    int (*load)(pserde_t *s, pstrobj_t **out);
    int (*save)(const pstrobj_t *obj, pf_stream_t *stream, int indent);
};

/** Makes `format` available by name to every function that takes one,
    `pstrobj_from_stream` and `pstrobj_to_stream` included. A registered
    name replaces a built-in one. Register formats before other threads
    use them: the registry has no lock. `format` must outlive its use.
    Errors: EINVAL, ENOMEM (too many formats).
*/
PSTR_API int pserde_register(const pserde_format_t *format);

/** Finds a format by name, or returns NULL. */
PSTR_API const pserde_format_t *pserde_find_format(const char *name);

#ifdef __cplusplus
}
#endif

#endif /* PSTRING_SERDE_H */
