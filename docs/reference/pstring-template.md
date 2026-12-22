# Text templates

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

- [`PSTRTMPL_MAX_DEPTH`](#pstrtmpl_max_depth) — Deepest nesting of sections and partials while rendering.
- [`pstrtmpl_t`](#pstrtmpl_t) — A compiled template.
- [`pstrtmpl_partial_fn`](#pstrtmpl_partial_fn) — Finds the template for `{{>name}}` and writes it to `*out`.
- [`pstrtmpl_options_t`](#pstrtmpl_options_t) — Options for rendering.
- [`pstrtmpl_compile`](#pstrtmpl_compile) — Compiles the template `src`, which is copied.
- [`pstrtmpl_free`](#pstrtmpl_free) — Frees a template.
- [`pstrtmpl_render`](#pstrtmpl_render) — Writes `tmpl` to `stream` with the values from `data`, which is usually a dict.
- [`pstrtmpl_render_buffer`](#pstrtmpl_render_buffer) — Adds the rendered text to the end of `dst`, like `pstrtmpl_render`.
- [`pstrtmpl_last_error`](#pstrtmpl_last_error) — The message of the last call that failed on this thread, such as `section 'items' is not closed at line 3`, or "" if there is none.

<a id="pstrtmpl_max_depth"></a>

## `PSTRTMPL_MAX_DEPTH`

```c
#define PSTRTMPL_MAX_DEPTH 512
```

Deepest nesting of sections and partials while rendering.

<a id="pstrtmpl_t"></a>

## `pstrtmpl_t`

```c
typedef struct pstrtmpl_t pstrtmpl_t;
```

A compiled template. It doesn't change after it's compiled, so many threads
can render it at the same time.

<a id="pstrtmpl_partial_fn"></a>

## `pstrtmpl_partial_fn`

```c
typedef int(pstrtmpl_partial_fn)(
    const pstrtmpl_t **out, const pstring_t *name, void *user
);
```

Finds the template for `{{>name}}` and writes it to `*out`. It stays owned by
the callback, and has to live until rendering ends. If there is none, leave
`*out` as `NULL` or return `PSTRING_ENOENT`. Any other error stops
rendering and is returned to the caller.

The callback runs every time the tag is rendered, so it should keep the
templates it compiles. `name` comes from the template.

<a id="pstrtmpl_options_t"></a>

## `pstrtmpl_options_t`

```c
typedef struct pstrtmpl_options_t {
    const char *encoding;
    pstrtmpl_partial_fn *partial;
    void *user;
    int strict;
} pstrtmpl_options_t;
```

Options for rendering. Initialize it with `{ 0 }` for the defaults.

**Members**

- `encoding` — Encoding of `{{name}}`, one of those known to `pstrenc`. `NULL` means
  "html", and an empty string writes values as they are.
- `partial` — Finds partials. If it's `NULL`, there are none.
- `user` — Passed to `partial`.
- `strict` — If it's not 0, writing a missing value or partial is an error (ENOENT)
  instead of writing nothing. Sections can still test for missing values.

<a id="pstrtmpl_compile"></a>

## `pstrtmpl_compile`

```c
pstrtmpl_t *pstrtmpl_compile(
    const pstring_t *src, allocator_t *allocator
);
```

Compiles the template `src`, which is copied. The result is allocated with
`allocator`, or the standard one if it's `NULL`, and has to be freed with
[`pstrtmpl_free`](#pstrtmpl_free).

Encodings are looked up now, so register your own before compiling.
Returns `NULL` on failure.

**Errors**

EINVAL (also for a syntax error), ENOMEM, ENOSYS (unknown encoding).

<a id="pstrtmpl_free"></a>

## `pstrtmpl_free`

```c
void pstrtmpl_free(pstrtmpl_t *tmpl);
```

Frees a template. `NULL` is ignored.

<a id="pstrtmpl_render"></a>

## `pstrtmpl_render`

```c
int pstrtmpl_render(
    const pstrtmpl_t *tmpl,
    const pstrobj_t *data,
    const pstrtmpl_options_t *options,
    pf_stream_t *stream
);
```

Writes `tmpl` to `stream` with the values from `data`, which is usually a
dict. `data` can be `NULL` if there are none, and `options` for the defaults.

Numbers are written as in JSON, and TOML dates as RFC 3339 text. Writing a
list, a dict or a pointer is an error. After an error, a part of the text
could already be written; use [`pstrtmpl_render_buffer`](#pstrtmpl_render_buffer) to avoid that.

EOBJECT (a value that isn't text), ERANGE (too deep), errors of encodings,
`partial` and `stream`.

**Errors**

EINVAL, ENOMEM, ENOENT (see `strict`), ENOSYS (unknown encoding),

<a id="pstrtmpl_render_buffer"></a>

## `pstrtmpl_render_buffer`

```c
int pstrtmpl_render_buffer(
    const pstrtmpl_t *tmpl,
    const pstrobj_t *data,
    const pstrtmpl_options_t *options,
    pstring_t *dst
);
```

Adds the rendered text to the end of `dst`, like [`pstrtmpl_render`](#pstrtmpl_render). `data`
must not hold `dst`. On error, `dst` is left unchanged.

<a id="pstrtmpl_last_error"></a>

## `pstrtmpl_last_error`

```c
const char *pstrtmpl_last_error(void);
```

The message of the last call that failed on this thread, such as `section
'items' is not closed at line 3`, or "" if there is none. The cpolyfill
exception carries the same message.

