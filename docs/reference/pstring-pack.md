# Packing values into binary data

This module writes and reads binary records, such as file headers and
network packets. The layout is described by a format string, similar to the
one of Python's `struct` module:

```c
    pstring_t out = { 0 };
    pstrpack(&out, ">BBHHBx", 1, type, id, length, padding);

    uint32_t crc;
    pstring_t name, body;
    pstrunpack(&in, NULL, "<4xIH/s*s", &crc, &name, &body);
```

The first character is the byte order, which is required:

| Character | Byte order |
| --------- | ---------- |
| `<` | little-endian |
| `>`, `!` | big-endian (network) |
| `=` | the one of this machine |

It's followed by any number of items, optionally separated by whitespace.
Nothing is aligned, so use `x` for padding.

| Item | Bytes | Packing takes | Unpacking takes |
| ---- | ----- | ------------- | --------------- |
| `x` | 1 | nothing, writes a zero | nothing, skips any byte |
| `b`, `B` | 1 | `int` | `int8_t *`, `uint8_t *` |
| `h`, `H` | 2 | `int` | `int16_t *`, `uint16_t *` |
| `i`, `I` | 4 | `int32_t`, `uint32_t` | `int32_t *`, `uint32_t *` |
| `q`, `Q` | 8 | `int64_t`, `uint64_t` | `int64_t *`, `uint64_t *` |
| `?` | 1 | `int`, writes 0 or 1 | `bool *`, false only for 0 |
| `f` | 4 | `double` | `float *` |
| `d` | 8 | `double` | `double *` |
| `s` | 1 | `const pstring_t *` | `pstring_t *` |

A decimal number before an item is its count:

- `4x` is four bytes of padding.
- `16s` is one string in a field of 16 bytes. A shorter string is padded
  with zeros, which are not removed when unpacking.
- `4I` is an array of four numbers. It takes one pointer to the first
  element when packing too, here a `const uint32_t *`. This also holds for
  `1I`.

Strings can also have a variable length:

- `H/s` is a string after its length in bytes, stored as `H`. The length can
  be any of `B`, `H`, `I` and `Q`.
- `*s` is a string without a length, which takes the rest of the data when
  unpacking. It has to be the last item.

> Arguments can't be checked by the compiler. Cast integers that may have
> another type, for example `(uint64_t)size` for `Q`, since a wrong type is
> undefined behavior.

- [`pstrpack`](#pstrpack) — Concatenates values packed according to `fmt`.
- [`pstrunpack`](#pstrunpack) — Reads values packed according to `fmt` from the start of `src`.
- [`pstrpacksize`](#pstrpacksize) — Stores the number of bytes that `fmt` takes in `out`.

<a id="pstrpack"></a>

## `pstrpack`

```c
int pstrpack(pstring_t *dst, const char *fmt, ...);
int pstrpackv(pstring_t *dst, const char *fmt, va_list args);
```

Concatenates values packed according to `fmt`.

```c
const uint16_t ports[2] = { 80, 443 };
pstrpack(&dst, "<B2HB/s", 7, ports, PSTR("host"));
```

On error, `dst` is left unchanged.
that doesn't fit its item, or a size in `fmt` that is too large).

**Errors**

EINVAL (also for an invalid `fmt`), ENOMEM, ERANGE (a value or string

<a id="pstrunpack"></a>

## `pstrunpack`

```c
int pstrunpack(
    const pstring_t *src, size_t *length, const char *fmt, ...
);
int pstrunpackv(
    const pstring_t *src, size_t *length, const char *fmt, va_list args
);
```

Reads values packed according to `fmt` from the start of `src`.

If `length` is `NULL`, all of `src` has to match. Otherwise `src` can
continue with other data, and the number of bytes read is stored in
`length`. `ENODATA` means that `src` is too short, so when reading from a
stream, try again with more data:

```c
uint8_t type;
pstring_t body;
size_t length;

int rc = pstrunpack(&buffer, &length, ">BI/s", &type, &body);
if (rc == PSTRING_ENODATA)
    return read_more(&buffer);
```

A length inside of untrusted data can be as large as its type allows, so
limit how much you read before giving up.

Strings are slices of `src`: nothing is allocated, and they are valid as long
as its buffer is. Their previous values are not freed. If `src` is a slice,
it can also be one of the outputs, for example to keep the rest of it.

On error, `length` and all outputs are left unchanged.
is left), ENODATA, ERANGE (a size in `fmt` that is too large).

**Errors**

EINVAL (also for an invalid `fmt`, or if `length` is `NULL` and data

<a id="pstrpacksize"></a>

## `pstrpacksize`

```c
int pstrpacksize(size_t *out, const char *fmt);
```

Stores the number of bytes that `fmt` takes in `out`.

On error, `out` is left unchanged.
don't have a fixed size), ERANGE (a size that is too large).

**Errors**

EINVAL (also for an invalid `fmt`, or one with `/s` or `*s`, which

