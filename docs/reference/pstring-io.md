# Streaming and file I/O for pstrings.

The `pf_stream_t` object can be used as a generic interface for interacting
with byte streams. Unlike standard library `FILE`, `pf_stream_t` objects
can use user-defined stream implementations such as network sockets,
in-memory buffers, encoders and serializers.

- [`pstrreadall`](#pstrreadall) — Concatenates the contents of the file onto the end of `out`.
- [`pstrwriteall`](#pstrwriteall) — Writes the entire string `str` to the file at `path`, replacing it.
- [`pstrwriteatomic`](#pstrwriteatomic) — Writes the entire string `str` to the file at `path` like `pstrwriteall`, but never leaves a partially written file behind.
- [`pstrio_printf`](#pstrio_printf) — Concatenates string formated by standard library functions to `dst`.
- [`pstrio_vprintf`](#pstrio_vprintf) — Concatenates string formated by standard library functions to `dst`.
- [`pf_stream_pstring`](#pf_stream_pstring) — Initializes a stream that will read and write to the buffer of `str`, expanding it if needed.
- [`pf_stream_putp`](#pf_stream_putp) — Writes a `pstring_t` to `stream`.
- [`pstrgetline`](#pstrgetline) — Reads the next line from `stream` into `out`, replacing its contents.
- [`pstrreader_t`](#pstrreader_t) — Buffered line reader.
- [`pstrreader_init`](#pstrreader_init) — Prepares `reader` to read lines from `stream`, which has to outlive it.
- [`pstrreader_getline`](#pstrreader_getline) — Reads the next line, like `pstrgetline`: the line ending (`\n` or `\r\n`) is not included, the last line doesn't need one, and `PSTRING_ENOENT` is returned after the last line.
- [`pstrreader_buffered`](#pstrreader_buffered) — Changes `out` to a slice of the data that was read from the stream but not returned as a line yet, for example to read a body that follows the header lines.
- [`pstrreader_free`](#pstrreader_free) — Releases the reader's buffer.

<a id="pstrreadall"></a>

## `pstrreadall`

```c
int pstrreadall(pstring_t *out, const char *path);
```

Concatenates the contents of the file onto the end of `out`. The size of
the file doesn't have to be known in advance, as with pipes and `/proc`.

**Errors**

EINVAL, ENOMEM, ENOENT, EIO, other negated POSIX error codes.

<a id="pstrwriteall"></a>

## `pstrwriteall`

```c
int pstrwriteall(const pstring_t *str, const char *path);
```

Writes the entire string `str` to the file at `path`, replacing it.

**Errors**

EINVAL, ENOENT, EIO, other negated POSIX error codes.

<a id="pstrwriteatomic"></a>

## `pstrwriteatomic`

```c
int pstrwriteatomic(const pstring_t *str, const char *path);
```

Writes the entire string `str` to the file at `path` like [`pstrwriteall`](#pstrwriteall),
but never leaves a partially written file behind. The string is written to
a temporary file in the same directory, which then replaces `path`. If
anything fails, the previous file is left unchanged. If `path` is a symbolic
link, the link is replaced and not the file it points to.

**Errors**

EINVAL, ENOENT, ENOMEM, EIO, other negated POSIX error codes.

<a id="pstrio_printf"></a>

## `pstrio_printf`

```c
int pstrio_printf(pstring_t *dst, const char *fmt, ...);
```

Concatenates string formated by standard library functions to `dst`.

**Errors**

EINVAL, ENOMEM, EIO.

<a id="pstrio_vprintf"></a>

## `pstrio_vprintf`

```c
int pstrio_vprintf(pstring_t *dst, const char *fmt, va_list args);
```

Concatenates string formated by standard library functions to `dst`.
Arguments are passed as a variable arguments list from `<stdarg.h>`.

**Errors**

EINVAL, ENOMEM, EIO.

<a id="pf_stream_pstring"></a>

## `pf_stream_pstring`

```c
int pf_stream_pstring(pf_stream_t *out, pstring_t *str);
```

Initializes a stream that will read and write to the buffer
of `str`, expanding it if needed. The stream must be released with
`pf_stream_close`, which does NOT free `str`.

Stream cursor will be at the end of the string.

**Errors**

EINVAL, ENOMEM.

<a id="pf_stream_putp"></a>

## `pf_stream_putp`

```c
int pf_stream_putp(pf_stream_t *stream, const pstring_t *str);
```

Writes a `pstring_t` to `stream`.

**Errors**

EINVAL, EIO.

<a id="pstrgetline"></a>

## `pstrgetline`

```c
int pstrgetline(pstring_t *out, pf_stream_t *stream);
```

Reads the next line from `stream` into `out`, replacing its contents. The
line ending, `\n` or `\r\n`, is not included. The last line doesn't need
to have one. If there are no more lines, `PSTRING_ENOENT` is returned.

```c
pstring_t line = { 0 };
while ((rc = pstrgetline(&line, &stream)) == PSTRING_OK)
    pstrprintf("%P\n", &line);
pstrfree(&line);
```

Bytes are read one at a time, so nothing after the line is consumed. Streams
from `pf_stream_from_fd` make a system call for each of them; prefer
[`pstrreader_t`](#pstrreader_t), or `pf_stream_fopen` and `pf_stream_from_file`, which
are buffered.

After an error, `out` contains the part of the line that was read.

**Errors**

EINVAL, ENOMEM, ENOENT, stream error codes.

<a id="pstrreader_t"></a>

## `pstrreader_t`

```c
typedef struct pstrreader {
    pf_stream_t *stream;
    allocator_t *allocator;
    char *buffer;
    size_t capacity;
    size_t start;
    size_t end;
    size_t scanned;
    size_t max;
    int eof;
} pstrreader_t;
```

Buffered line reader. It reads from its stream in blocks and hands out
lines as slices of its buffer, so it's much faster than [`pstrgetline`](#pstrgetline)
on unbuffered streams, but it reads ahead: the stream's position is past
the lines that were returned.

The fields are private; initialize it with [`pstrreader_init`](#pstrreader_init).

<a id="pstrreader_init"></a>

## `pstrreader_init`

```c
int pstrreader_init(
    pstrreader_t *reader, pf_stream_t *stream, size_t max, allocator_t *alloc
);
```

Prepares `reader` to read lines from `stream`, which has to outlive it.
A line longer than `max` bytes, without its line ending, is an error
(`0` means no limit, but then a stream without line feeds is read into
memory whole). The buffer is taken from `alloc`, or the standard
allocator if it's `NULL`, when the first line is read.

**Errors**

EINVAL.

<a id="pstrreader_getline"></a>

## `pstrreader_getline`

```c
int pstrreader_getline(pstrreader_t *reader, pstring_t *line);
```

Reads the next line, like [`pstrgetline`](#pstrgetline): the line ending (`\n` or `\r\n`)
is not included, the last line doesn't need one, and `PSTRING_ENOENT` is
returned after the last line.

`line` is replaced with a slice of the reader's buffer, without being
freed. It stays valid until the next call or [`pstrreader_free`](#pstrreader_free).

```c
pstrreader_t reader;
pstring_t line;
pstrreader_init(&reader, &stream, 1 << 20, NULL);
while ((rc = pstrreader_getline(&reader, &line)) == PSTRING_OK)
    pstrprintf("%P\n", &line);
pstrreader_free(&reader);
```

After an error the reader can only be freed.
error codes.

**Errors**

EINVAL, ENOMEM, ENOENT, ERANGE (line longer than `max`), stream

<a id="pstrreader_buffered"></a>

## `pstrreader_buffered`

```c
int pstrreader_buffered(const pstrreader_t *reader, pstring_t *out);
```

Changes `out` to a slice of the data that was read from the stream but
not returned as a line yet, for example to read a body that follows
the header lines. The slice is valid until the next call of
[`pstrreader_getline`](#pstrreader_getline) or [`pstrreader_free`](#pstrreader_free).

**Errors**

EINVAL.

<a id="pstrreader_free"></a>

## `pstrreader_free`

```c
void pstrreader_free(pstrreader_t *reader);
```

Releases the reader's buffer. The stream is not closed.

