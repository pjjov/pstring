/*  pstring - fully-featured string library for C

    Copyright 2025-2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#ifndef PSTRING_SEARCH_H
#define PSTRING_SEARCH_H

/** Module: Search functions for pstrings.

    Functions in this module operate on bytes. Searching for UTF-8 substrings
    works as expected, but a character outside of ASCII consists of multiple
    bytes, so it can't be searched for as a single character and it is treated
    as separate bytes inside of character sets. To go through the characters
    of a UTF-8 string, see `pstrnextcode`.
*/

#ifndef PSTR_API
    #define PSTR_API
#endif

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Forward declarations */
typedef struct pstring_t pstring_t;

/** Searches for character `ch` from the start of `str`,
    returning it's address if found and `NULL` otherwise.

    The `pstrrchr` variant searches from the end instead.

    `ch` is a single byte. Use `pstrstr` to search for UTF-8 characters.
*/
PSTR_API char *pstrchr(const pstring_t *str, int ch);
PSTR_API char *pstrrchr(const pstring_t *str, int ch);

/** Searches for a character in `str` that is also found in `set`,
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
*/
PSTR_API char *pstrpbrk(const pstring_t *str, const char *set);
PSTR_API char *pstrcpbrk(const pstring_t *str, const char *set);
PSTR_API char *pstrrpbrk(const pstring_t *str, const char *set);
PSTR_API char *pstrrcpbrk(const pstring_t *str, const char *set);

/** Returns the length in bytes of the characters at the start of `str` that
    are found in `set`.

    The `pstrrspn` and `pstrrcspn` variants count from the end instead.

    `pstrcspn` and `pstrrcspn` variants count the characters that aren't found
    in `set`, from start and end respectively.

    `set` is a string of UTF-8 characters, like in `pstrpbrk`, so the result
    never ends inside of a character.
*/
PSTR_API size_t pstrspn(const pstring_t *str, const char *set);
PSTR_API size_t pstrcspn(const pstring_t *str, const char *set);
PSTR_API size_t pstrrspn(const pstring_t *str, const char *set);
PSTR_API size_t pstrrcspn(const pstring_t *str, const char *set);

/** Searches for `sub` inside `str`, returning the address of the
    first character of the first match, or `NULL` if not found.
*/
PSTR_API char *pstrstr(const pstring_t *str, const pstring_t *sub);

/** Searches for `sub` inside `str` from the end, returning the address of the
    first character of the last match, or `NULL` if not found. An empty `sub`
    is found at the end of `str`.
*/
PSTR_API char *pstrrstr(const pstring_t *str, const pstring_t *sub);

/** Returns the number of times `sub` appears in `str`, without overlapping:
    `aa` appears twice in `aaaaa`. An empty `sub` is never counted. To count
    characters instead, see `pstrcount`.
*/
PSTR_API size_t pstrstrcount(const pstring_t *str, const pstring_t *sub);

/** Tokenizes input string `src` into a sequence of tokens separated by
    a character inside `set`. If not found, `PSTRING_ENOENT` is returned.

    Tokens and state are stored in `dst`. To initialize `dst`, call this
    function with `NULL` passed for `set` or set it to `{ 0 }`.

    The next token is started at the first character not found in `set` and
    ends in the first character that is found in `set`, or the end of `src`.

    `set` is a string of UTF-8 characters, like in `pstrpbrk`. Use `pstrsplit`
    for separators that are longer than one character.

    Errors: EINVAL, ENOENT.
*/
PSTR_API int pstrtok(pstring_t *dst, const pstring_t *src, const char *set);

/** Splits input string `src` into a sequence of tokens separated by a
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
    separators, and an empty `src` contains a single empty token. Use `pstrtok`
    to skip them.

    If `sep` comes right after the end of `dst`, it is skipped before searching
    for the next token. This behaviour can be surprising when using different
    separators between function calls.

    Errors: EINVAL (also if `sep` is empty), ENOENT.
*/
PSTR_API int pstrsplit(
    pstring_t *dst, const pstring_t *src, const pstring_t *sep
);
PSTR_API int pstrsplits(
    pstring_t *dst, const pstring_t *src, const char *sep, size_t length
);

#ifdef __cplusplus
}
#endif

#endif /* PSTRING_SEARCH_H */
