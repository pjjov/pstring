/*  pstring - fully-featured string library for C

    Copyright 2025-2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#ifndef PSTRING_ENCODING
#define PSTRING_ENCODING

/** Module: Encoding and decoding functions for pstrings.

    The **pstring** library supports encoding and decoding many common
    formats out of the box. Since strings are assumed to be UTF-8 encoded,
    the encoding functions are divided into two groups:

    - pstrenc - for encoding UTF-8 to a particular format.
    - pstrdec - for decoding from a particular format to UTF-8.

    Both of those groups use the same function prototype, where the contents
    of parameter `src` are encoded and concatenated to parameter `dst`:

    ```c
    int pstrenc_*(pstring_t *dst, const pstring_t *src);
    ```

    If one of these functions fails, `dst` is left unchanged.

    Each call handles `src` as a whole. To process data in chunks, split it where
    the results can be joined: for base32 and base64, every chunk except for the
    last one has to be a multiple of 5 and 3 bytes long (8 and 4 characters when
    decoding), because padding is added to the end. With the others, don't split
    a UTF-8 character or, when decoding, an escape sequence. `shell` can't be
    decoded in chunks, as quotes can contain any number of characters.

    Many operations on pstrings are encoding-agnostic, while others assume
    an ASCII or UTF-8 encoding. For those, UTF-16 support is not explicitly
    supported and pstrings need to be converted to UTF-8 for them to work.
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

/** Byte order of UTF-16 text. */
enum pstr_utf16_endian {
    /** Little-endian byte order (the common case: x86/x64, and the
        default assumed by Windows' `wchar_t`/`UTF-16LE`). */
    PSTR_UTF16_LE = 0,
    /** Big-endian byte order ("UTF-16BE", also the network/file-format
        default when no BOM is present, per RFC 2781). */
    PSTR_UTF16_BE = 1,
};

/** Encoding/decoding function prototype. */
typedef int(pstrenc_fn)(pstring_t *dst, const pstring_t *src);

/** Encodes/decodes `src` using the encoding named `enc`: "base32", "base64",
    "base64url", "base64url-nopad", "cstring", "hex", "html", "json", "shell",
    "url", "xml" or one added with `pstrenc_register`.
    Errors: EINVAL, ENOMEM, ENOSYS (unknown encoding), EENCODE, EDECODE.
*/
PSTR_API int pstrenc(pstring_t *dst, const pstring_t *src, const char *enc);
PSTR_API int pstrdec(pstring_t *dst, const pstring_t *src, const char *enc);

/** Makes an encoding available by name to `pstrenc`, `pstrdec` and the `%!`
    option of formatting functions. One of `enc` and `dec` can be `NULL` if it
    isn't supported. A registered name replaces a built-in one.

    Both functions should add their result to the end of `dst` and leave it
    unchanged on failure. Names used with `%!` have to be shorter than 32 bytes.

    ```c
    pstrenc_register("rot13", rot13, rot13);
    pstrfmt(&str, "%!rot13%s", "Hello");
    ```

    Register encodings before other threads use them: the registry has no lock.
    `name` must outlive its use.
    Errors: EINVAL, ENOMEM (too many encodings).
*/
PSTR_API int pstrenc_register(
    const char *name, pstrenc_fn *enc, pstrenc_fn *dec
);

/** Encodes/Decodes the bytes from `src` as a string of hexadecimal numbers.

    For decoding, the source string should have an even length and contain only
    hexadecimal digits ('0123456789abcdefABCDEF').

    Errors: EINVAL, ENOMEM, EENCODE, EDECODE.
*/
PSTR_API int pstrenc_hex(pstring_t *dst, const pstring_t *src);
PSTR_API int pstrdec_hex(pstring_t *dst, const pstring_t *src);

/** Encodes/decodes `src` as a URL compatible string.
    Errors: EINVAL, ENOMEM, EENCODE, EDECODE.
*/
PSTR_API int pstrenc_url(pstring_t *dst, const pstring_t *src);
PSTR_API int pstrdec_url(pstring_t *dst, const pstring_t *src);

/** Encodes `src` like `pstrenc_url`, but only leaves ASCII letters, digits and
    the characters in `safe` as they are. `pstrenc_url` escapes everything that
    could have a meaning in a URL, which is right for a single component. Use
    this function for text that contains delimiters, such as a whole path:

    ```c
    pstrenc_url_safe(&url, &path, "/-._~!$&'()*+,;=:@");
    ```

    Nothing else is implied, so `safe` should usually include `-._~`, which
    never need escaping. It's a set of bytes: a null character is always escaped,
    and if `safe` contains `%`, the result can't be decoded reliably. Decode with
    `pstrdec_url`.

    No memory is allocated if the result fits in the capacity of `dst`, so it
    can also be a slice of a buffer. Three times the length of `src` is always
    enough.

    Errors: EINVAL, ENOMEM.
*/
PSTR_API int pstrenc_url_safe(
    pstring_t *dst, const pstring_t *src, const char *safe
);

