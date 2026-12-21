# String transformation functions

This module provides function for inserting, removing and replacing
parts of the string.

If `length` is `0`, functions ending with `s` ([`pstrcats`](#pstrcat)) use `strlen` to
calculate it. In the ones ending with `b` ([`pstrcatb`](#pstrcat)), it means that `src`
is empty, so it doesn't have to be null-terminated and can be `NULL`.

- [`pstrcat`](#pstrcat) — Concatenates `src` onto the end of `dst`.
- [`pstrrcat`](#pstrrcat) — Concatenates `src` onto the start of `dst`.
- [`pstrinsert`](#pstrinsert) — Inserts `src` into `dst` at the byte index `at`.
- [`pstrinsertc`](#pstrinsertc) — Inserts the byte `chr` `count` times into `dst` at the byte index `at`.
- [`pstrremove`](#pstrremove) — Removes the bytes of `str` from index `from` (inclusive) to `to` (exclusive).
- [`pstrjoin`](#pstrjoin) — Concatenates `count` pstrings from `srcs` onto `dst`.
- [`pstrjoinsep`](#pstrjoinsep) — Concatenates `count` pstrings from `srcs` onto `dst`, with `sep` between each two of them.
- [`pstrrepeat`](#pstrrepeat) — Concatenates `src` onto the end of `dst`, `count` times.
- [`pstrrepl`](#pstrrepl) — Replaces at most `max` instances of substring `src` with `dst`.
- [`pstrstrip`](#pstrstrip) — Removes leading and trailing characters from `str` that are specified in `chars`.
- [`pstrcode_fn`](#pstrcode_fn) — A test of the codepoint `code`, which returns a nonzero value if it passes, such as `pstrcode_isspace` from `unicode.h`.
- [`pstrstripfn`](#pstrstripfn) — Removes leading and trailing characters from `str` whose codepoint passes the test `fn`, like `pstrstrip`.
- [`pstrdedent`](#pstrdedent) — Removes leading whitespace up to `count`, assuming that `\t` character is equivalent to `tab` blank characters (defaults to 4 instead).
- [`pstrindent`](#pstrindent) — Inserts leading whitespace up to `count`, assuming that `\t` character is equivalent to `tab` blank characters (defaults to 4 instead).

<a id="pstrcat"></a>

## `pstrcat`

```c
int pstrcat(pstring_t *dst, const pstring_t *src);
int pstrcats(pstring_t *dst, const char *src, size_t length);
int pstrcatc(pstring_t *dst, char chr);
PSTR_INLINE int pstrcatb(pstring_t *dst, const char *src, size_t length);
```

Concatenates `src` onto the end of `dst`.

**Errors**

EINVAL, ENOMEM.

<a id="pstrrcat"></a>

## `pstrrcat`

```c
int pstrrcat(pstring_t *dst, const pstring_t *src);
int pstrrcats(pstring_t *dst, const char *src, size_t length);
int pstrrcatb(pstring_t *dst, const char *src, size_t length);
PSTR_INLINE int pstrrcatc(pstring_t *dst, char chr);
```

Concatenates `src` onto the start of `dst`.

**Errors**

EINVAL, ENOMEM.

<a id="pstrinsert"></a>

## `pstrinsert`

```c
int pstrinsert(pstring_t *dst, size_t at, const pstring_t *src);
int pstrinserts(
    pstring_t *dst, size_t at, const char *src, size_t length
);
int pstrinsertb(
    pstring_t *dst, size_t at, const char *src, size_t length
);
```

Inserts `src` into `dst` at the byte index `at`.

**Errors**

EINVAL, ENOMEM.

<a id="pstrinsertc"></a>

## `pstrinsertc`

```c
int pstrinsertc(pstring_t *dst, size_t at, size_t count, char chr);
```

Inserts the byte `chr` `count` times into `dst` at the byte index `at`.

**Errors**

EINVAL, ENOMEM.

<a id="pstrremove"></a>

## `pstrremove`

```c
int pstrremove(pstring_t *str, size_t from, size_t to);
```

Removes the bytes of `str` from index `from` (inclusive) to `to`
(exclusive).

**Errors**

EINVAL, ENOMEM.

<a id="pstrjoin"></a>

## `pstrjoin`

```c
int pstrjoin(pstring_t *dst, const pstring_t *srcs, size_t count);
```

Concatenates `count` pstrings from `srcs` onto `dst`.

**Errors**

EINVAL, ENOMEM.

<a id="pstrjoinsep"></a>

## `pstrjoinsep`

```c
int pstrjoinsep(
    pstring_t *dst, const pstring_t *srcs, size_t count, const pstring_t *sep
);
```

Concatenates `count` pstrings from `srcs` onto `dst`, with `sep` between
each two of them. On error, `dst` is left unchanged.

```c
pstrjoinsep(&str, names.items, names.length, PSTR(", "));
```

**Errors**

EINVAL, ENOMEM.

<a id="pstrrepeat"></a>

## `pstrrepeat`

```c
int pstrrepeat(pstring_t *dst, const pstring_t *src, size_t count);
```

Concatenates `src` onto the end of `dst`, `count` times. `src` can be `dst`
itself, but not a slice of it. On error, `dst` is left unchanged.

**Errors**

EINVAL, ENOMEM.

<a id="pstrrepl"></a>

## `pstrrepl`

```c
int pstrrepl(
    pstring_t *str, const pstring_t *src, const pstring_t *dst, size_t max
);
int pstrrepls(
    pstring_t *str, const char *src, const char *dst, size_t max
);
int pstrreplc(pstring_t *str, char src, char dst, size_t max);
```

Replaces at most `max` instances of substring `src` with `dst`.
If `max` is zero, all instances of `src` will be replaced. `pstrreplc`
replaces single bytes, so characters outside of ASCII need `pstrrepls`.

**Errors**

EINVAL (also if `src` is empty), ENOMEM.

<a id="pstrstrip"></a>

## `pstrstrip`

```c
int pstrstrip(pstring_t *str, const char *chars);
int pstrlstrip(pstring_t *str, const char *chars);
int pstrrstrip(pstring_t *str, const char *chars);
```

Removes leading and trailing characters from `str` that are specified in
`chars`. If `str` is a slice, it will be resliced to omit them instead.

The `pstrlstrip` variant only removes leading, while `pstrrstrip` only
removes trailing characters from `str` that are specified in `chars`.

`chars` is a string of UTF-8 characters, like the set of `pstrpbrk`, so
only whole characters are removed. If it's `NULL`, ASCII whitespace
(`" \t\r\n\v\f"`) is removed:

```c
pstring_t quote = PSTRWRAP("«Здраво»");
pstrstrip(&quote, "«»"); // Здраво
```

**Errors**

EINVAL.

<a id="pstrcode_fn"></a>

## `pstrcode_fn`

```c
typedef int(pstrcode_fn)(uint32_t code);
```

A test of the codepoint `code`, which returns a nonzero value if it passes,
such as `pstrcode_isspace` from `unicode.h`.

<a id="pstrstripfn"></a>

## `pstrstripfn`

```c
int pstrstripfn(pstring_t *str, pstrcode_fn *fn);
int pstrlstripfn(pstring_t *str, pstrcode_fn *fn);
int pstrrstripfn(pstring_t *str, pstrcode_fn *fn);
```

Removes leading and trailing characters from `str` whose codepoint passes
the test `fn`, like [`pstrstrip`](#pstrstrip). Bytes that are not valid UTF-8 are passed
to `fn` as `U+FFFD`, one at a time.

The `pstrlstripfn` variant only removes leading, while `pstrrstripfn` only
removes trailing characters.

```c
pstrstripfn(&str, pstrcode_isspace); // also U+00A0 and U+3000
```

**Errors**

EINVAL.

<a id="pstrdedent"></a>

## `pstrdedent`

```c
int pstrdedent(pstring_t *str, int count, int tab);
```

Removes leading whitespace up to `count`, assuming that `\t` character
is equivalent to `tab` blank characters (defaults to 4 instead).
If `count` is zero or less, all whitespace is removed.

**Errors**

EINVAL.

<a id="pstrindent"></a>

## `pstrindent`

```c
int pstrindent(pstring_t *str, int count, int tab);
```

Inserts leading whitespace up to `count`, assuming that `\t` character
is equivalent to `tab` blank characters (defaults to 4 instead). If `count`
is zero or less, the minimum indentation already present is returned.

**Errors**

EINVAL.

