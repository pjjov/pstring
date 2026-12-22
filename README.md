<!--
Copyright 2025 Predrag Jovanović
SPDX-FileCopyrightText: 2025 Predrag Jovanović
SPDX-License-Identifier: Apache-2.0
-->

# pstring - fully-featured string library for C

**pstring** is a string library for C that tries to be complete rather than
minimal. It starts with growable strings and slices, and adds what C
programs usually rebuild by hand or pull in from several libraries: UTF-8
text, formatting, encodings, streams, pattern matching, shell-style
expansion, and JSON, XML and TOML.

```c
#include <pstring/pstring.h>

int main(void) {
    pstring_t text = { 0 };
    pstring_t encoded = { 0 };

    int rc = pstrcats(&text, "Hi, world!", 0)
        || pstrrepl(&text, PSTR("Hi"), PSTR("Hello"), 0)
        || pstrenc_base64(&encoded, &text)
        || pstrprintf("%P -> %P\n", &text, &encoded);

    pstrfree(&encoded);
    pstrfree(&text);
    return rc; /* prints "Hello, world! -> SGVsbG8sIHdvcmxkIQ==" */
}
```

## Features

- **Strings:** owned strings, slices that point into other memory, and
  short strings stored inline (SSO), all with a pluggable allocator. Lists
  of strings, natural sorting and edit distance are included.
- **Searching and editing:** search, split, tokenize, replace, join, strip,
  pad and indent. Hot loops use SSE2, SSSE3, AVX2 or NEON. With GCC and
  Clang on x86, the best one for the CPU is picked at load time.
- **Unicode:** UTF-8 validation and repair, codepoints and grapheme
  clusters, case mapping and case folding, NFC/NFD normalization, terminal
  width, truncation and word wrapping.
- **Formatting:** `printf` with extensions such as `%P` for pstrings, sized
  integers and inline encoding (`"%!html%s"`), plus your own specifiers.
  Locale-independent number and date parsing.
- **Encodings:** base32, base64 and base64url, hex, URL, JSON, XML and HTML,
  C strings, shell quoting and UTF-16. You can register your own.
- **I/O:** reading and atomically writing whole files, a buffered line
  reader and streams that write into strings.
- **Pattern matching:** one interface (`pstrmatch`, `pstrreplp`,
  `pstrsplitp`) over PCRE2, POSIX regex or Oniguruma, through header-only
  adapters. The library itself links none of them.
- **Shell syntax:** wildcard matching and filesystem globbing (with `**`),
  brace expansion, POSIX word expansion with your own variables, and
  arithmetic evaluation.
- **Serialization** (separate `pstring-serde` library): trees of dynamic
  objects loaded from JSON, XML and TOML and queried with JSON Pointers, and
  C structs saved and loaded through callbacks. Error messages say which
  value was wrong (`/server/port: expected an integer in 1..65535`).
- **Templates** (separate `pstring-template` library): Mustache templates,
  compiled once and rendered with the values of a dynamic object. Values are
  encoded as HTML by default, or with any other encoding (`{{name|url}}`).

## Examples

The [`examples/`](./examples) directory has small programs that use the
library the way an application would. They are built with the library and
run with its tests:

| Example | What it does | Shows |
| ------- | ------------ | ----- |
| [`hello.c`](./examples/hello.c) | A short tour | Owned strings, slices, formatting, both ways to handle errors |
| [`wordfreq.c`](./examples/wordfreq.c) | Counts words in any script and prints a table | Line reader, codepoints, case folding, sorting, padding by width |
| [`codec.c`](./examples/codec.c) | `base64`-like tool for every encoding | Encodings by name, registering an encoding |
| [`grep.c`](./examples/grep.c) | Prints matching lines and highlights matches | Regex adapters, compile errors, replacing with a callback |
| [`expand.c`](./examples/expand.c) | Expands lines as a shell would, with its own variables | Word expansion callbacks, `${...}` operators, arithmetic |
| [`config.c`](./examples/config.c) | Loads, validates and converts a configuration | Struct serialization, enums, arrays, error reports |
| [`query.c`](./examples/query.c) | Prints or converts a JSON, TOML or XML document | Dynamic objects, JSON Pointers, walking a tree |
| [`render.c`](./examples/render.c) | Renders a Mustache template with the values of a document | Templates, loading and keeping partials, error messages |

```sh
meson setup build && meson compile -C build
./build/examples/wordfreq -n 5 examples/data/languages.txt
./build/examples/config examples/data/broken.json
```

## The string model

A `pstring_t` holds a buffer, a length in bytes, a capacity and the
allocator that owns the buffer. Read them with `pstrbuf`, `pstrlen`,
`pstrcap` and `pstrallocator`.

| Kind | Created by | Needs `pstrfree`? |
| ---- | ---------- | ----------------- |
| Owned | `pstring_t s = { 0 }` and any write, `pstrnew`, `pstrdup`, `pstralloc` | Yes |
| Slice | `PSTR("literal")`, `pstrwrap`, `pstrslice`, `pstrrange`, tokens and regex captures | No, but the memory it points to must outlive it |
| Inline (SSO) | Owned strings short enough to fit in the struct (default allocator only) | Yes, like any owned string |