/** Encodes/decodes RFC 4648 base32 (the `A-Z2-7` alphabet, `=` padding).
    Unlike base64, base32's alphabet avoids visually ambiguous characters
    (no `0`/`O`, `1`/`I`/`l`) and is case-insensitive on decode, which is
    why it shows up in things meant to be typed by hand: TOTP/2FA secret
    keys, DNSSEC/DANE record encodings, and Crockford-style IDs (though
    Crockford's own variant uses a different alphabet, not this one).
    Errors: EINVAL, ENOMEM, EENCODE, EDECODE.
*/
PSTR_API int pstrenc_base32(pstring_t *dst, const pstring_t *src);
PSTR_API int pstrdec_base32(pstring_t *dst, const pstring_t *src);

/** Encodes/decodes `src` as a Base64-encoded string. Padding is optional when
    decoding.
    Errors: EINVAL, ENOMEM, EDECODE.
*/
PSTR_API int pstrenc_base64(pstring_t *dst, const pstring_t *src);
PSTR_API int pstrdec_base64(pstring_t *dst, const pstring_t *src);

/** Decodes `src` like `pstrdec_base64`, but only accepts what `pstrenc_base64`
    writes: padding is required, and the unused bits of the last character have
    to be zero. Each sequence of bytes then has exactly one encoding, so
    different strings never decode to the same bytes.
    Errors: EINVAL, ENOMEM, EDECODE.
*/
PSTR_API int pstrdec_base64_strict(pstring_t *dst, const pstring_t *src);

/** Encodes/decodes `src` as a URL-safe Base64-encoded string.

    The `nopad` variants are for formats that don't allow padding, such as JSON
    Web Tokens: `pstrenc_base64url_nopad` doesn't add it, while
    `pstrdec_base64url_nopad` doesn't accept it. With `pstrdec_base64url`, it's
    optional.

    Errors: EINVAL, ENOMEM, EDECODE.
*/
PSTR_API int pstrenc_base64url(pstring_t *dst, const pstring_t *src);
PSTR_API int pstrdec_base64url(pstring_t *dst, const pstring_t *src);
PSTR_API int pstrenc_base64url_nopad(pstring_t *dst, const pstring_t *src);
PSTR_API int pstrdec_base64url_nopad(pstring_t *dst, const pstring_t *src);

/** Encodes/decodes `src` as a Base64-encoded string using the provided
    translation table. `table` must be exactly 64 characters long.

    Errors: EINVAL, ENOMEM, EENCODE, EDECODE.
*/
PSTR_API int pstrenc_base64table(
    pstring_t *dst, const pstring_t *src, const pstring_t *table
);
PSTR_API int pstrdec_base64table(
    pstring_t *dst, const pstring_t *src, const pstring_t *table
);

/** Encodes/decodes an escaped version of `src` into `dst`, which, if surrounded
    by quotes, is safe to use as a string literal in C source code.
    Errors: EINVAL, ENOMEM, EENCODE, EDECODE.
*/
PSTR_API int pstrenc_cstring(pstring_t *dst, const pstring_t *src);
PSTR_API int pstrdec_cstring(pstring_t *dst, const pstring_t *src);

/** Encodes/decodes codepoints from `src` as UTF8 characters.

    For decoding variant, parameter `length` should point to the maximum length
    of the buffer `dst`, which will be changed by the function to the number of
    codepoints decoded.

    Invalid input is replaced with the replacement character `U+FFFD`: when
    encoding, codepoints in the surrogate range (`0xD800`-`0xDFFF`) or above
    `0x10FFFF`, and when decoding, byte sequences that are not valid UTF-8.

    Errors: EINVAL, ENOMEM, EENCODE, EDECODE.
*/
PSTR_API int pstrenc_utf8(pstring_t *dst, const uint32_t *src, size_t length);
PSTR_API int pstrdec_utf8(uint32_t *dst, size_t *length, const pstring_t *src);

/** Encodes codepoints from `src` as UTF-16 code units into `dst`, using
    `endian` byte order. Codepoints above `0xFFFF` are encoded as a
    surrogate pair (four bytes); a codepoint in the surrogate range
    (`0xD800`-`0xDFFF`) or above `0x10FFFF` is invalid UTF-16 and is
    replaced with the replacement character `U+FFFD`, matching how
    `pstrdec_utf8` already handles invalid input rather than failing.
    Errors: EINVAL, ENOMEM, EENCODE, EDECODE.
*/
PSTR_API int pstrenc_utf16(
    pstring_t *dst, const uint32_t *src, size_t length, int endian
);

