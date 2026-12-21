/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#ifndef PSTRING_UNICODE_H
#define PSTRING_UNICODE_H

/** Module: Unicode text processing

    The length and indices of a pstring are always in bytes. This module
    provides the other units of UTF-8 text:

    - codepoints, the numbers assigned to characters by Unicode,
    - grapheme clusters, what a reader sees as one character, which can consist
      of many codepoints: a letter with its accents, a flag or an emoji family,
    - columns, the space that text takes up in a terminal.

    Codepoints and clusters can be read in either direction. Text can also be
    normalized, so that equivalent ways of writing it compare equal.

    ```c
    pstring_t str = PSTRWRAP("né 👨‍👩‍👧");
    pstring_t chr = { 0 };
    while (pstrnextgrapheme(&chr, &str) == PSTRING_OK)
        pstrprintf("%P\n", &chr);
    ```

    Bytes that are not valid UTF-8 never cause an error. Each of the longest
    sequences that could have started a character is treated as one `U+FFFD`
    codepoint, as recommended by the Unicode standard.

    Grapheme clusters, columns, character classes and normalization require
    tables that can be excluded from the library with the `unicode_tables`
    build option. In that case, `PSTRING_NO_UNICODE_TABLES` is defined and
    only the functions up to and including `pstrprevcode` are available.

    For letter case, see `<pstring/casing.h>`.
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

/** Checks if `str` is valid UTF-8. An empty string is valid. */
PSTR_API int pstrisutf8(const pstring_t *str);

/** State of a UTF-8 check that gets the text in chunks. Initialize it with
    `{ 0 }`, also to start again. The members are private. */
typedef struct pstrutf8_t {
    unsigned char need; /* continuation bytes left, or 0xFF after an error */
    unsigned char min;  /* range of the next continuation byte */
    unsigned char max;
} pstrutf8_t;

/** Checks the next chunk of a text, for text that arrives in pieces. Chunks can
    split a character anywhere.

    Returns `PSTRING_FALSE` as soon as a chunk contains a byte that can't be a
    part of valid UTF-8, even if its character is not complete, and for all
    chunks after that. The `pstrutf8_feedb` variant takes a buffer, which is
    empty if `length` is `0`.

    A text can also end in the middle of a character, so check
    `pstrutf8_done` after the last chunk:

    ```c
    pstrutf8_t state = { 0 };
    while (read_chunk(&chunk))
        if (!pstrutf8_feed(&state, &chunk))
            return PSTRING_EDECODE;
    if (!pstrutf8_done(&state))
        return PSTRING_EDECODE;
    ```
*/
PSTR_API int pstrutf8_feed(pstrutf8_t *state, const pstring_t *chunk);
PSTR_API int pstrutf8_feedb(
    pstrutf8_t *state, const char *chunk, size_t length
);

/** Checks if the chunks given to `pstrutf8_feed` so far are valid UTF-8 when
    joined, without an incomplete character at the end. */
PSTR_API int pstrutf8_done(const pstrutf8_t *state);

/** Replaces everything in `str` that is not valid UTF-8 with `U+FFFD`.

    Since `U+FFFD` is three bytes long, the length of `str` can increase. If
    `str` is a slice and the result doesn't fit in its capacity, `ENOMEM` is
    returned. On error, `str` is left unchanged.

    Errors: EINVAL, ENOMEM.
*/
PSTR_API int pstrfixutf8(pstring_t *str);

/** Returns the number of codepoints in `str`. */
PSTR_API size_t pstrcount(const pstring_t *str);

/** Shortens `str` to at most `max` bytes without splitting a codepoint, so the
    result can be up to three bytes shorter than `max`. Grapheme clusters can
    be split. If `str` is a slice, the memory it points to is not modified.
    Errors: EINVAL.
*/
PSTR_API int pstrtruncate(pstring_t *str, size_t max);

