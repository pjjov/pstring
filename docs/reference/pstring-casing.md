# Unicode letter casing

This module converts, checks and ignores the letter case of UTF-8 strings,
using the case mappings of the Unicode standard:

```c
pstring_t str = { 0 };
pstrcats(&str, "Straße", 0);
pstrtoupper(&str); // STRASSE
pstrcaseequals(&str, "straße", 0); // PSTRING_TRUE
pstrfree(&str);
```

Results never depend on the current locale. Rules specific to Turkish,
Azeri and Lithuanian are not applied, so `I` and `i` always form a pair.

Strings are not normalized: a letter with a combining accent and the
equivalent precomposed letter are different, even when ignoring case.
Use `pstrnormalize` first to treat them as equal.

Bytes that are not valid UTF-8 have no case. They are left unchanged by
conversions and only match the same bytes in comparisons.

This module requires tables that can be excluded from the library with the
`unicode_tables` build option. In that case, `PSTRING_NO_UNICODE_TABLES` is
defined and none of the functions below are available.

- [`pstrtolower`](#pstrtolower) — Converts `str` to lowercase or uppercase in place.
- [`pstrcapitalize`](#pstrcapitalize) — Converts the first character of `str` to titlecase and the rest to lowercase, in place.
- [`pstrcasefold`](#pstrcasefold) — Converts `str` to its case folded form, in place.
- [`pstrislower`](#pstrislower) — Checks if `str` contains at least one cased character and all of its cased characters are lowercase (`pstrislower`) or uppercase (`pstrisupper`).
- [`pstrcaseequal`](#pstrcaseequal) — Checks if `left` and `right` are equal when ignoring case.
- [`pstrcasecmp`](#pstrcasecmp) — Compares the case folded forms of `left` and `right` by codepoint.
- [`pstrcasestr`](#pstrcasestr) — Searches for the first occurrence of `sub` inside `str`, ignoring case, and stores it in `out` as a slice of `str`.
- [`pstrcode_tolower`](#pstrcode_tolower) — Returns the lowercase, uppercase, titlecase or case folded form of the codepoint `code`, or `code` itself if it doesn't have one.
- [`pstrcode_islower`](#pstrcode_islower) — Checks if the codepoint `code` is lowercase, uppercase or titlecase.

<a id="pstrtolower"></a>

## `pstrtolower`

```c
int pstrtolower(pstring_t *str);
int pstrtoupper(pstring_t *str);
```

Converts `str` to lowercase or uppercase in place.

The length of `str` can change, since some characters map to longer or
shorter ones: `ß` becomes `SS` in uppercase. A Greek capital sigma at the
end of a word becomes `ς` in lowercase and `σ` elsewhere.

If `str` is a slice, the memory it points to is modified, so it can't be
a string literal. `ENOMEM` is returned if the result doesn't fit in the
capacity of the slice. On error, `str` is left unchanged.

**Errors**

EINVAL, ENOMEM.

<a id="pstrcapitalize"></a>

## `pstrcapitalize`

```c
int pstrcapitalize(pstring_t *str);
```

Converts the first character of `str` to titlecase and the rest to
lowercase, in place. Slices are handled like in [`pstrtolower`](#pstrtolower).

**Errors**

EINVAL, ENOMEM.

<a id="pstrcasefold"></a>

## `pstrcasefold`

```c
int pstrcasefold(pstring_t *str);
```

Converts `str` to its case folded form, in place. Strings that differ only
in case have the same folded form, which makes it suitable for dictionary
keys, but not for displaying. Slices are handled like in [`pstrtolower`](#pstrtolower).

**Errors**

EINVAL, ENOMEM.

<a id="pstrislower"></a>

## `pstrislower`

```c
int pstrislower(const pstring_t *str);
int pstrisupper(const pstring_t *str);
```

Checks if `str` contains at least one cased character and all of its cased
characters are lowercase (`pstrislower`) or uppercase (`pstrisupper`).
Other characters, such as digits and punctuation, are ignored.

<a id="pstrcaseequal"></a>

## `pstrcaseequal`

```c
int pstrcaseequal(const pstring_t *left, const pstring_t *right);
int pstrcaseequals(
    const pstring_t *left, const char *right, size_t length
);
```

Checks if `left` and `right` are equal when ignoring case.
This function compares case folded forms without allocating memory.
If `length` is `0`, `strlen` is used to calculate it.

<a id="pstrcasecmp"></a>

## `pstrcasecmp`

```c
int pstrcasecmp(const pstring_t *left, const pstring_t *right);
int pstrcasecmps(
    const pstring_t *left, const char *right, size_t length
);
```

Compares the case folded forms of `left` and `right` by codepoint. Returns
zero if they are equal, a negative value if `left` comes before `right`
and a positive value otherwise. Invalid bytes come after all characters.
If `length` is `0`, `strlen` is used to calculate it.

<a id="pstrcasestr"></a>

## `pstrcasestr`

```c
int pstrcasestr(
    pstring_t *out, const pstring_t *str, const pstring_t *sub
);
```

Searches for the first occurrence of `sub` inside `str`, ignoring case, and
stores it in `out` as a slice of `str`. If not found, `PSTRING_ENOENT` is
returned and `out` is left unchanged.

The length of `out` can differ from the length of `sub`, since `STRASSE`
matches `straße`. Only whole characters of `str` are matched, so a single
`s` is not found inside of `ß`.

**Errors**

EINVAL, ENOENT.

<a id="pstrcode_tolower"></a>

## `pstrcode_tolower`

```c
uint32_t pstrcode_tolower(uint32_t code);
uint32_t pstrcode_toupper(uint32_t code);
uint32_t pstrcode_totitle(uint32_t code);
uint32_t pstrcode_casefold(uint32_t code);
```

Returns the lowercase, uppercase, titlecase or case folded form of the
codepoint `code`, or `code` itself if it doesn't have one.

These functions only use mappings to a single codepoint. Use the string
functions for correct results with characters such as `ß`.

<a id="pstrcode_islower"></a>

## `pstrcode_islower`

```c
int pstrcode_islower(uint32_t code);
int pstrcode_isupper(uint32_t code);
int pstrcode_istitle(uint32_t code);
```

Checks if the codepoint `code` is lowercase, uppercase or titlecase.
Titlecase characters are digraphs like `ǅ` (`U+01C5`), which are
neither lowercase nor uppercase.

