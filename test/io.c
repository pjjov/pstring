/*  pstring - fully-featured string library for C

    Copyright 2025-2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include <cpolyfill/assert.h>
#include <cpolyfill/io.h>
#include <cpolyfill/test.h>

#include <stdint.h>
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

const pf_test_t suite_io[] = {
    { test_io_read, "/pstring/io/read" },
    { test_io_write, "/pstring/io/write" },
    { test_io_format, "/pstring/io/format" },
    { test_io_files, "/pstring/io/files" },
    { 0 },
};
