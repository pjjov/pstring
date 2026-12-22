---
name: pstring
description: Write, review or debug C code that uses the pstring library (pstring_t, pstr* functions, #include <pstring/...>). Covers ownership of owned strings, slices and SSO, error handling, streams, formatting, encodings, pattern matching, globbing and word expansion. Use it whenever code includes a pstring header or calls a pstr* function.
---

<!--
SPDX-FileCopyrightText: 2026 Предраг Јовановић
SPDX-License-Identifier: Apache-2.0
-->

# Using pstring

pstring is a C string library built on `allocator_t` and cpolyfill 2.x.
Read the reference page of the module you use in `docs/reference/` (or the
header in `include/pstring/`) before calling an unfamiliar function: each
declaration documents its arguments and its `Errors:`.

## Linking

```meson
pstring_dep = dependency('pstring')   # installed, or subprojects/pstring.wrap
```

```sh
cc main.c $(pkg-config --cflags --libs pstring)
```

`#include <pstring/pstring.h>` brings in every module of this library, or
include only what you use: `core`, `search`, `transform`, `casing`, `unicode`,
`format`, `encoding`, `io`, `pack`, `eval`, `glob`, `wordexp`, `pattern`.

The `object` and `serde` modules are in a second library, `pstring-serde`. To
use them, include `<pstring/object.h>` or `<pstring/serde.h>` and link
`pstring-serde` in the same way, which also links `pstring`. The `template`
module (`<pstring/template.h>`) is in a third one, `pstring-template`, which links
both.

The headers also work in C++11. There, `PSTR(x)` is only valid until the end of
the full expression, so use it for arguments and `PSTRWRAP(x)` for variables.

`PSTRING_VERSION_NUMBER` is the version of the headers (`20000` for 2.0.0), and
`pstrversion()` that of the library.

## The string model

A `pstring_t` is a buffer, a length, a capacity and an allocator. Read it
only through the accessors: `pstrbuf`, `pstrlen`, `pstrcap`, `pstrend`,
`pstrget`, `pstrallocator`.

| Kind | Created by | Free with `pstrfree`? |
| ---- | ---------- | --------------------- |
| Owned | `{ 0 }` then any write, `pstrnew`, `pstrdup`, `pstralloc` | Yes, always |
| Slice | `pstrwrap`, `pstrslice`, `pstrrange`, `PSTRWRAP`, `PSTR`, captures and tokens | No; the memory it points to must outlive it |
| SSO | An owned string short enough to live inside the struct (default allocator only) | Yes, like any owned string |

Rules that prevent most bugs:

- **Zero-initialize** every `pstring_t` you will write to:
  `pstring_t s = { 0 };`.
- **`pstrbuf` is not always NUL-terminated.** Slices usually are not. To get
  a C string, use `pstrterms(str, buf, size)`, which returns `buf` or the
  string's own buffer. Use its return value, not `buf`. `pstrterm`
  allocates instead.
- **Pointers from `pstrbuf`/`pstrend` are invalidated** by anything that
  can grow the string. Because of SSO, they are also invalidated by moving
  or copying the `pstring_t` struct. Slices and captures of an SSO string
  point into the struct itself.
- **`PSTRWRAP(x)` / `PSTR(x)` use `sizeof`**, so they only work on string
  literals and `char` arrays, never on a `char *`. For pointers use
  `pstrwrap(&s, ptr, 0, 0)`.
- A length of `0` means "call `strlen`" in `pstrnew`, `pstrwrap`, `pstrcats`,
  `pstrequals` and the other `s`-suffixed functions. Use the `b` variants
  (`pstrnewb`, `pstrwrapb`, `pstrcatb`, `pstrequalb`, ...) for a computed length,
  where 0 must mean empty.
- A `NULL` allocator means the standard allocator.

## Naming

`pstr<verb>` takes `pstring_t *` arguments. A suffix changes the argument
kind:

- `s`: `const char *` plus length
- `c`: one `char`
- `b`: buffer plus length, where 0 means nothing
- `p`: a pattern string, or a `pstring_t *` in `pstrprefixp` and `pstrsuffixp`,
  where the plain name takes a C string

Examples: `pstrcat`, `pstrcats`, `pstrcatc`, `pstrcatb`, `pstrrepl`,
`pstrrepls`, `pstrsplitp`. An `r` prefix means "from the right":
`pstrrchr`, `pstrrcat` (prepend). Output arguments come first.

## Errors

- Functions return `int`: `PSTRING_OK` (0) or a negative `PSTRING_E*` code
  (`EINVAL`, `ENOMEM`, `ENOENT`, `EIO`, `ERANGE`, `ENOSYS`, `EENCODE`,
  `EDECODE`, `EOBJECT`, ...).
- Predicates (`pstrequal`, `pstrequals`, `pstrmatch`, `pstrglob_match`, ...)
  return `PSTRING_TRUE`/`PSTRING_FALSE`. `pstrmatch` can also return a
  negative error, so compare it with `== PSTRING_TRUE`, not as a boolean.
- Functions returning pointers return `NULL` on error.
- Check every call that can allocate; `if (rc) goto fail;` is the usual
  pattern.
- Errors are also thrown as cpolyfill exceptions, module
  `PSTRING_EXCEPTION`. They only jump if you opened a try block, otherwise
  the code is just returned:

```c
#include <cpolyfill/exception.h>

PF_TRY(pf_exception_thread_stack(), PSTRING_EXCEPTION, 0) {
    pstrcats(&s, text, 0);
} PF_CATCH(e) {
    fprintf(stderr, "%s: %s\n", e->func, e->msg ? e->msg : "error");
} PF_TRY_END;
```

Do not `return`, `break` or `goto` out of the `PF_TRY` block. Locals
changed inside it and read in `PF_CATCH` must be `volatile`.

## Recipes

```c
pstring_t s = { 0 };
int rc = pstrcats(&s, "Hi, world!", 0)
    || pstrrepl(&s, PSTR("Hi"), PSTR("Hello"), 0)     /* 0 = replace all */
    || pstrfmt(&s, " %P has %Us bytes", PSTR("it"), pstrlen(&s));
if (rc) { pstrfree(&s); return rc; }
pstrfree(&s);
```

- **Compare:** `pstrequal(a, b)`, `pstrequals(a, "lit", 0)`, `pstrcmp`,
  `pstrprefix(a, "lit", 0)` and `pstrsuffix`, with `b` variants for buffers
  and `p` variants for pstrings.
- **Compare protocol names** (headers, schemes, tokens):
  `pstrcaseequal_ascii(a, b)`, or `pstrcaseequals_ascii` and
  `pstrcaseequalb_ascii`. They only ignore the case of ASCII letters.
  `pstrcaseequal` follows Unicode, where the Kelvin sign equals `k`.
- **Search:** `pstrchr`, `pstrstr`, `pstrspn`, `pstrpbrk` and their `r`
  forms. `pstrstrcount` counts occurrences of a substring.
- **Tokenize:** `pstrsplit` and `pstrsplits` step through tokens. Start with
  `pstring_t tok = { 0 }` and loop while they return `PSTRING_OK`. Tokens are
  slices. Empty ones are kept, so `",a"` has two; `pstrtok` skips them.
- **Lists:** start with `pstrarray_t list = { 0 }` and release it with
  `pstrarray_free`. `pstrarray_add(s)` copies a string, `pstrarray_push` takes
  ownership of it, and `pstrarray_split` adds slices of the source. See also
  `pstrarray_find` and `pstrarray_sort(&list, cmp)` (`NULL` = `pstrcmp`).
  `pstrnatcmp` and `pstrnatcasecmp` sort numbers by value (`file2` before
  `file10`).
- **Shorten a slice:** `pstrldrop(&s, n)` removes `n` bytes from the start,
  `pstrrdrop(&s, n)` from the end. `pstrcut` also works on owned strings.
- **Edit:** `pstrinsert`, `pstrremove`, `pstrjoin`, `pstrjoinsep`,
  `pstrrepeat`, `pstrstrip`, `pstrindent`, `pstrdedent`.
  `pstrstripfn(&s, pstrcode_isspace)` strips the characters that pass a
  test, such as Unicode spaces.
- **Parse numbers** (`<pstring/format.h>`): `pstrtoint64(&n, &s, NULL, 10)`,
  `pstrtouint64` and `pstrtodouble(&d, &s, NULL)` work on slices and ignore the
  locale. With `NULL` the whole string must be a number; pass a `size_t *` to
  allow text after it. Spaces are not skipped.
- **Parse dates:** `pstrptime(&tm, &offset, &s, NULL, "%FT%T%z")` reads what
  `pstrftime` writes, with the locale-independent specifiers (English
  names). The `%z` offset goes to `offset` (seconds east of UTC), as
  `struct tm` has no portable field for it.
- **Letter case** (UTF-8, locale independent):
  - `pstrtolower`, `pstrtoupper`, `pstrcapitalize` and `pstrcasefold` convert
    in place. The length can change, and slices write to the memory they
    point to, so never pass `PSTR("literal")`.
  - `pstrcaseequal(s)`, `pstrcasecmp(s)` and `pstrcasestr` ignore case without
    allocating. `pstrcasestr` returns the match as a slice in `out`.
- **Unicode:** lengths and indices count bytes, and `pstrchr` and the `c`
  functions take one byte. Character sets (`pstrstrip`, `pstrspn`,
  `pstrpbrk`, `pstrtok`), `pstrdistance` and `${#NAME}` in word expansion
  work on whole UTF-8 characters, so `pstrstrip(&s, "«»")` is fine. For
  text, also use these:
  - `pstrisutf8` checks and `pstrfixutf8` repairs input.
  - `pstrutf8_feed(&state, &chunk)` checks text that arrives in chunks. Start
    with `pstrutf8_t state = { 0 }`, stop when it returns `PSTRING_FALSE`, and
    check `pstrutf8_done(&state)` at the end.
  - `pstrnextcode(&chr, &s, &code)` and `pstrnextgrapheme(&chr, &s)` step
    through `s`, and `pstrprevcode` and `pstrprevgrapheme` step back from its
    end. Start with `pstring_t chr = { 0 }` and loop while they return
    `PSTRING_OK`.
  - `pstrcount` counts codepoints; `pstrtruncate` limits bytes without
    splitting one.
  - `pstrwidth` measures terminal columns. Align with `pstrlpad`, `pstrrpad`
    and `pstrpad`, since `%10s` pads by bytes. `pstrtruncwidth` shortens to a
    width and `pstrwordwrap` breaks lines at one.
  - `pstrcode_isalpha`, `pstrcode_isspace` and others classify codepoints.
  - `pstrnormalize(&s, PSTR_NFC)` (or `PSTR_NFD`) normalizes in place, so
    that equivalent text compares equal; `pstrisnormalized` checks. Like the
    case conversions, it writes to the memory of slices.
- **Format** (appends):
  - `pstrfmt(dst, fmt, ...)` takes printf formats plus:
    - `%P` a `pstring_t *`
    - `%D` a `strftime` format and a `struct tm *`
    - `%Ib`/`%Ub`, `%Iw`, `%Id`, `%Iq`, `%Im`, `%Ip`, `%IP`/`%Us` sized
      integers
    - `%!enc` encodes the next conversion, e.g. `"%!html%P"`, or
      `"%!*%s"` with the encoding name as an argument
  - `%J` saves a value as compact JSON: pass a `pserde_fn` and a pointer
    to the value (see `<pstring/serde.h>`, needs `pstring-serde`).
  - `pstrfmt_register('V', fn)` adds a specifier for your own type; `fn` takes
    its arguments with `va_arg(args->list, type)`.
  - `pstrprintf` and `pstrerrorf` write to stdout and stderr.
- **Encode or decode** (appends to `dst`):
  - by function: `pstrenc_<name>(dst, src)` and `pstrdec_<name>(dst, src)`
  - by name: `pstrenc(dst, src, "base64")` and `pstrdec(dst, src, "base64")`
  - names: `base32`, `base64`, `base64url`, `base64url-nopad` (for JWT), `cstring`, `hex`, `html`, `json`,
    `shell`, `url`, `xml`, and those added with `pstrenc_register`; plus the
    functions `pstrenc_utf8` and `pstrenc_utf16`.
  - `pstrenc_url` is for one component. For a whole path, list the characters
    to keep besides letters and digits:
    `pstrenc_url_safe(&url, &path, "/-._~!$&'()*+,;=:@")`.
  - `pstrdec_base64_strict` only accepts the canonical encoding, with padding.
  - Quote arguments of shell commands with `shell`:
    `pstrfmt(&cmd, "rm -- %!shell%P", &path)`.
- **Pack binary records** (`<pstring/pack.h>`, like Python's `struct`):
  - `pstrpack(&dst, ">BH4xI/s", type, id, &body)` appends and
    `pstrunpack(&src, NULL, ">BH4xI/s", &type, &id, &body)` reads. With `NULL`
    all of `src` must match; pass a `size_t *` to get the bytes read instead.
    `PSTRING_ENODATA` means that more data is needed.
  - The byte order (`<`, `>`, `!` or `=`) is required, and nothing is aligned.
    Items: `x` padding, `bBhHiIqQ` integers of 1, 2, 4 and 8 bytes, `?`, `f`,
    `d`, `16s` fixed field, `H/s` string after its length, `*s` the rest.
  - Unlike Python, `4I` takes one pointer to an array, also when packing, and
    a string that is too long is `ERANGE`. Strings are `pstring_t *`, and
    unpacked ones are slices of `src`.
  - Arguments must have the exact type: cast to `(uint64_t)` for `Q`, and
    unpack `H` into a `uint16_t`, not an `int`.
- **Files:** `pstrreadall(&s, path)` appends a file's content;
  `pstrwriteall(&s, path)` writes one, and `pstrwriteatomic` replaces it only
  if everything was written. `pstrgetline(&line, &stream)` reads lines until
  `ENOENT`, one byte at a time. For many lines use `pstrreader_t`
  (`pstrreader_init`, `pstrreader_getline`, `pstrreader_free`): it reads
  ahead in blocks and returns each line as a slice of its buffer, valid
  until the next call.

### Streams (`<pstring/io.h>`, `<cpolyfill/io.h>`)

`pf_stream_t` is cpolyfill's generic byte stream.

```c
pf_stream_t st;
if (pf_stream_pstring(&st, &s))          /* cursor starts at the end of s */
    return PSTRING_ENOMEM;
pf_stream_seek(&st, 0, SEEK_SET);
pstrfprintf(&st, "%P\n", PSTR("x"));     /* pstring formatting on any stream */
pf_stream_close(&st);                    /* required: frees the stream, not s */
```

- `pf_stream_putp(stream, str)` writes a pstring.
- `pf_stream_read` and `pf_stream_write` return a signed count, negative on
  error. Writes may be partial, so prefer `pf_stream_write_all`.
- `pf_stream_printf` returns the number of bytes written, not 0.
- Use `pf_stream_from_file(&st, stdout, false)` for stdio, and
  `pf_stream_fopen` for paths.

### Dynamic objects (`<pstring/object.h>`)

- **Parse** JSON, XML or TOML into a tree with `pstrobj_from_buffer(format, &s,
  alloc)`, `pstrobj_from_path` or `pstrobj_from_stream`. Free the tree with
  `pstrobj_free`. TOML dates and times are `PSTROBJ_TOML_DATETIME` values
  (`pstrobj_expect_toml_datetime`), and TOML has no null: saving leaves out
  null dict items.
- **Query** it with `pstrobj_query`, `pstrobj_dict_get(s)` and
  `pstrobj_expect_*`/`pstrobj_get_*`.
- **Write** it back with `pstrobj_to_buffer` or `pstrobj_to_stream`.

### Serializing structs (`<pstring/serde.h>`)

- Write one `pserde_fn` per struct; the same callback saves, loads and
  releases it. Chain field functions with `||`:
  `return pserde_pstring(s, "host", &v->host) || pserde_int(s, "port",
  &v->port);`
- Run it with `pserde_save`/`pserde_load(format, stream, fn, &value)`
  (`"json"`, `"xml"`, `"toml"`), or `pserde_save_obj`/`pserde_load_obj` for a
  `pstrobj_t` tree. The `_buffer` and `_path` forms, such as
  `pserde_save_buffer("json", &s, fn, &value)`, need no stream. Free what loading allocated with
  `pserde_release(fn, &value, alloc)`.
- Set defaults before loading: absent keys keep their values. Unknown keys
  are errors; take them with `pserde_skip` or keep them with `pserde_rest`.
- On failure, `pserde_last_error()` gives the first message with its JSON
  Pointer. For options (`indent`, `allow_unknown`, ...) use `pserde_init`,
  `pserde_run` and `pserde_free`.
- Arrays loaded by `pserde_array` must start NULL or come from the
  allocator; never point them at a static array.

### Templates (`<pstring/template.h>`)

```c
pstrtmpl_t *t = pstrtmpl_compile(&src, NULL);     /* NULL on a syntax error */
int rc = pstrtmpl_render_buffer(t, data, NULL, &out);   /* data: pstrobj_t * */
if (rc) fprintf(stderr, "%s\n", pstrtmpl_last_error());
pstrtmpl_free(t);
```

- The syntax is Mustache without lambdas and inheritance, plus
  `{{name|encoding}}` and `{{-first}}`, `{{-last}}`, `{{-index}}` (from 0) in
  lists. There are no expressions: compute values before rendering.
- `{{name}}` is encoded as HTML. For other output set `encoding` in
  `pstrtmpl_options_t`, to `""` for plain text. `{{name|json}}` replaces the
  HTML encoding; in an attribute use `{{name|json|html}}`.
- Compile once and reuse: a compiled template can be shared by threads.
- `{{>name}}` calls the `partial` callback on every use, so keep the compiled
  partials. They stay owned by the callback.
- Missing values write nothing, unless `strict` is set.

### Pattern matching (`<pstring/pattern.h>`)

The library ships no regex engine. Include an adapter and register it once
at startup:

```c
#include <pstring/pattern.h>
#include <pstring/pattern/pcre2.h>   /* or posix.h, onig.h; link that engine */

pstrexpr_register_pcre2(NULL);       /* registers "pcre", and "re" if unset */

pstrarray_t caps = { 0 };
if (pstrmatch("pcre/(\\w+)@(\\w+)/i", &s, &caps) == PSTRING_TRUE) {
    pstring_t *user = &caps.items[1];   /* slices into s */
}
pstrarray_free(&caps);
```

- A pattern is `<prefix><delim><body><delim><flags>`, for example
  `"re/a+/i"` or `"/a+/"` (an empty prefix means `re`).
- Bracket delimiters nest: `"re{a{2}}"`.
- `pstrsplitp`, `pstrreplp` and `pstriterp` operate on all matches.
- To reuse a pattern, compile it once with `pstrexpr_compile` and free it
  with `pstrexpr_free`. `pstrexpr_compile_error` never throws and reports
  the message and offset of a bad pattern in a `pstrexpr_error_t`.
- `pstrexpr_match_at` searches from a byte offset; anchors and look-behinds
  still see the text before it.
- `pstrreplp_with` and `pstrexpr_repl_with` call a function that appends
  each replacement to the output, instead of expanding a `$1` template.
- `pstrexpr_group(expr, "name")` returns the index of a named group, or
  `PSTRING_ENOENT`.
- A group that did not participate is distinct from an empty match: test
  it with `pstrexpr_isset`.

### Globbing, expansion, arithmetic

- `pstrglob_match(pattern, &name, flags)` matches a name; `pstrglob`
  expands against the file system. `PSTRGLOB_RECURSIVE` enables `**`, and
  `PSTRGLOB_NOCASE` ignores the case of ASCII letters.
- `pstrbrace` expands `{a,b}` braces and `{01..10}` ranges. The number of
  results can be exponential, so limit untrusted input.
- `pstrexpand` does POSIX shell word expansion: tilde, `$VAR`, `$(cmd)`,
  arithmetic and splitting. `$(cmd)` fails with `PSTREXPAND_CMDSUB` unless you
  pass `PSTREXPAND_CMD`; never do that for untrusted input. Supply your own
  callbacks with `pstrexpand_with`.
- `pstreval` evaluates an arithmetic expression.

## Build-time options

Define these when building pstring itself, not in your own code:

- With GCC and Clang on x86, the SIMD path (SSE2, SSSE3 or AVX2) is chosen
  for the CPU when the library is loaded. `PSTRING_NO_DISPATCH` makes the
  compiler flags decide instead, as with other compilers.
- `PSTRING_NO_AVX`, `PSTRING_NO_SSE`, `PSTRING_NO_SSSE3` and `PSTRING_NO_NEON`
  disable the SIMD paths.
- `PSTREXPR_SINGLE_THREADED` drops the locks in the pattern module.
- `PSTRING_SKIP_NULL_CHECKS` removes the NULL checks in inline accessors.

The Meson option `-Dunicode_tables=false` makes the library about 130 KB
smaller by leaving out `<pstring/casing.h>`, graphemes, width, padding,
character classes and normalization. Those functions are then not declared, and
`PSTRING_NO_UNICODE_TABLES` is defined through pkg-config and Meson.

The Meson options `-Dshell=false` (`eval`, `glob` and `wordexp`) and
`-Dpattern=false` leave out whole modules in the same way, and define
`PSTRING_NO_SHELL` and `PSTRING_NO_PATTERN`.

The Meson option `-Dserde=false` leaves out the `pstring-serde` and
`pstring-template` libraries, and `-Dtemplate=false` only the second one.

The Meson option `-Dsso_extend=N` adds `N` bytes to every `pstring_t`, to store
longer strings inline. Never define `PSTRING_SSO_EXTEND` by hand: it changes the
layout of `pstring_t`, so the library and your code have to agree on it. It is
also defined through pkg-config and Meson.
