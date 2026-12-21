# Search functions for pstrings.

Functions in this module operate on bytes. Searching for UTF-8 substrings
works as expected, but a character outside of ASCII consists of multiple
bytes, so it can't be searched for as a single character and it is treated
as separate bytes inside of character sets. To go through the characters
of a UTF-8 string, see `pstrnextcode`.

- [`pstrchr`](#pstrchr) — Searches for character `ch` from the start of `str`, returning it's address if found and `NULL` otherwise.
- [`pstrpbrk`](#pstrpbrk) — Searches for a character in `str` that is also found in `set`, returning the address of its first byte if found and `NULL` otherwise.
- [`pstrspn`](#pstrspn) — Returns the length in bytes of the characters at the start of `str` that are found in `set`.
- [`pstrstr`](#pstrstr) — Searches for `sub` inside `str`, returning the address of the first character of the first match, or `NULL` if not found.
- [`pstrrstr`](#pstrrstr) — Searches for `sub` inside `str` from the end, returning the address of the first character of the last match, or `NULL` if not found.
- [`pstrstrcount`](#pstrstrcount) — Returns the number of times `sub` appears in `str`, without overlapping: `aa` appears twice in `aaaaa`.
- [`pstrtok`](#pstrtok) — Tokenizes input string `src` into a sequence of tokens separated by a character inside `set`.
- [`pstrsplit`](#pstrsplit) — Splits input string `src` into a sequence of tokens separated by a substring `sep`.

<a id="pstrchr"></a>

## `pstrchr`

```c
char *pstrchr(const pstring_t *str, int ch);
char *pstrrchr(const pstring_t *str, int ch);
```

Searches for character `ch` from the start of `str`,
returning it's address if found and `NULL` otherwise.

The `pstrrchr` variant searches from the end instead.

`ch` is a single byte. Use [`pstrstr`](#pstrstr) to search for UTF-8 characters.

<a id="pstrpbrk"></a>

## `pstrpbrk`

```c
char *pstrpbrk(const pstring_t *str, const char *set);
char *pstrcpbrk(const pstring_t *str, const char *set);
char *pstrrpbrk(const pstring_t *str, const char *set);
char *pstrrcpbrk(const pstring_t *str, const char *set);
```

Searches for a character in `str` that is also found in `set`,
returning the address of its first byte if found and `NULL` otherwise.

The `pstrrpbrk` and `pstrrcpbrk` variants search from the end instead.

`pstrcpbrk` and `pstrrcpbrk` variants search for a character that is not
found in `set`.

`set` is a string of UTF-8 characters, of which only the first 256 bytes
are used. Each byte that is not part of a valid UTF-8 character, in `set`
or in `str`, is a character of its own, so sets of bytes still work on
binary data. Parts of characters are never found:

```c
pstring_t str = PSTRWRAP("Брза …");
pstrpbrk(&str, "…"); // the address of `…`, not of the 0x80 in `р`
```

Characters are compared by their bytes, without normalization: `é` is not
found in `e` followed by a combining accent.

<a id="pstrspn"></a>

## `pstrspn`

```c
size_t pstrspn(const pstring_t *str, const char *set);
size_t pstrcspn(const pstring_t *str, const char *set);
size_t pstrrspn(const pstring_t *str, const char *set);
size_t pstrrcspn(const pstring_t *str, const char *set);
```

Returns the length in bytes of the characters at the start of `str` that
are found in `set`.

The `pstrrspn` and `pstrrcspn` variants count from the end instead.

`pstrcspn` and `pstrrcspn` variants count the characters that aren't found
in `set`, from start and end respectively.

`set` is a string of UTF-8 characters, like in [`pstrpbrk`](#pstrpbrk), so the result
never ends inside of a character.

<a id="pstrstr"></a>

## `pstrstr`

```c
char *pstrstr(const pstring_t *str, const pstring_t *sub);
```

Searches for `sub` inside `str`, returning the address of the
first character of the first match, or `NULL` if not found.

<a id="pstrrstr"></a>

## `pstrrstr`

```c
char *pstrrstr(const pstring_t *str, const pstring_t *sub);
```

Searches for `sub` inside `str` from the end, returning the address of the
first character of the last match, or `NULL` if not found. An empty `sub`
is found at the end of `str`.

<a id="pstrstrcount"></a>

## `pstrstrcount`

```c
size_t pstrstrcount(const pstring_t *str, const pstring_t *sub);
```

Returns the number of times `sub` appears in `str`, without overlapping:
`aa` appears twice in `aaaaa`. An empty `sub` is never counted. To count
characters instead, see `pstrcount`.

<a id="pstrtok"></a>

## `pstrtok`

```c
int pstrtok(pstring_t *dst, const pstring_t *src, const char *set);
```

Tokenizes input string `src` into a sequence of tokens separated by
a character inside `set`. If not found, `PSTRING_ENOENT` is returned.

Tokens and state are stored in `dst`. To initialize `dst`, call this
function with `NULL` passed for `set` or set it to `{ 0 }`.

The next token is started at the first character not found in `set` and
ends in the first character that is found in `set`, or the end of `src`.

`set` is a string of UTF-8 characters, like in [`pstrpbrk`](#pstrpbrk). Use [`pstrsplit`](#pstrsplit)
for separators that are longer than one character.

**Errors**

EINVAL, ENOENT.

<a id="pstrsplit"></a>

## `pstrsplit`

```c
int pstrsplit(
    pstring_t *dst, const pstring_t *src, const pstring_t *sep
);
int pstrsplits(
    pstring_t *dst, const pstring_t *src, const char *sep, size_t length
);
```

Splits input string `src` into a sequence of tokens separated by a
substring `sep`. After the last one, `PSTRING_ENOENT` is returned and `dst`
is left unchanged.

Tokens and state are stored in `dst`. To initialize `dst`, call this
function with `NULL` passed for `sep` or set it to `{ 0 }`.

```c
pstring_t field = { 0 };
while (pstrsplits(&field, &line, ",", 0) == PSTRING_OK)
    pstrprintf("[%P]", &field); // ",a,,b," prints [][a][][b][]
```

Empty tokens are kept, so there is always one token more than there are
separators, and an empty `src` contains a single empty token. Use [`pstrtok`](#pstrtok)
to skip them.

If `sep` comes right after the end of `dst`, it is skipped before searching
for the next token. This behaviour can be surprising when using different
separators between function calls.

**Errors**

EINVAL (also if `sep` is empty), ENOENT.

