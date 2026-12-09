/*  pstring - fully-featured string library for C

    Copyright 2025-2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include <cpolyfill/assert.h>
#include <cpolyfill/io.h>
#include <cpolyfill/test.h>

#include <stdint.h>
#include <string.h>
#include <time.h>

#include <pstring/io.h>
#include <pstring/pstring.h>

#define BUF_SIZE 256

int test_io_read(int seed, int rep) {
    char buffer[BUF_SIZE];
    pstring_t *string = PSTR("Hello, world!");
    pf_stream_t stream;

    PF_ASSERT_ALWAYS_EQ(pf_stream_pstring(&stream, string), 0);
    PF_ASSERT_ALWAYS_EQ(pf_stream_seek(&stream, 0, PSTR_SEEK_SET), 0);
    PF_ASSERT_ALWAYS(0 == pf_stream_tell(&stream));

    PF_ASSERT_ALWAYS(5 == pf_stream_read(&stream, buffer, 5));
    PF_ASSERT_ALWAYS(5 == pf_stream_tell(&stream));
    PF_ASSERT_ALWAYS_MEM_EQ(buffer, pstrbuf(string), 5);

    PF_ASSERT_ALWAYS(
        pstrlen(string) - 5 == pf_stream_read(&stream, buffer, BUF_SIZE)
    );
    PF_ASSERT_ALWAYS(pstrlen(string) == pf_stream_tell(&stream));
    PF_ASSERT_ALWAYS_MEM_EQ(buffer, &pstrbuf(string)[5], pstrlen(string) - 5);

    PF_ASSERT_ALWAYS_EQ(pf_stream_seek(&stream, 0, PSTR_SEEK_SET), 0);
    PF_ASSERT_ALWAYS(0 == pf_stream_tell(&stream));
    PF_ASSERT_ALWAYS(5 == pf_stream_read(&stream, buffer, 5));
    PF_ASSERT_ALWAYS(5 == pf_stream_tell(&stream));
    PF_ASSERT_ALWAYS_MEM_EQ(buffer, pstrbuf(string), 5);

    PF_ASSERT_ALWAYS_EQ(pf_stream_seek(&stream, -5, PSTR_SEEK_CUR), 0);
    PF_ASSERT_ALWAYS(0 == pf_stream_tell(&stream));
    PF_ASSERT_ALWAYS_EQ(
        pf_stream_seek(&stream, 0, PSTR_SEEK_END), pstrlen(string)
    );
    PF_ASSERT_ALWAYS(pstrlen(string) == pf_stream_tell(&stream));

    pf_stream_close(&stream);
    return 0;
}

int test_io_write(int seed, int rep) {
    pstring_t buffer;
    pstring_t *string = &buffer;
    pf_stream_t stream;

    PF_ASSERT_ALWAYS_EQ(pstrnew(&buffer, "Hello, world!", 0, NULL), 0);
    PF_ASSERT_ALWAYS_EQ(pf_stream_pstring(&stream, string), 0);

    PF_ASSERT_ALWAYS(3 == pf_stream_write(&stream, "abc", 3));
    PF_ASSERT_ALWAYS(pstrlen(string) == pf_stream_tell(&stream));
    PF_ASSERT_ALWAYS_MEM_EQ("abc", &pstrend(string)[-3], 3);
    PF_ASSERT_ALWAYS(pstrlen(string) == 16);

    PF_ASSERT_ALWAYS_EQ(pf_stream_seek(&stream, 0, PSTR_SEEK_SET), 0);
    PF_ASSERT_ALWAYS(0 == pf_stream_tell(&stream));

    PF_ASSERT_ALWAYS(4 == pf_stream_write(&stream, "ABCD", 4));
    PF_ASSERT_ALWAYS(4 == pf_stream_tell(&stream));
    PF_ASSERT_ALWAYS(pstrlen(string) == 16);
    PF_ASSERT_ALWAYS_MEM_EQ(
        "ABCDo, world!abc", pstrbuf(string), pstrlen(string)
    );

    PF_ASSERT_ALWAYS_EQ(pf_stream_seek(&stream, -3, PSTR_SEEK_CUR), 1);
    PF_ASSERT_ALWAYS(1 == pf_stream_tell(&stream));
    PF_ASSERT_ALWAYS_EQ(
        pf_stream_seek(&stream, 0, PSTR_SEEK_END), pstrlen(string)
    );
    PF_ASSERT_ALWAYS(pstrlen(string) == pf_stream_tell(&stream));

    pf_stream_close(&stream);
    return 0;
}

int test_io_format(int seed, int rep) {
    pstring_t buf = { 0 };
    pstring_t str = PSTRWRAP("Hello");
    struct tm tp = { .tm_mday = 31 };
    int8_t byte = 3;

    PF_ASSERT_ALWAYS_EQ(pstrfmt(&buf, "%P %D %.2Ib", &str, "%d", &tp, byte), 0);
    PF_ASSERT_ALWAYS(pstrequals(&buf, "Hello 31 03", 0));

    pstrclear(&buf);

    PF_ASSERT_ALWAYS_EQ(
        pstrfmt(
            &buf, "%!html%P world! Bye %!*%s!", PSTR("<Hello>"), "hex", "world"
        ),
        0
    );

    PF_ASSERT_ALWAYS(
        pstrequals(&buf, "&lt;Hello&gt; world! Bye 776F726C64!", 0)
    );

    pstrfree(&buf);
    return 0;
}

int test_io_files(int seed, int rep) {
    const char *path = "pstring-test-files.tmp";
    pstring_t str = { 0 };
    remove(path);

    PF_ASSERT_ALWAYS(PSTRING_ENOENT == pstrreadall(&str, path));
    PF_ASSERT_ALWAYS(pstrwriteall(PSTR("x"), "missing-directory/file") < 0);

    PF_ASSERT_ALWAYS_EQ(pstrwriteall(PSTR("a\r\n\0b"), path), 0);
    PF_ASSERT_ALWAYS_EQ(pstrcats(&str, ">", 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrreadall(&str, path), 0);
    PF_ASSERT_ALWAYS(pstrequal(&str, PSTR(">a\r\n\0b")));

    PF_ASSERT_ALWAYS_EQ(pstrwriteall(PSTR(""), path), 0);
    PF_ASSERT_ALWAYS_EQ(pstrreadall(&str, path), 0);
    PF_ASSERT_ALWAYS(pstrlen(&str) == 6);

#ifdef __linux__
    /* errors that only show up when the file is flushed */
    PF_ASSERT_ALWAYS(pstrwriteall(PSTR("x"), "/dev/full") < 0);

    /* files that don't report their size */
    pstrclear(&str);
    PF_ASSERT_ALWAYS_EQ(pstrreadall(&str, "/proc/self/status"), 0);
    PF_ASSERT_ALWAYS(pstrlen(&str) > 0);
