/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#ifndef PSTRING_TEMPLATE_H
#define PSTRING_TEMPLATE_H

/** Module: Text templates

    This module is the `pstring-template` library, which has to be linked in
    addition to `pstring-serde` and `pstring`. It isn't included by
    `<pstring/pstring.h>`.

    A template is compiled once and rendered any number of times with the
    values of a `pstrobj_t`, which can be loaded from JSON, TOML or XML:

    ```c
    pstrtmpl_t *page = pstrtmpl_compile(PSTR("Hi {{name}}!\n"), NULL);
    if (!page || pstrtmpl_render(page, data, NULL, &stream))
        fprintf(stderr, "%s\n", pstrtmpl_last_error());
    pstrtmpl_free(page);
    ```

    The syntax is the one of Mustache, without lambdas and inheritance:

    - `{{name}}` - writes a value, encoded as HTML unless the options say
      otherwise. A missing or null value writes nothing.
    - `{{{name}}}`, `{{&name}}` - writes a value without encoding it.
    - `{{#name}}...{{/name}}` - a section. It's written once for each item of
      a list, and once for any other value that isn't empty. Inside of it, names
      are first looked up in the item or value, then in the sections around it.
    - `{{^name}}...{{/name}}` - written if the value is empty: missing, null,
      false, or a string or list with nothing in it. The number 0 isn't empty.
    - `{{>name}}` - writes another template, found by the `partial` callback.
    - `{{! text }}` - a comment.
    - `{{=<% %>=}}` - changes the delimiters for the rest of the template.

    `{{a.b}}` is the value `b` of the dict `a`, and `{{.}}` the current item. A
    section, comment, partial or delimiter tag that is alone on its line doesn't
    leave an empty line behind. The spaces before such a partial are added to
    each of its lines.

    There are two additions to Mustache:

    - `{{name|url}}` - encodes a value with `pstrenc`, instead of the default
      encoding. More of them are applied from left to right.
    - `-first`, `-last` and `-index` - the position in the innermost list:
      whether the item is the first or the last one, and its index from 0.

    ```
    {{#tags}}<a href="?tag={{name|url}}">{{name}}</a>{{^-last}}, {{/-last}}
    {{/tags}}
    ```

    > An encoding replaces the default one, so in HTML `{{name|json}}` is not
    safe on its own: use `{{name|json|html}}` in an attribute.

    Names can't contain whitespace or `|`. A name that starts like a tag, such
    as `#text` from XML, is written as `{{&#text|html}}`.

    Templates are trusted, like code. Nesting is limited, but a template can
    still write any amount of text.
*/

#ifndef PSTR_API
    #define PSTR_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

/** Deepest nesting of sections and partials while rendering. */
#define PSTRTMPL_MAX_DEPTH 512

/* Forward declarations */
typedef struct allocator_t allocator_t;
typedef struct pstring_t pstring_t;
typedef struct pstrobj_t pstrobj_t;
typedef struct pf_stream_t pf_stream_t;

/** A compiled template. It doesn't change after it's compiled, so many threads
    can render it at the same time.
*/
typedef struct pstrtmpl_t pstrtmpl_t;

/** Finds the template for `{{>name}}` and writes it to `*out`. It stays owned by
    the callback, and has to live until rendering ends. If there is none, leave
    `*out` as `NULL` or return `PSTRING_ENOENT`. Any other error stops
    rendering and is returned to the caller.

    The callback runs every time the tag is rendered, so it should keep the
    templates it compiles. `name` comes from the template.
*/
typedef int(pstrtmpl_partial_fn)(
    const pstrtmpl_t **out, const pstring_t *name, void *user
);

/** Options for rendering. Initialize it with `{ 0 }` for the defaults. */
typedef struct pstrtmpl_options_t {
    /** Encoding of `{{name}}`, one of those known to `pstrenc`. `NULL` means
        "html", and an empty string writes values as they are.
    */
    const char *encoding;
    /** Finds partials. If it's `NULL`, there are none. */
    pstrtmpl_partial_fn *partial;
    /** Passed to `partial`. */
    void *user;
    /** If it's not 0, writing a missing value or partial is an error (ENOENT)
        instead of writing nothing. Sections can still test for missing values.
    */
    int strict;
} pstrtmpl_options_t;

/** Compiles the template `src`, which is copied. The result is allocated with
    `allocator`, or the standard one if it's `NULL`, and has to be freed with
    `pstrtmpl_free`.

    Encodings are looked up now, so register your own before compiling.
    Returns `NULL` on failure.
    Errors: EINVAL (also for a syntax error), ENOMEM, ENOSYS (unknown encoding).
*/
PSTR_API pstrtmpl_t *pstrtmpl_compile(
    const pstring_t *src, allocator_t *allocator
);

/** Frees a template. `NULL` is ignored. */
PSTR_API void pstrtmpl_free(pstrtmpl_t *tmpl);

/** Writes `tmpl` to `stream` with the values from `data`, which is usually a
    dict. `data` can be `NULL` if there are none, and `options` for the defaults.

    Numbers are written as in JSON, and TOML dates as RFC 3339 text. Writing a
    list, a dict or a pointer is an error. After an error, a part of the text
    could already be written; use `pstrtmpl_render_buffer` to avoid that.

    Errors: EINVAL, ENOMEM, ENOENT (see `strict`), ENOSYS (unknown encoding),
    EOBJECT (a value that isn't text), ERANGE (too deep), errors of encodings,
    `partial` and `stream`.
*/
PSTR_API int pstrtmpl_render(
    const pstrtmpl_t *tmpl,
    const pstrobj_t *data,
    const pstrtmpl_options_t *options,
    pf_stream_t *stream
);

/** Adds the rendered text to the end of `dst`, like `pstrtmpl_render`. `data`
    must not hold `dst`. On error, `dst` is left unchanged.
*/
PSTR_API int pstrtmpl_render_buffer(
    const pstrtmpl_t *tmpl,
    const pstrobj_t *data,
    const pstrtmpl_options_t *options,
    pstring_t *dst
);

/** The message of the last call that failed on this thread, such as `section
    'items' is not closed at line 3`, or "" if there is none. The cpolyfill
    exception carries the same message.
*/
PSTR_API const char *pstrtmpl_last_error(void);

#ifdef __cplusplus
}
#endif

#endif /* PSTRING_TEMPLATE_H */
