/*  pstring - fully-featured string library for C

    Copyright 2025-2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#ifndef PSTRING_FORMAT_H
#define PSTRING_FORMAT_H

/** Module: String formatting functions

    This module provides time and string formatting functions, as well as
    functions for reading numbers from strings.

    Alongside standard formatting options, formatting functions offer extensions
    for commonly used types that are missing from the standard library and
    additional encoding support:

    - `%P` - prints the passed `pstring_t *` argument.
    - `%D` - prints calendar time using the passed format.
    - `%J` - saves a value as compact JSON, taking a `pserde_fn` and a
      pointer to the value (see `<pstring/serde.h>`).
    - `%!` - encodes the following format option using the specified encoding.
    - `%Ib`, `%Ub` - prints `int8_t` and `uint8_t` respectively.
    - `%Iw`, `%Uw` - prints `int16_t` and `uint16_t` respectively.
    - `%Id`, `%Ud` - prints `int32_t` and `uint32_t` respectively.
    - `%Iq`, `%Uq` - prints `int64_t` and `uint64_t` respectively.
    - `%Im`, `%Um` - prints `intmax_t` and `uintmax_t` respectively.
    - `%Ip`, `%Up` - prints `intptr_t` and `uintptr_t` respectively.
    - `%IP`, `%Us` - prints `ptrdiff_t` and `size_t` respectively.

    ```c
        pstring_t *str, *other;
        pstrfmt(str, "%P", other);

        struct config cfg;
        pstrfmt(str, "%J", config_fields, &cfg);

        struct tm date = { .tm_mday = 30 };
        pstrfmt(str, "%D", "%A %c", &date);

        pstrfmt(str, "%!html%P world!", PSTR("<Hello>"));

        pstrfmt(str, "Bye %!*%s!", "hex", "world");
    ```
*/

#ifndef PSTR_API
    #define PSTR_API
#endif

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Forward declarations */
typedef struct pstring_t pstring_t;
typedef struct pf_stream_t pf_stream_t;
struct tm;

/** Concatenates a string formatted according to `fmt`.

    > This function supports formatting extensions.

    Errors: EINVAL, ENOMEM.
*/
PSTR_API int pstrfmt(pstring_t *dst, const char *fmt, ...);
PSTR_API int pstrfmtv(pstring_t *dst, const char *fmt, va_list args);

/** Prints a formatted string to standard output.

    > This function supports formatting extensions.

    Errors: EINVAL, <stdio.h> error codes.
*/
PSTR_API int pstrprintf(const char *fmt, ...);
PSTR_API int pstrvprintf(const char *fmt, va_list args);

/** Prints a formatted string to standard error output.

    > This function supports formatting extensions.

    Errors: EINVAL, <stdio.h> error codes.
*/
PSTR_API int pstrerrorf(const char *fmt, ...);
PSTR_API int pstrverrorf(const char *fmt, va_list args);

/** Prints a formatted string to given character stream.

    > This function supports formatting extensions.

    Errors: EINVAL, stream error codes.
*/
PSTR_API int pstrfprintf(pf_stream_t *stream, const char *fmt, ...);
PSTR_API int pstrvfprintf(pf_stream_t *stream, const char *fmt, va_list args);

/** Concatenates a string formatted by `fmt` using date and time from `src`.
    Errors: EINVAL, ENOMEM.
*/
PSTR_API int pstrftime(pstring_t *dst, const char *fmt, struct tm *src);

/** Reads an integer from `str` and stores it in `out`.

    If `length` is `NULL`, all of `str` has to be a number. Otherwise, `str` can
    continue with other text, and the length of the number is stored in
    `length`:

    ```c
    int64_t value;
    size_t length;
    pstrtoint64(&value, PSTR("42"), NULL, 10);      // 42
    pstrtoint64(&value, PSTR("42px"), NULL, 10);    // EINVAL
    pstrtoint64(&value, PSTR("42px"), &length, 10); // 42, length is 2
    ```

    A number is an optional sign followed by digits. Whitespace is not skipped,
    see `pstrstrip`. `base` is between 2 and 36, or zero to recognize the
    prefixes used in C: `0x` for hexadecimal, `0b` for binary and `0` for octal.
    The first two are also accepted if `base` is 16 or 2.

    If the number is too large, `ERANGE` is returned and `out` is set to the
    nearest value. On other errors, `out` and `length` are left unchanged.

    Errors: EINVAL (not a number), ERANGE.
*/
PSTR_API int pstrtoint64(
    int64_t *out, const pstring_t *str, size_t *length, int base
);
PSTR_API int pstrtouint64(
    uint64_t *out, const pstring_t *str, size_t *length, int base
);

/** Reads a decimal number from `str` and stores it in `out`, like
    `pstrtoint64`. The fraction and exponent are optional. `inf`, `infinity` and
    `nan` are also accepted, ignoring case.

    The decimal point is always `.`, whatever the current locale is. A number
    that is too large gives `ERANGE` and an infinity, while one that is too
    close to zero is rounded.

    Errors: EINVAL (not a number), ENOMEM, ERANGE.
*/
PSTR_API int pstrtodouble(double *out, const pstring_t *str, size_t *length);

/* Read a number at `*chr` and move it to the first character after. Without a
   number, EINVAL is returned. If it's out of range, ERANGE is returned and the
   nearest value is stored in `out`. `pstr__read_uint64` doesn't accept a sign.
   These functions never throw. */
int pstr__read_int64(int64_t *out, const char **chr, const char *end, int base);
int pstr__read_uint64(
    uint64_t *out, const char **chr, const char *end, int base
);
int pstr__read_double(double *out, const char **chr, const char *end);

#ifdef __cplusplus
}
#endif

#endif /* PSTRING_FORMAT_H */