#endif

    PF_ASSERT_ALWAYS_EQ(remove(path), 0);
    pstrfree(&str);
    return 0;
}

int test_io_atomic(int seed, int rep) {
    const char *path = "pstring-test-atomic.tmp";
    pstring_t str = { 0 };

    PF_ASSERT_ALWAYS_EQ(pstrwriteatomic(PSTR("first version"), path), 0);
    PF_ASSERT_ALWAYS_EQ(pstrwriteatomic(PSTR("second"), path), 0);
    PF_ASSERT_ALWAYS_EQ(pstrreadall(&str, path), 0);
    PF_ASSERT_ALWAYS(pstrequals(&str, "second", 0));
    PF_ASSERT_ALWAYS(pstrwriteatomic(PSTR("x"), "missing-directory/f") < 0);
    PF_ASSERT_ALWAYS_EQ(pstrwriteatomic(NULL, path), PSTRING_EINVAL);

    PF_ASSERT_ALWAYS_EQ(remove(path), 0);
    pstrfree(&str);
    return 0;
}

int test_io_getline(int seed, int rep) {
    pstring_t src = PSTRWRAP(
        "first\n\r\nthis line is too long to be stored inline\r\n a\rb \n\nlast"
    );
    static const char *const expected[] = {
        "first",  "", "this line is too long to be stored inline",
        " a\rb ", "", "last",
    };
    pstring_t line = { 0 };
    pf_stream_t stream;

    PF_ASSERT_ALWAYS_EQ(pf_stream_pstring(&stream, &src), 0);
    PF_ASSERT_ALWAYS_EQ(pstrgetline(&line, &stream), PSTRING_ENOENT);
    PF_ASSERT_ALWAYS_EQ(pf_stream_seek(&stream, 0, PSTR_SEEK_SET), 0);

    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); i++) {
        PF_ASSERT_ALWAYS_EQ(pstrgetline(&line, &stream), 0);
        PF_ASSERT_ALWAYS_STR_EQ(pstrbuf(&line), expected[i]);
    }

    PF_ASSERT_ALWAYS_EQ(pstrgetline(&line, &stream), PSTRING_ENOENT);
    PF_ASSERT_ALWAYS(pstrlen(&line) == 0);
    pf_stream_close(&stream);

    /* a newline at the end doesn't start another line */
    src = PSTRWRAP("a\n");
    PF_ASSERT_ALWAYS_EQ(pf_stream_pstring(&stream, &src), 0);
    PF_ASSERT_ALWAYS_EQ(pf_stream_seek(&stream, 0, PSTR_SEEK_SET), 0);
    PF_ASSERT_ALWAYS_EQ(pstrgetline(&line, &stream), 0);
    PF_ASSERT_ALWAYS_EQ(pstrgetline(&line, &stream), PSTRING_ENOENT);
    pf_stream_close(&stream);

    pstrfree(&line);
    return 0;
}

