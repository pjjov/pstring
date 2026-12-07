/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0

    Copyright 2026 Предраг Јовановић

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

    http://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
    See the License for the specific language governing permissions and
    limitations under the License.
*/

#include <pstring/core.h>
#include <pstring/encoding.h>
#include <pstring/io.h>
#include <pstring/transform.h>

#include <allocator.h>
#include <allocator_std.h>
#include <cpolyfill/io.h>

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#define PRINTF_BUFFER_SIZE 1024

int pstrreadall(pstring_t *out, const char *path) {
    if (!out || !path)
        return PSTRTHROW_EINVAL;

    void *data;
    size_t length;
    int rc = pf_read_file(path, &data, &length, &standard_allocator);
    if (rc)
        return PSTRTHROW(rc, NULL);

    rc = length > 0 && pstrreserve(out, length) ? PSTRING_ENOMEM : PSTRING_OK;
    if (rc == PSTRING_OK && length > 0) {
        memcpy(pstrend(out), data, length);
        pstr__setlen(out, pstrlen(out) + length);
    }

    pf_read_file_free(data, length, &standard_allocator);
    return rc;
}

int pstrwriteall(const pstring_t *str, const char *path) {
    if (!str || !path)
        return PSTRTHROW_EINVAL;

    int rc = pf_write_file(path, pstrbuf(str), pstrlen(str), 0);
    return rc ? PSTRTHROW(rc, NULL) : PSTRING_OK;
}

int pstrwriteatomic(const pstring_t *str, const char *path) {
    if (!str || !path)
        return PSTRTHROW_EINVAL;

    int rc = pf_write_file(path, pstrbuf(str), pstrlen(str), PF_WRITE_ATOMIC);
    return rc ? PSTRTHROW(rc, NULL) : PSTRING_OK;
}

int pstrgetline(pstring_t *out, pf_stream_t *stream) {
    if (!out || !stream)
        return PSTRTHROW_EINVAL;

    pstrclear(out);

    char chr;
    pf_ssize_t count;
    bool any = false;

    while ((count = pf_stream_read(stream, &chr, 1)) > 0) {
        any = true;

        if (chr == '\n') {
            if (pstrlen(out) > 0 && pstrend(out)[-1] == '\r')
                pstr__setlen(out, pstrlen(out) - 1);
            return PSTRING_OK;
        }

        if (pstrcatc(out, chr))
            return PSTRING_ENOMEM;
    }

    if (count < 0)
        return PSTRTHROW((int)count, NULL);
    return any ? PSTRING_OK : PSTRING_ENOENT;
}

int pf_stream_putp(pf_stream_t *stream, const pstring_t *str) {
    if (!stream || !str)
        return PSTRTHROW_EINVAL;
    if (pstrlen(str) == 0)
        return PSTRING_OK;

    int rc = pf_stream_write_all(stream, pstrbuf(str), pstrlen(str));
    return rc ? PSTRTHROW(rc, NULL) : PSTRING_OK;
}

int pstrio_vprintf(pstring_t *dst, const char *fmt, va_list args) {
    if (!dst || !fmt)
        return PSTRTHROW_EINVAL;

    size_t fmtlen = pstr__nlen(fmt, 4096);
    size_t len = fmtlen * 2;
    size_t req;
    va_list copy;

    do {
        req = len + 1;

        if (pstrreserve(dst, req))
            return PSTRTHROW_ENOMEM;

        va_copy(copy, args);
        int result = vsnprintf(pstrend(dst), req, fmt, copy);
        va_end(copy);

        if (result < 0)
            return PSTRTHROW_EIO;

        len = (size_t)result;
    } while (len >= req);

    pstr__setlen(dst, pstrlen(dst) + len);
    return PSTRING_OK;
}

int pstrio_printf(pstring_t *dst, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int result = pstrio_vprintf(dst, fmt, args);
    va_end(args);

    return result;
}

/* State of a stream on a pstring: the string and the position in it. */
struct str_stream {
    pstring_t *str;
    size_t index;
};

static pf_ssize_t str_read(void *ctx, void *buffer, size_t size) {
    struct str_stream *s = ctx;
    size_t length = pstrlen(s->str);
    size_t left = s->index < length ? length - s->index : 0;

    if (size > left)
        size = left;

    if (size > 0) {
        memcpy(buffer, &pstrbuf(s->str)[s->index], size);
        s->index += size;
    }

    return (pf_ssize_t)size;
}

static pf_ssize_t str_write(void *ctx, const void *buffer, size_t size) {
    struct str_stream *s = ctx;
    size_t length = pstrlen(s->str);

    if (size == 0)
        return 0;

    /* The position may lie past the end after a seek: fill the gap. */
    size_t end = s->index + size;
    if (end > length && pstrreserve(s->str, end - length))
        return PSTRING_ENOMEM;
    if (s->index > length)
        memset(&pstrbuf(s->str)[length], 0, s->index - length);

    memcpy(&pstrbuf(s->str)[s->index], buffer, size);
    s->index = end;

    if (end > length)
        pstr__setlen(s->str, end);

    return (pf_ssize_t)size;
}

static int64_t str_seek(void *ctx, int64_t offset, int origin) {
    struct str_stream *s = ctx;
    int64_t base;

    switch (origin) {
    case SEEK_SET:
        base = 0;
        break;
    case SEEK_CUR:
        base = (int64_t)s->index;
        break;
    case SEEK_END:
        base = (int64_t)pstrlen(s->str);
        break;
    default:
        return PSTRING_EINVAL;
    }

    if (offset < -base)
        return PSTRING_EINVAL;

    s->index = (size_t)(base + offset);
    return (int64_t)s->index;
}

static int str_close(void *ctx) {
    deallocate(&standard_allocator, ctx, sizeof(struct str_stream));
    return PSTRING_OK;
}

int pf_stream_pstring(pf_stream_t *out, pstring_t *str) {
    if (!out || !str)
        return PSTRTHROW_EINVAL;

    static const struct pf_stream_vt vtable = {
        .read = str_read,
        .write = str_write,
        .seek = str_seek,
        .close = str_close,
    };

    struct str_stream *s = allocate(&standard_allocator, sizeof(*s));
    if (!s)
        return PSTRTHROW_ENOMEM;

    s->str = str;
    s->index = pstrlen(str);

    int rc = pf_stream_init(out, &vtable, s);
    if (rc) {
        str_close(s);
        return PSTRTHROW(rc, NULL);
    }

    return PSTRING_OK;
}
