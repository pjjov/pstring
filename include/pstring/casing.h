/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#ifndef PSTRING_CASING_H
#define PSTRING_CASING_H

/** Module: Unicode letter casing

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
*/

#ifndef PSTR_INLINE
    #define PSTR_INLINE static inline
#endif

#ifndef PSTR_API
    #define PSTR_API
#endif

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Forward declarations */
typedef struct pstring_t pstring_t;

#ifndef PSTRING_NO_UNICODE_TABLES

/** Converts `str` to lowercase or uppercase in place.

    The length of `str` can change, since some characters map to longer or
    shorter ones: `ß` becomes `SS` in uppercase. A Greek capital sigma at the
    end of a word becomes `ς` in lowercase and `σ` elsewhere.

    If `str` is a slice, the memory it points to is modified, so it can't be
    a string literal. `ENOMEM` is returned if the result doesn't fit in the
    capacity of the slice. On error, `str` is left unchanged.

    Errors: EINVAL, ENOMEM.
*/
PSTR_API int pstrtolower(pstring_t *str);
PSTR_API int pstrtoupper(pstring_t *str);

/** Converts the first character of `str` to titlecase and the rest to
    lowercase, in place. Slices are handled like in `pstrtolower`.
    Errors: EINVAL, ENOMEM.
*/
PSTR_API int pstrcapitalize(pstring_t *str);

/** Converts `str` to its case folded form, in place. Strings that differ only
    in case have the same folded form, which makes it suitable for dictionary
    keys, but not for displaying. Slices are handled like in `pstrtolower`.
    Errors: EINVAL, ENOMEM.
*/
PSTR_API int pstrcasefold(pstring_t *str);

/** Checks if `str` contains at least one cased character and all of its cased
    characters are lowercase (`pstrislower`) or uppercase (`pstrisupper`).
    Other characters, such as digits and punctuation, are ignored.
*/
PSTR_API int pstrislower(const pstring_t *str);
PSTR_API int pstrisupper(const pstring_t *str);

/** Checks if `left` and `right` are equal when ignoring case.
    This function compares case folded forms without allocating memory.
    If `length` is `0`, `strlen` is used to calculate it.
*/
PSTR_API int pstrcaseequal(const pstring_t *left, const pstring_t *right);
PSTR_API int pstrcaseequals(
    const pstring_t *left, const char *right, size_t length
);

/** Compares the case folded forms of `left` and `right` by codepoint. Returns
    zero if they are equal, a negative value if `left` comes before `right`
    and a positive value otherwise. Invalid bytes come after all characters.
    If `length` is `0`, `strlen` is used to calculate it.
*/
PSTR_API int pstrcasecmp(const pstring_t *left, const pstring_t *right);
PSTR_API int pstrcasecmps(
    const pstring_t *left, const char *right, size_t length
);

/** Searches for the first occurrence of `sub` inside `str`, ignoring case, and
    stores it in `out` as a slice of `str`. If not found, `PSTRING_ENOENT` is
    returned and `out` is left unchanged.

    The length of `out` can differ from the length of `sub`, since `STRASSE`
    matches `straße`. Only whole characters of `str` are matched, so a single
    `s` is not found inside of `ß`.

    Errors: EINVAL, ENOENT.
*/
PSTR_API int pstrcasestr(
    pstring_t *out, const pstring_t *str, const pstring_t *sub
);

/** Returns the lowercase, uppercase, titlecase or case folded form of the
    codepoint `code`, or `code` itself if it doesn't have one.

    These functions only use mappings to a single codepoint. Use the string
    functions for correct results with characters such as `ß`.
*/
PSTR_API uint32_t pstrcode_tolower(uint32_t code);
PSTR_API uint32_t pstrcode_toupper(uint32_t code);
PSTR_API uint32_t pstrcode_totitle(uint32_t code);
PSTR_API uint32_t pstrcode_casefold(uint32_t code);

/** Checks if the codepoint `code` is lowercase, uppercase or titlecase.
    Titlecase characters are digraphs like `ǅ` (`U+01C5`), which are
    neither lowercase nor uppercase.
*/
PSTR_API int pstrcode_islower(uint32_t code);
PSTR_API int pstrcode_isupper(uint32_t code);
PSTR_API int pstrcode_istitle(uint32_t code);

#endif /* PSTRING_NO_UNICODE_TABLES */

#ifdef __cplusplus
}
#endif

#endif /* PSTRING_CASING_H */