/* A stream that returns at most `chunk` bytes per read, to put line endings
   on the edges of reads. */
typedef struct chunked_t {
    const char *text;
    size_t length;
    size_t pos;
    size_t chunk;
    int fail;
} chunked_t;

static pf_ssize_t chunked_read(void *ctx, void *buf, size_t n) {
    chunked_t *c = ctx;
    if (c->pos == c->length && c->fail)
        return PSTRING_EIO;

    size_t count = c->length - c->pos;
    if (count > n)
        count = n;
    if (count > c->chunk)
        count = c->chunk;
    memcpy(buf, c->text + c->pos, count);
    c->pos += count;
    return (pf_ssize_t)count;
}

static const struct pf_stream_vt chunked_vt = {
    chunked_read, NULL, NULL, NULL, NULL
};

static void chunked_open(
    pf_stream_t *stream, chunked_t *c, const char *text, size_t chunk
) {
    *c = (chunked_t) { text, strlen(text), 0, chunk, 0 };
    pf_stream_init(stream, &chunked_vt, c);
}

int test_io_reader(int seed, int rep) {
    static const char text[] = "one\r\ntwo\n\nthree\rx\nlast";
    static const char *lines[] = { "one", "two", "", "three\rx", "last" };

    pstrreader_t reader;
    pstring_t line;
    pf_stream_t stream;
    chunked_t c;

    for (size_t chunk = 1; chunk <= sizeof(text); chunk++) {
        chunked_open(&stream, &c, text, chunk);
        PF_ASSERT_ALWAYS_EQ(pstrreader_init(&reader, &stream, 0, NULL), 0);

        for (size_t i = 0; i < 5; i++) {
            PF_ASSERT_ALWAYS_EQ(pstrreader_getline(&reader, &line), 0);
            PF_ASSERT_ALWAYS(pstrequals(&line, lines[i], 0));
            PF_ASSERT_ALWAYS(!pstrowned(&line) || pstrlen(&line) == 0);
        }
        PF_ASSERT_ALWAYS_EQ(pstrreader_getline(&reader, &line), PSTRING_ENOENT);
        PF_ASSERT_ALWAYS(pstrlen(&line) == 0);
        PF_ASSERT_ALWAYS_EQ(pstrreader_getline(&reader, &line), PSTRING_ENOENT);
        pstrreader_free(&reader);
    }

    /* empty streams, and a line feed at the end */
    chunked_open(&stream, &c, "", 4);
    pstrreader_init(&reader, &stream, 0, NULL);
    PF_ASSERT_ALWAYS_EQ(pstrreader_getline(&reader, &line), PSTRING_ENOENT);
    pstrreader_free(&reader);

    chunked_open(&stream, &c, "a\n", 4);
    pstrreader_init(&reader, &stream, 0, NULL);
    PF_ASSERT_ALWAYS_EQ(pstrreader_getline(&reader, &line), 0);
    PF_ASSERT_ALWAYS(pstrequals(&line, "a", 0));
    PF_ASSERT_ALWAYS_EQ(pstrreader_getline(&reader, &line), PSTRING_ENOENT);
    pstrreader_free(&reader);

    /* lines longer than the buffer */
    pstring_t big = { 0 };
    for (int i = 0; i < 3000; i++)
        pstrcats(&big, "abc", 3);
    pstrcats(&big, "\nshort\n", 0);
    pstrterm(&big, NULL);
    chunked_open(&stream, &c, pstrbuf(&big), 1000);
    pstrreader_init(&reader, &stream, 0, NULL);
    PF_ASSERT_ALWAYS_EQ(pstrreader_getline(&reader, &line), 0);
    PF_ASSERT_ALWAYS(pstrlen(&line) == 9000);
    PF_ASSERT_ALWAYS_EQ(pstrreader_getline(&reader, &line), 0);
    PF_ASSERT_ALWAYS(pstrequals(&line, "short", 0));
    pstrreader_free(&reader);

    /* the limit counts the line without its ending */
    chunked_open(&stream, &c, "abcd\r\nabcde\n", 2);
    pstrreader_init(&reader, &stream, 4, NULL);
    PF_ASSERT_ALWAYS_EQ(pstrreader_getline(&reader, &line), 0);
    PF_ASSERT_ALWAYS(pstrequals(&line, "abcd", 0));
    PF_ASSERT_ALWAYS_EQ(pstrreader_getline(&reader, &line), PSTRING_ERANGE);
    pstrreader_free(&reader);

    chunked_open(&stream, &c, pstrbuf(&big), 1000);
    pstrreader_init(&reader, &stream, 100, NULL);
    PF_ASSERT_ALWAYS_EQ(pstrreader_getline(&reader, &line), PSTRING_ERANGE);
    PF_ASSERT_ALWAYS(c.pos < 9000);
    pstrreader_free(&reader);
    pstrfree(&big);

    /* data after the lines that were read */
    chunked_open(&stream, &c, "header\n\nbody", 64);
    pstrreader_init(&reader, &stream, 0, NULL);
    PF_ASSERT_ALWAYS_EQ(pstrreader_getline(&reader, &line), 0);
    PF_ASSERT_ALWAYS_EQ(pstrreader_getline(&reader, &line), 0);
    PF_ASSERT_ALWAYS(pstrlen(&line) == 0);
    PF_ASSERT_ALWAYS_EQ(pstrreader_buffered(&reader, &line), 0);
    PF_ASSERT_ALWAYS(pstrequals(&line, "body", 0));
    pstrreader_free(&reader);

    /* stream errors are passed on */
    chunked_open(&stream, &c, "a\nb", 64);
    c.fail = 1;
    pstrreader_init(&reader, &stream, 0, NULL);
    PF_ASSERT_ALWAYS_EQ(pstrreader_getline(&reader, &line), 0);
    PF_ASSERT_ALWAYS_EQ(pstrreader_getline(&reader, &line), PSTRING_EIO);
    pstrreader_free(&reader);
    pstrreader_free(NULL);

    PF_ASSERT_ALWAYS_EQ(
        pstrreader_init(NULL, &stream, 0, NULL), PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS_EQ(
        pstrreader_init(&reader, NULL, 0, NULL), PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS_EQ(pstrreader_getline(NULL, &line), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrreader_buffered(NULL, &line), PSTRING_EINVAL);
    return 0;
}

const pf_test_t suite_io[] = {
    { test_io_read, "/pstring/io/read" },
    { test_io_write, "/pstring/io/write" },
    { test_io_format, "/pstring/io/format" },
    { test_io_files, "/pstring/io/files" },
    { test_io_atomic, "/pstring/io/atomic" },
    { test_io_getline, "/pstring/io/getline" },
    { test_io_reader, "/pstring/io/reader" },
    { 0 },
};