/** Stores the codepoint of `str` that comes after `out` in `code`, if it's not
    `NULL`, and changes `out` to a slice of its bytes. After the last one,
    `PSTRING_ENOENT` is returned and `out` is left unchanged.

    To start from the first codepoint, initialize `out` with `{ 0 }`:

    ```c
    uint32_t code;
    pstring_t chr = { 0 };
    while (pstrnextcode(&chr, &str, &code) == PSTRING_OK)
        printf("U+%04X\n", (unsigned)code);
    ```

    `out` can also be a slice of `str`, to start from its end. Invalid bytes
    are read as `U+FFFD`, but `out` still contains the original bytes.

    Errors: EINVAL, ENOENT.
*/
PSTR_API int pstrnextcode(pstring_t *out, const pstring_t *str, uint32_t *code);

/** Stores the codepoint of `str` that comes before `out` in `code`, if it's not
    `NULL`, and changes `out` to a slice of its bytes. Before the first one,
    `PSTRING_ENOENT` is returned and `out` is left unchanged.

    To start from the last codepoint, initialize `out` with `{ 0 }`:

    ```c
    uint32_t code;
    pstring_t chr = { 0 };
    while (pstrprevcode(&chr, &str, &code) == PSTRING_OK)
        printf("U+%04X\n", (unsigned)code);
    ```

    `out` can also be a slice of `str`, to start from its start. The codepoints
    are the same as those of `pstrnextcode`, also for invalid bytes.

    Errors: EINVAL, ENOENT.
*/
PSTR_API int pstrprevcode(pstring_t *out, const pstring_t *str, uint32_t *code);

#ifndef PSTRING_NO_UNICODE_TABLES

/** Changes `out` to a slice of the grapheme cluster that comes after it in
    `str`. It is used in the same way as `pstrnextcode`. If `out` is a slice of
    `str`, it should end between two clusters.

    Clusters are the extended grapheme clusters defined by Unicode Standard
    Annex #29. A line ending `\r\n` is a single cluster.

    Errors: EINVAL, ENOENT.
*/
PSTR_API int pstrnextgrapheme(pstring_t *out, const pstring_t *str);

/** Changes `out` to a slice of the grapheme cluster that comes before it in
    `str`. It is used in the same way as `pstrprevcode`, and finds the same
    clusters as `pstrnextgrapheme`. If `out` is a slice of `str`, it should
    start between two clusters.

    Errors: EINVAL, ENOENT.
*/
PSTR_API int pstrprevgrapheme(pstring_t *out, const pstring_t *str);

/** Returns the number of columns `str` takes up in a terminal.

    This is the sum of `pstrcode_width` for all codepoints, except for emoji:
    sequences of joined emoji, emoji with a skin tone and characters followed
    by an emoji variation selector (`U+FE0F`) are two columns wide.

    Control characters, including tabs and newlines, have no width. Terminals
    can disagree on the width of emoji and some scripts.
*/
PSTR_API size_t pstrwidth(const pstring_t *str);

/** Inserts `chr` around `str` until it is at least `width` columns wide. Wider
    strings are left unchanged.

    `pstrpad` centers `str`, with the odd character at the end. The `pstrlpad`
    variant only inserts leading characters, aligning `str` to the right, while
    `pstrrpad` only inserts trailing characters, aligning it to the left.

    `chr` must be a printable ASCII character. If `str` is a slice and the
    result doesn't fit in its capacity, `ENOMEM` is returned.
    On error, `str` is left unchanged.

    Errors: EINVAL, ENOMEM.
*/
PSTR_API int pstrpad(pstring_t *str, size_t width, char chr);
PSTR_API int pstrlpad(pstring_t *str, size_t width, char chr);
PSTR_API int pstrrpad(pstring_t *str, size_t width, char chr);

/** Shortens `str` to at most `width` columns without splitting a grapheme
    cluster. If anything was removed, `suffix` is added to the end. It's included
    in the width, and left out if it doesn't fit. `suffix` can be `NULL`.

    ```c
    pstrtruncwidth(&title, 10, "…"); // "Hello, wo…"
    ```

    If `str` is a slice, the memory it points to is only modified to add
    `suffix`, and `ENOMEM` is returned if there isn't enough of it. On error,
    `str` is left unchanged.

    Errors: EINVAL, ENOMEM.
*/
PSTR_API int pstrtruncwidth(pstring_t *str, size_t width, const char *suffix);

