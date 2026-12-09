/*  pstring - fully-featured string library for C

    Copyright 2025-2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#ifndef PSTRING_IO_H
#define PSTRING_IO_H

/** Module: Streaming and file I/O for pstrings.

    The `pf_stream_t` object can be used as a generic interface for interacting
    with byte streams. Unlike standard library `FILE`, `pf_stream_t` objects
    can use user-defined stream implementations such as network sockets,
    in-memory buffers, encoders and serializers.
*/

#ifndef PSTR_INLINE
    #define PSTR_INLINE static inline
#endif

#ifndef PSTR_API
    #define PSTR_API
#endif

#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Forward declarations */
typedef struct allocator_t allocator_t;
typedef struct pstring_t pstring_t;
typedef struct pf_stream_t pf_stream_t;

enum pstream_origin {
    PSTR_SEEK_SET,
    PSTR_SEEK_CUR,
    PSTR_SEEK_END,
};

/** Concatenates the contents of the file onto the end of `out`. The size of
    the file doesn't have to be known in advance, as with pipes and `/proc`.
    Errors: EINVAL, ENOMEM, ENOENT, EIO, other negated POSIX error codes.
*/
PSTR_API int pstrreadall(pstring_t *out, const char *path);

/** Writes the entire string `str` to the file at `path`, replacing it.
    Errors: EINVAL, ENOENT, EIO, other negated POSIX error codes.
*/
PSTR_API int pstrwriteall(const pstring_t *str, const char *path);

/** Writes the entire string `str` to the file at `path` like `pstrwriteall`,
    but never leaves a partially written file behind. The string is written to
    a temporary file in the same directory, which then replaces `path`. If
    anything fails, the previous file is left unchanged. If `path` is a symbolic
    link, the link is replaced and not the file it points to.
    Errors: EINVAL, ENOENT, ENOMEM, EIO, other negated POSIX error codes.
*/
PSTR_API int pstrwriteatomic(const pstring_t *str, const char *path);

/** Concatenates string formated by standard library functions to `dst`.
    Errors: EINVAL, ENOMEM, EIO.
*/
PSTR_API int pstrio_printf(pstring_t *dst, const char *fmt, ...);

/** Concatenates string formated by standard library functions to `dst`.
    Arguments are passed as a variable arguments list from `<stdarg.h>`.
    Errors: EINVAL, ENOMEM, EIO.
*/
PSTR_API int pstrio_vprintf(pstring_t *dst, const char *fmt, va_list args);

/** Initializes a stream that will read and write to the buffer
    of `str`, expanding it if needed. The stream must be released with
    `pf_stream_close`, which does NOT free `str`.

    Stream cursor will be at the end of the string.
    Errors: EINVAL, ENOMEM.
*/
PSTR_API int pf_stream_pstring(pf_stream_t *out, pstring_t *str);

/** Writes a `pstring_t` to `stream`.
    Errors: EINVAL, EIO.
*/
PSTR_API int pf_stream_putp(pf_stream_t *stream, const pstring_t *str);

/** Reads the next line from `stream` into `out`, replacing its contents. The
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
    `pstrreader_t`, or `pf_stream_fopen` and `pf_stream_from_file`, which
    are buffered.

    After an error, `out` contains the part of the line that was read.
    Errors: EINVAL, ENOMEM, ENOENT, stream error codes.
*/
PSTR_API int pstrgetline(pstring_t *out, pf_stream_t *stream);

/** Buffered line reader. It reads from its stream in blocks and hands out
    lines as slices of its buffer, so it's much faster than `pstrgetline`
    on unbuffered streams, but it reads ahead: the stream's position is past
    the lines that were returned.

    The fields are private; initialize it with `pstrreader_init`.
*/
typedef struct pstrreader {
    pf_stream_t *stream;
    allocator_t *allocator;
    char *buffer;
    size_t capacity;
    size_t start;   /* first byte that wasn't handed out */
    size_t end;     /* end of the data in the buffer */
    size_t scanned; /* bytes after `start` without a line feed */
    size_t max;
    int eof;
} pstrreader_t;

/** Prepares `reader` to read lines from `stream`, which has to outlive it.
    A line longer than `max` bytes, without its line ending, is an error
    (`0` means no limit, but then a stream without line feeds is read into
    memory whole). The buffer is taken from `alloc`, or the standard
    allocator if it's `NULL`, when the first line is read.

    Errors: EINVAL.
*/
PSTR_API int pstrreader_init(
    pstrreader_t *reader, pf_stream_t *stream, size_t max, allocator_t *alloc
);

/** Reads the next line, like `pstrgetline`: the line ending (`\n` or `\r\n`)
    is not included, the last line doesn't need one, and `PSTRING_ENOENT` is
    returned after the last line.

    `line` is replaced with a slice of the reader's buffer, without being
    freed. It stays valid until the next call or `pstrreader_free`.

    ```c
    pstrreader_t reader;
    pstring_t line;
    pstrreader_init(&reader, &stream, 1 << 20, NULL);
    while ((rc = pstrreader_getline(&reader, &line)) == PSTRING_OK)
        pstrprintf("%P\n", &line);
    pstrreader_free(&reader);
    ```

    After an error the reader can only be freed.
    Errors: EINVAL, ENOMEM, ENOENT, ERANGE (line longer than `max`), stream
    error codes.
*/
PSTR_API int pstrreader_getline(pstrreader_t *reader, pstring_t *line);

/** Changes `out` to a slice of the data that was read from the stream but
    not returned as a line yet, for example to read a body that follows
    the header lines. The slice is valid until the next call of
    `pstrreader_getline` or `pstrreader_free`.

    Errors: EINVAL.
*/
PSTR_API int pstrreader_buffered(const pstrreader_t *reader, pstring_t *out);

/** Releases the reader's buffer. The stream is not closed. */
PSTR_API void pstrreader_free(pstrreader_t *reader);

#ifdef __cplusplus
}
#endif

#endif