Things to keep in mind:

- Lengths and indices are in bytes. Functions that count characters, such
  as `pstrcount`, `pstrwidth` and `pstrdistance`, say so in their
  documentation.
- Slices are usually not NUL-terminated. `pstrterms` gives you a C string
  when you need one.
- Anything that grows a string can move its buffer. Because of SSO, so can
  copying the `pstring_t` struct, which also moves slices of an inline
  string.
- `PSTR` and `PSTRWRAP` use `sizeof`, so they only work on string literals
  and arrays. Use `pstrwrap` for a `char *`.

Function names follow a pattern: `pstrcat` takes a `pstring_t *`,
`pstrcats` a C string and length (0 means `strlen`), `pstrcatb` a buffer
and length, and `pstrcatc` one character. Functions that write into a
string take it as the first argument.

### Errors

Functions return `PSTRING_OK` (0) or a negative error code
(`PSTRING_ENOMEM`, `PSTRING_EINVAL`, ...), and predicates return
`PSTRING_TRUE` or `PSTRING_FALSE`. Since every error is non-zero, calls can
be chained with `||`, as in the example above.

Errors are also raised as [cpolyfill](https://github.com/pjjov/cpolyfill)
exceptions. They only jump when you open a `PF_TRY` block; otherwise the code
is just returned. See [`examples/hello.c`](./examples/hello.c).

## Documentation

Reference documentation for each module (also installed as man pages,
for example `man 3 pstring-core`):

- [Core types and functions](./docs/reference/pstring-core.md)
- [Searching](./docs/reference/pstring-search.md)
- [Transformations](./docs/reference/pstring-transform.md)
- [Letter casing](./docs/reference/pstring-casing.md)
- [Unicode text](./docs/reference/pstring-unicode.md)
- [Formatting](./docs/reference/pstring-format.md)
- [Packing binary data](./docs/reference/pstring-pack.md)
- [Encoding and decoding](./docs/reference/pstring-encoding.md)
- [Streams and file I/O](./docs/reference/pstring-io.md)
- [Dynamic objects](./docs/reference/pstring-object.md)
- [Serialization of C values](./docs/reference/pstring-serde.md)
- [Templates](./docs/reference/pstring-template.md)
- [Arithmetic expansion](./docs/reference/pstring-eval.md)
- [Filename globbing](./docs/reference/pstring-glob.md)
- [Word expansion](./docs/reference/pstring-wordexp.md)
- [Pattern matching](./docs/reference/pstring-pattern.md)
- [POSIX regex engine](./docs/reference/pstring-pattern-posix.md)
- [PCRE2 engine](./docs/reference/pstring-pattern-pcre2.md)
- [Oniguruma engine](./docs/reference/pstring-pattern-onig.md)

[SKILL.md](./SKILL.md) is a condensed guide to the whole API, written for
coding agents but just as useful to people.

## Building

pstring needs a C11 compiler and [Meson](https://mesonbuild.com). Meson
downloads its dependencies, [cpolyfill](https://github.com/pjjov/cpolyfill)
2.1 or later and [allocator_t](https://github.com/pjjov/allocator_t), if
they aren't installed. `xxhash` is used when it is found.

```sh
meson setup build
meson compile -C build
meson test -C build
meson install -C build
```

### Using it in a project

After installing, use pkg-config:

```sh
cc main.c $(pkg-config --cflags --libs pstring)
```

or Meson, with pstring installed or as a subproject:

```meson
pstring_dep = dependency('pstring')
```

`<pstring/pstring.h>` includes every module of the main library. Dynamic
objects and serialization (`<pstring/object.h>`, `<pstring/serde.h>`) are in
a second library, `pstring-serde`, which you link instead of `pstring`
(it links `pstring` too). Templates (`<pstring/template.h>`) are in a third
one, `pstring-template`, which links both of them.

### Build options

| Option | Default | Effect |
| ------ | ------- | ------ |
| `-Dunicode_tables=false` | `true` | Leaves out letter casing, normalization, graphemes, width and character classes, which need large Unicode tables |
| `-Dshell=false` | `true` | Leaves out arithmetic evaluation, globbing and word expansion |
| `-Dpattern=false` | `true` | Leaves out pattern matching |
| `-Dserde=false` | `true` | Doesn't build `pstring-serde` and `pstring-template` |
| `-Dtemplate=false` | `true` | Doesn't build `pstring-template` |
| `-Dsso_extend=N` | `0` | Adds `N` bytes to every `pstring_t`, so longer strings fit inline |
| `-Dexamples=false` | `true` | Doesn't build the examples |

Options that leave out functions define `PSTRING_NO_UNICODE_TABLES`,
`PSTRING_NO_SHELL` and `PSTRING_NO_PATTERN` for the library and, through
pkg-config and Meson, for programs that use it. `sso_extend` changes the
layout of `pstring_t` and is passed on in the same way.

## License

Apache License 2.0. See the [LICENSE](./LICENSE) file.
