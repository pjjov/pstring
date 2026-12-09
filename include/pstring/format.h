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
      pointer to the value. It's registered by the `pstring-serde` library
      (see `<pstring/serde.h>`).
    - `%!` - encodes the following format option using the specified encoding.
    - `%Ib`, `%Ub` - prints `int8_t` and `uint8_t` respectively.
    - `%Iw`, `%Uw` - prints `int16_t` and `uint16_t` respectively.
    - `%Id`, `%Ud` - prints `int32_t` and `uint32_t` respectively.
    - `%Iq`, `%Uq` - prints `int64_t` and `uint64_t` respectively.
    - `%Im`, `%Um` - prints `intmax_t` and `uintmax_t` respectively.
    - `%Ip`, `%Up` - prints `intptr_t` and `uintptr_t` respectively.
    - `%IP`, `%Us` - prints `ptrdiff_t` and `size_t` respectively.

    More of them can be added with `pstrfmt_register`.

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

/** The remaining arguments of a formatting function. Take the next one with
    `va_arg(args->list, type)`.
*/
typedef struct pstrfmt_args_t {
    va_list list;
} pstrfmt_args_t;

/** Writes the arguments of a registered format specifier to `dst`.

    `spec` is the whole specifier as a null-terminated string, for example
    `%-8.2V`. It can have flags, a width, a precision and a length modifier,
    which the function is free to ignore. If they contain a `*`, it has to take
    an `int` for each one, before its own arguments.

    The result is `PSTRING_OK` or a negative error code, which stops formatting
    and is returned to the caller.
*/
typedef int(pstrfmt_fn)(
    pf_stream_t *dst, const char *spec, pstrfmt_args_t *args
);

/** Makes the format specifier `chr` available to all formatting functions. If
    it's already registered, it's replaced.

    ```c
    static int format_vec(
        pf_stream_t *dst, const char *spec, pstrfmt_args_t *args
    ) {
        const struct vec *v = va_arg(args->list, const struct vec *);
        return pstrfprintf(dst, "(%g, %g)", v->x, v->y);
    }

    pstrfmt_register('V', format_vec);
    pstrfmt(&str, "from %V to %V", &start, &end);
    ```

    `chr` is one of the letters `C`, `J`, `K`, `M`, `N`, `O`, `Q`, `R`, `S`,
    `T`, `V`, `W`, `Y`, `Z`, `k`, `m`, `q`, `r`, `v` and `y`. The others are
    reserved for standard formatting options and the extensions from above.

    Register specifiers before other threads use them: the registry has no lock.
    Errors: EINVAL (also if `chr` is reserved).
*/
PSTR_API int pstrfmt_register(char chr, pstrfmt_fn *fn);

/** Concatenates a string formatted according to `fmt`.

    > This function supports formatting extensions.

    On error, `dst` is left unchanged.
    Errors: EINVAL, ENOMEM, ENOSYS (unknown encoding or a specifier that isn't
    registered), any error of a registered function.
*/
PSTR_API int pstrfmt(pstring_t *dst, const char *fmt, ...);
PSTR_API int pstrfmtv(pstring_t *dst, const char *fmt, va_list args);

/** Prints a formatted string to standard output.

    > This function supports formatting extensions.

    Errors: the errors of `pstrfmt`, stream error codes.
*/
PSTR_API int pstrprintf(const char *fmt, ...);
PSTR_API int pstrvprintf(const char *fmt, va_list args);

/** Prints a formatted string to standard error output.

    > This function supports formatting extensions.

    Errors: the errors of `pstrfmt`, stream error codes.
*/
PSTR_API int pstrerrorf(const char *fmt, ...);
PSTR_API int pstrverrorf(const char *fmt, va_list args);

/** Prints a formatted string to given character stream.

    > This function supports formatting extensions.

    Errors: the errors of `pstrfmt`, stream error codes.
*/
PSTR_API int pstrfprintf(pf_stream_t *stream, const char *fmt, ...);
PSTR_API int pstrvfprintf(pf_stream_t *stream, const char *fmt, va_list args);

/** Concatenates a string formatted by `fmt` using date and time from `src`.
    Errors: EINVAL, ENOMEM.
*/
PSTR_API int pstrftime(pstring_t *dst, const char *fmt, const struct tm *src);

/** Reads a date and time from `str` in the layout given by `fmt`, the
    counterpart of `pstrftime`, and stores it in `out`.

    `fmt` uses the `strftime` specifiers that don't depend on the locale:

    | Specifier | Reads |
    | --------- | ----- |
    | `%Y` | year, 1 to 4 digits |
    | `%y` | year of the century: 69-99 are 1969-1999, 00-68 are 2000-2068 |
    | `%m`, `%d`, `%e` | month (1-12), day of the month (1-31) |
    | `%j` | day of the year (1-366) |
    | `%H`, `%I`, `%M`, `%S` | hour (0-23), hour (1-12), minute, second (0-60) |
    | `%p` | `AM` or `PM`, for `%I` |
    | `%b`, `%h`, `%B` | month name, abbreviated or in full |
    | `%a`, `%A` | weekday name, abbreviated or in full |
    | `%u`, `%w` | weekday, 1-7 from Monday or 0-6 from Sunday |
    | `%z` | UTC offset: `Z`, `+hh`, `+hhmm` or `+hh:mm` |
    | `%F`, `%T`, `%D`, `%R` | `%Y-%m-%d`, `%H:%M:%S`, `%m/%d/%y`, `%H:%M` |
    | `%n`, `%t`, space | any amount of whitespace, also none |
    | `%%` | `%` |

    Names are English and matched without regard to case. Numbers may be
    preceded by spaces, like the output of `%e`. Any other character has to
    match itself.

    On success, fields missing from `fmt` are zero, except the day of the
    month (1) and `tm_isdst` (-1, unknown). The year defaults to 1900. `tm_wday` and
    `tm_yday` are computed from the date, which has to exist (no 31 April),
    and a weekday in `str` has to agree with it. The offset of `%z` is
    stored in seconds east of UTC in `offset`, if it's not `NULL`, or `0`
    if `fmt` has no `%z`. Nothing is converted to another time zone.

    If `length` is `NULL`, all of `str` has to match. Otherwise `str` may
    continue after the date, and the number of bytes read is stored there.

    ```c
    struct tm tm;
    long offset;
    pstrptime(&tm, &offset, PSTR("2026-12-09T14:05:00+01:00"), NULL,
              "%FT%T%z");
    ```

    Errors: EINVAL (also for a date that doesn't match `fmt`, and for
    specifiers that aren't supported, such as `%c` and `%Z`).
*/
PSTR_API int pstrptime(
    struct tm *out,
    long *offset,
    const pstring_t *str,
    size_t *length,
    const char *fmt
);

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
   These functions never throw. They are exported for pstring-serde. */
PSTR_API int pstr__read_int64(
    int64_t *out, const char **chr, const char *end, int base
);
PSTR_API int pstr__read_uint64(
    uint64_t *out, const char **chr, const char *end, int base
);
PSTR_API int pstr__read_double(double *out, const char **chr, const char *end);

#ifdef __cplusplus
}
#endif

#endif /* PSTRING_FORMAT_H */