/** Breaks the lines of `str` that are wider than `width` columns, in place, by
    replacing the spaces and tabs between two words with a newline.

    Newlines that are already present and the indentation of the first line of
    each paragraph are kept. Words are never split, so a word that is wider than
    `width` gets a line of its own and text written without spaces is not
    wrapped. Tabs are counted as one column.

    The result is never longer than `str`. If `str` is a slice, the memory it
    points to is modified, so it can't be a string literal.

    Errors: EINVAL (also if `width` is zero).
*/
PSTR_API int pstrwordwrap(pstring_t *str, size_t width);

/** Returns the number of columns the codepoint `code` takes up in a terminal:
    two for East Asian wide characters and most emoji, zero for control
    characters, combining marks and other invisible characters and one for
    everything else.
*/
PSTR_API int pstrcode_width(uint32_t code);

/** Checks if the codepoint `code` belongs to a class of characters:

    - `pstrcode_isalpha` - letters and other alphabetic characters,
    - `pstrcode_isdigit` - decimal digits of any script,
    - `pstrcode_isalnum` - either of the above,
    - `pstrcode_isspace` - whitespace, including line separators,
    - `pstrcode_ispunct` - punctuation and symbols that are not alphabetic.

    For ASCII, the results are the same as those of the functions from
    `<ctype.h>` in the "C" locale. They never depend on the current locale.
*/
PSTR_API int pstrcode_isalpha(uint32_t code);
PSTR_API int pstrcode_isdigit(uint32_t code);
PSTR_API int pstrcode_isalnum(uint32_t code);
PSTR_API int pstrcode_isspace(uint32_t code);
PSTR_API int pstrcode_ispunct(uint32_t code);

/** Normalization forms, for `pstrnormalize` and `pstrisnormalized`. */
enum pstr_normal_form {
    /** Canonical composition: precomposed characters where possible. */
    PSTR_NFC,
    /** Canonical decomposition: base characters followed by their marks. */
    PSTR_NFD,
};

/** Converts `str` to the normalization form `form`, `PSTR_NFC` or `PSTR_NFD`,
    as defined by Unicode Standard Annex #15. Canonically equivalent strings,
    which only differ in how their characters are encoded, are equal after
    they are converted to the same form:

    ```c
    pstring_t str = { 0 };
    pstrcats(&str, "e\u0301", 0); // "e" and a combining acute accent
    pstrnormalize(&str, PSTR_NFC);
    pstrequals(&str, "\u00E9", 0); // PSTRING_TRUE, "é" as one codepoint
    ```

    NFC is the form used by most text, and the more compact one. Strings
    that are already normalized are only read. Bytes that are not valid UTF-8
    are left unchanged and keep characters on either side of them apart.

    The length of `str` can increase in both forms. If `str` is a slice, the
    memory it points to is modified, and `ENOMEM` is returned if the result
    doesn't fit in its capacity. On error, `str` is left unchanged.

    Errors: EINVAL (also for an unknown form), ENOMEM.
*/
PSTR_API int pstrnormalize(pstring_t *str, int form);

/** Checks if `str` is in the normalization form `form`, `PSTR_NFC` or
    `PSTR_NFD`, without changing it. An empty string is in both forms.

    Most text is checked without allocating memory. Long sequences of
    combining marks need some, and the result is `PSTRING_FALSE` if it can't
    be allocated, or if `str` is `NULL` or `form` is unknown.
*/
PSTR_API int pstrisnormalized(const pstring_t *str, int form);

#endif /* PSTRING_NO_UNICODE_TABLES */

/* Reads a codepoint at `*chr`, which must be before `end`. Returns false if
   it was replaced, because it's not valid. */
int pstr__read_code(const char **chr, const char *end, uint32_t *code);

/* Reads the codepoint that ends at `*chr`, which must be after `begin`, and
   moves `*chr` to its start. Returns false if it was replaced. */
int pstr__read_prev_code(const char **chr, const char *begin, uint32_t *code);

/* Finds the end of `out` in `str`, where the next item starts. Returns ENOENT
   if there are no more items. */
int pstr__next_start(
    const char **chr, const pstring_t *out, const pstring_t *str
);

/* Finds the start of `out` in `str`, where the previous item ends. Returns
   ENOENT if there are no more items. */
int pstr__prev_start(
    const char **chr, const pstring_t *out, const pstring_t *str
);

#ifdef __cplusplus
}
#endif

#endif /* PSTRING_UNICODE_H */
