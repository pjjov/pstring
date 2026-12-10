<!--
Copyright 2025 Predrag Jovanović
SPDX-FileCopyrightText: 2025 Predrag Jovanović
SPDX-License-Identifier: Apache-2.0
-->

# pstring - fully-featured string library for C

**pstring** is a modern string library for C, offering a wide range
of features such as streams, dictionaries, encodings, pattern matching
and much more. Unlike many existing string libraries which strive for
minimalism, **pstring** attempts to provide a complete set of utilities
for dealing with strings in C.

```c
#include <pstring/encoding.h>
#include <pstring/io.h>
#include <pstring/pstring.h>

void example(pf_stream_t *out) {
    pstring_t *str = { 0 };
    pstrnew(&str, "Hi", 0, NULL)

    pstrcats(&str, " , world!", 0);
    pstrrepl(&str, PSTR("Hi"), PSTR("Hello"), 0);

    pstring_t encoded = { 0 };
    pstrenc_base64(&encoded, &str);

    pf_stream_putp(out, &encoded);
    pstrfree(&str);
}
```

## Usage

The `pstring_t` structure describes strings using 4 variables:
- string's character buffer (`pstrbuf`),
- the number of characters inside the buffer (`pstrlen`),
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

String functions are grouped in separate header files, each documented below.

## Documentation

Reference documentation for each module (manual pages are in `docs/manual`):
- [Core types and functions](./docs/reference/pstring-core.md)
- [Searching](./docs/reference/pstring-search.md)
- [Transformations](./docs/reference/pstring-transform.md)
- [Letter casing](./docs/reference/pstring-casing.md)
- [Unicode text](./docs/reference/pstring-unicode.md)
- [Formatting](./docs/reference/pstring-format.md)
- [Encoding and decoding](./docs/reference/pstring-encoding.md)
- [Streams and file I/O](./docs/reference/pstring-io.md)
- [Dynamic objects](./docs/reference/pstring-object.md)
- [Serialization of C values](./docs/reference/pstring-serde.md)
- [Arithmetic expansion](./docs/reference/pstring-eval.md)
- [Filename globbing](./docs/reference/pstring-glob.md)
- [Word expansion](./docs/reference/pstring-wordexp.md)
- [Pattern matching](./docs/reference/pstring-pattern.md)
- [POSIX regex engine](./docs/reference/pstring-pattern-posix.md)
- [PCRE2 engine](./docs/reference/pstring-pattern-pcre2.md)
- [Oniguruma engine](./docs/reference/pstring-pattern-onig.md)

## Building

**pstring** relies on Meson for building:

```sh
meson setup build && cd build
meson install
```

To make the library smaller, some functions can be excluded:

- `-Dunicode_tables=false`: letter casing, normalization and others that need
  Unicode tables.
- `-Dshell=false`: arithmetic evaluation, globbing and word expansion.
- `-Dpattern=false`: pattern matching.

Dynamic objects, serialization and the JSON, XML and TOML formats are in a separate
library, `pstring-serde`. Programs that use `<pstring/object.h>` or
`<pstring/serde.h>` need to link it as well. It can be excluded with
`-Dserde=false`.

## License

See [LICENSE](./LICENSE) file for more information.