/** Decodes UTF-16 code units from `src` (byte order `endian`) into
    Unicode codepoints in `dst`. `length` should point to the capacity of
    `dst` in codepoints (not code units); it is updated to the number of
    codepoints actually decoded. An unpaired or out-of-order surrogate
    decodes to `U+FFFD` and consumes just the one code unit, so decoding
    never gets permanently stuck on malformed input.
    Errors: EINVAL, ENOMEM, EENCODE, EDECODE.
*/
PSTR_API int pstrdec_utf16(
    uint32_t *dst, size_t *length, const pstring_t *src, int endian
);

/** Encodes/decodes `src` as a JSON string into `dst`.

    Encoding escapes only what JSON requires: `"`, `\` and control
    characters. `/` is left alone, so to embed the result in an HTML
    `<script>` element, escape `</` yourself.

    When decoding, a surrogate pair such as `\uD83D\uDE00` is decoded as a
    single character, and an unpaired surrogate is replaced with `U+FFFD`.

    Errors: EINVAL, ENOMEM, EENCODE, EDECODE.
*/
PSTR_API int pstrenc_json(pstring_t *dst, const pstring_t *src);
PSTR_API int pstrdec_json(pstring_t *dst, const pstring_t *src);

/** Encodes/decodes `src` as a XML string into `dst`. The predefined entities
    (`&lt;`, `&gt;`, `&amp;`, `&quot;` and `&apos;`) and character references
    (`&#65;` and `&#x41;`) are decoded, while other entities are an error.
    Errors: EINVAL, ENOMEM, EDECODE.
*/
PSTR_API int pstrenc_xml(pstring_t *dst, const pstring_t *src);
PSTR_API int pstrdec_xml(pstring_t *dst, const pstring_t *src);

/** Encodes/decodes `src` as a HTML string into `dst`.

    Encoding is the same as with `pstrenc_xml`. Decoding also accepts the named
    characters of HTML 4, such as `&nbsp;` and `&eacute;`. The ones added in
    HTML 5 are an error, except for `&apos;`.

    Errors: EINVAL, ENOMEM, EDECODE.
*/
PSTR_INLINE int pstrenc_html(pstring_t *dst, const pstring_t *src) {
    return pstrenc_xml(dst, src);
}
PSTR_API int pstrdec_html(pstring_t *dst, const pstring_t *src);

/** Encodes `src` as a single word of a POSIX shell command, quoting it if
    needed, so that it's passed to the command unchanged:

    ```c
    pstrfmt(&cmd, "rm -- %!shell%P", &path); // rm -- 'it'\''s a file'
    ```

    It doesn't stop a command from treating a word that starts with `-` as an
    option. The quoting is not suitable for `cmd.exe` on Windows.

    Decoding removes the quotes and escapes of one word. Nothing is expanded:
    unquoted whitespace and anything that a shell would expand or treat as an
    operator is an error. For that, see `pstrexpand`.

    Errors: EINVAL, ENOMEM, EENCODE (`src` contains a null character), EDECODE.
*/
PSTR_API int pstrenc_shell(pstring_t *dst, const pstring_t *src);
PSTR_API int pstrdec_shell(pstring_t *dst, const pstring_t *src);

/** Reads a UTF-8 character and stores it in `out` if it's not `NULL`.
    Returns a pointer to the first byte after the read character.
    A sequence that is not valid UTF-8 is read as `U+FFFD`.
*/
PSTR_API const char *pstr_read_utf8(
    const char *chr, const char *end, uint32_t *out
);

/** Writes a UTF-8 character and stores it in `out`, returning the
    end of the written byte sequence. The output buffer should
    be big enough to store at least 4 bytes. Returns `NULL` without
    writing anything if `c` is above `0x10FFFF`.
*/
PSTR_API char *pstr_write_utf8(char *out, uint32_t c);

/** Reads one UTF-16 code unit sequence (one code unit, or a surrogate
    pair) starting at `chr` and stores the decoded codepoint in `out` if
    it's not `NULL`. Returns a pointer to the first byte after the
    sequence read, which is always `chr + 2` (a lone/invalid code unit)
    or `chr + 4` (a valid surrogate pair).
*/
PSTR_API const char *pstr_read_utf16(
    const char *chr, const char *end, uint32_t *out, int endian
);

/** Writes codepoint `c` as one or two UTF-16 code units (four bytes for
    a surrogate pair), returning the end of the written sequence. The
    output buffer should be big enough to store at least 4 bytes. A
    codepoint that cannot be represented in UTF-16 (in the surrogate
    range, or above `0x10FFFF`) is replaced with `U+FFFD`.
*/
PSTR_API char *pstr_write_utf16(char *out, uint32_t c, int endian);

#ifdef __cplusplus
}
#endif

#endif
