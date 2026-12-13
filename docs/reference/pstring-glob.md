# Cross-platform filename globbing.

`pstrglob_match` implements POSIX `fnmatch(3)` style matching of a single
name against a pattern (`*`, `?`, `[...]`, and `[!...]`/`[^...]`), with
no filesystem access at all - it's a pure string predicate and behaves
identically on every platform.

`pstrglob` walks a path pattern component by component (splitting on
`/`), listing directories with `<dirent.h>` on POSIX and
`FindFirstFile`/`FindNextFile` on Windows, and matching each component
against the corresponding pattern segment with `pstrglob_match`. Matches
are collected depth-first, so a pattern with multiple wildcard segments
(e.g. `src` then `*` then `*.c`) works the same way it would in a
POSIX shell.

This module can be excluded from the library with the `shell` build option.
In that case, `PSTRING_NO_SHELL` is defined and nothing below is available.

- [`pstrglob_match`](#pstrglob_match) — Tests whether `name` matches the shell-style wildcard `pattern`: - `*` matches any run of characters (including none), - `?` matches exactly one character, - `[abc]` matches one of `a`, `b`, or `c`, - `[a-z]` matches one character in the given range, - `[[:digit:]]` matches one character of the given class, - `[!...]` or `[^...]` matches any character NOT in the set, - `\\x` matches the literal character `x` (unless `PSTRGLOB_NOESCAPE`).
- [`pstrglob`](#pstrglob) — Expands `pattern` into every path that exists on disk and matches it, appending results to `dst` (which follows the same ownership rules as `pstrarray_t` elsewhere in pstring: initialize with `{0}` and free with `pstrarray_free`).
- [`pstrbrace`](#pstrbrace) — Expands shell-style `{a,b,c}` brace notation, appending every resulting combination to `dst` (same ownership rules as `pstrglob`: initialize with `{0}`, free with `pstrarray_free`).

<a id="pstrglob_match"></a>

## `pstrglob_match`

```c
int pstrglob_match(
    const char *pattern, const pstring_t *name, int flags
);
```

Tests whether `name` matches the shell-style wildcard `pattern`:
- `*` matches any run of characters (including none),
- `?` matches exactly one character,
- `[abc]` matches one of `a`, `b`, or `c`,
- `[a-z]` matches one character in the given range,
- `[[:digit:]]` matches one character of the given class,
- `[!...]` or `[^...]` matches any character NOT in the set,
- `\\x` matches the literal character `x` (unless `PSTRGLOB_NOESCAPE`).

Characters are UTF-8, so `?` and sets match all bytes of `š`. Each byte
that is not valid UTF-8 is a separate character. The classes are those of
`<ctype.h>` (`alnum`, `alpha`, `blank`, `cntrl`, `digit`, `graph`, `lower`,
`print`, `punct`, `space`, `upper` and `xdigit`) and only contain ASCII
characters. Normalization is not applied: a letter followed by a combining
accent is two characters.

Unlike `pstrglob`, this function never touches the filesystem, so it
is safe to use as a general-purpose wildcard matcher (e.g. for the
`case` patterns during word expansion).

**Returns**

`PSTRING_TRUE`, `PSTRING_FALSE`, or a negative `pstring_error`.

<a id="pstrglob"></a>

## `pstrglob`

```c
int pstrglob(
    pstrarray_t *dst, const pstring_t *pattern, int flags, allocator_t *alloc
);
```

Expands `pattern` into every path that exists on disk and matches it,
appending results to `dst` (which follows the same ownership rules as
`pstrarray_t` elsewhere in pstring: initialize with `{0}` and free with
`pstrarray_free`). Path components are separated by `/` on every
platform; `\\` is additionally accepted as a separator on Windows.

With `PSTRGLOB_RECURSIVE`, a component that is exactly `**` stands for any
number of nested directories, including none. The components `src`, `**`
and `*.c` match both `src/a.c` and `src/format/json/b.c`. As the last
component, `**` matches all files and directories below. Links to
directories are not followed, and hidden directories are skipped without
`PSTRGLOB_PERIOD`. All results are sorted, even with `PSTRGLOB_NOSORT`.

If no matches are found, returns `PSTRING_ENOENT` unless
`PSTRGLOB_NOCHECK` is set, in which case `pattern` itself is appended
as the sole result.

**Errors**

EINVAL, ENOMEM, ENOENT.

<a id="pstrbrace"></a>

## `pstrbrace`

```c
int pstrbrace(
    pstrarray_t *dst, const pstring_t *pattern, allocator_t *alloc
);
```

Expands shell-style `{a,b,c}` brace notation, appending every
resulting combination to `dst` (same ownership rules as `pstrglob`:
initialize with `{0}`, free with `pstrarray_free`). This is a purely
textual expansion -- it never touches the filesystem and has nothing
to do with `pstrglob_match`'s wildcards:

    "file.{c,h}"     -> ["file.c", "file.h"]
    "a{b,c{d,e}}f"   -> ["abf", "acdf", "acef"]
    "img{01..03}.png"  -> ["img01.png", "img02.png", "img03.png"]
    "{c..a}"           -> ["c", "b", "a"]
    "{0..10..5}"       -> ["0", "5", "10"]

A range consists of two integers or two ASCII letters, optionally
followed by a step. If one of the integers starts with a zero, all of
them are padded to the same width.

A `{...}` group is only expanded if it is a range or contains at least one
top-level comma; otherwise its braces are left as literal characters
(matching the shell convention that `{lonely}` is not a valid brace
expression). `\\{`, `\\}` and `\\,` are literal characters rather
than group/separator syntax. Multiple groups in the same pattern
(adjacent or nested) all expand, and the results are the cross
product of every group's alternatives.

The number of results grows exponentially with the number of groups, so
patterns shouldn't come from an untrusted source.

than 256 groups).

**Errors**

EINVAL, ENOMEM, ERANGE (a range with more than 65536 items, or more

