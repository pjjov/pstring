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

#include <pstring/encoding.h>
#include <pstring/io.h>
#include <pstring/object.h>
#include <pstring/pstring.h>
#include <pstring/serde.h>

#include <allocator.h>
#include <allocator_std.h>
#include <cpolyfill/io.h>

#include "../../stream.h"
#include "backend.h"
#include "number.h"

#include <string.h>

#define JSON_BUFFER_SIZE 4096
#define JSON_EOF 0

/* ==================================================================
   lexer

   The text of a token is copied out of the read buffer, so it may be of
   any length and stays valid while the buffer is refilled.
   ================================================================== */

struct json_reader {
    pf_stream_t *stream;
    size_t start;
    size_t end;
    size_t line; /* newlines skipped so far */
    int eof;
    char buf[JSON_BUFFER_SIZE];
};

/* Makes at least one byte available; false at the end of the input. A
   read error ends the input too. */
static int json_fill(struct json_reader *json) {
    if (json->start < json->end)
        return PSTRING_TRUE;
    if (json->eof)
        return PSTRING_FALSE;

    pf_ssize_t got = pf_stream_read(json->stream, json->buf, JSON_BUFFER_SIZE);

    json->start = 0;
    json->end = got > 0 ? (size_t)got : 0;
    json->eof = got <= 0;
    return got > 0;
}

static int json_peek(struct json_reader *json) {
    return json_fill(json) ? (unsigned char)json->buf[json->start] : -1;
}

static int json_append(pstring_t *out, const char *text, size_t len) {
    return len > 0 ? pstrcats(out, text, len) : PSTRING_OK;
}

/* Reads the raw, still escaped, text of a string after its quote. */
static int json_read_string(struct json_reader *json, pstring_t *out) {
    int escape = PSTRING_FALSE;

    while (json_fill(json)) {
        size_t i = json->start;

        for (; i < json->end; i++) {
            unsigned char c = (unsigned char)json->buf[i];

            if (c < 0x20)
                return PSTRING_EINVAL;

            if (escape)
                escape = PSTRING_FALSE;
            else if (c == '\\')
                escape = PSTRING_TRUE;
            else if (c == '"')
                break;
        }

        if (json_append(out, &json->buf[json->start], i - json->start))
            return PSTRING_ENOMEM;

        if (i < json->end) {
            json->start = i + 1;
            return '"';
        }

        json->start = i;
    }

    return PSTRING_EINVAL;
}

static int json_isnumber(char c) {
    return pstr__isdigit(c) || c == '-' || c == '+' || c == '.' || c == 'e'
        || c == 'E';
}

/* Reads the characters a number can hold; the grammar is checked later. */
static int json_read_number(struct json_reader *json, pstring_t *out) {
    while (json_fill(json)) {
        size_t i = json->start;

        while (i < json->end && json_isnumber(json->buf[i]))
            i++;

        if (json_append(out, &json->buf[json->start], i - json->start))
            return PSTRING_ENOMEM;

        int stopped = i < json->end;
        json->start = i;

        if (stopped)
            break;
    }

    return 'd';
}

static int json_read_keyword(
    struct json_reader *json, const char *kw, int kind
) {
    for (; *kw; kw++) {
        if (json_peek(json) != *kw)
            return PSTRING_EINVAL;
        json->start++;
    }

    return kind;
}

/* Returns the kind of the next token: its first character, 'd' for a
   number, JSON_EOF, or a negative error code. */
static int json_read_token(struct json_reader *json, pstring_t *out) {
    int c;

    while ((c = json_peek(json)) == ' ' || c == '\n' || c == '\r'
           || c == '\t') {
        json->line += c == '\n';
        json->start++;
    }

    switch (c) {
    case -1:
        return JSON_EOF;
    case '{':
    case '}':
    case '[':
    case ']':
    case ':':
    case ',':
        json->start++;
        return c;
    case '"':
        json->start++;
        return json_read_string(json, out);
    case 't':
        return json_read_keyword(json, "true", 't');
    case 'f':
        return json_read_keyword(json, "false", 'f');
    case 'n':
        return json_read_keyword(json, "null", 'n');
    default:
        if (c == '-' || pstr__isdigit((char)c))
            return json_read_number(json, out);
        return PSTRING_EINVAL;
    }
}

/* ==================================================================
   format state
   ================================================================== */

/* What the reader expects next. */
enum json_expect {
    EXPECT_VALUE,      /* the root, after ':' or after ',' in a list */
    EXPECT_FIRST_KEY,  /* after '{': a key or '}' */
    EXPECT_KEY,        /* after ',' in a dict */
    EXPECT_FIRST_ITEM, /* after '[': a value or ']' */
    EXPECT_AFTER,      /* after a value: ',', the closer or the end */
    EXPECT_DONE,
};

struct json_state {
    /* reader */
    struct json_reader rd;
    int expect;
    pstring_t raw;    /* text of the current token, still escaped */
    pstring_t text;   /* decoded string value */
    pstring_t closer; /* '}' or ']' for each open container */

    /* writer */
    int indent;
    int depth;
    int first;    /* nothing written yet in the current container */
    int afterKey; /* a key was written, its value comes next */
};

static int json_open(pserde_t *s) {
    struct json_state *j = allocate(&standard_allocator, sizeof(*j));

    if (!j)
        return PSTRING_ENOMEM;

    memset(j, 0, sizeof(*j));
    j->rd.stream = s->stream;
    j->indent = s->indent > 0 ? s->indent : 0;
    j->expect = EXPECT_VALUE;
    s->format_data = j;
    return PSTRING_OK;
}

static void json_close(pserde_t *s) {
    struct json_state *j = s->format_data;

    if (j) {
        pstrfree(&j->raw);
        pstrfree(&j->text);
        pstrfree(&j->closer);
        deallocate(&standard_allocator, j, sizeof(*j));
        s->format_data = NULL;
    }
}

/* ==================================================================
   reader
   ================================================================== */

/* Decodes the raw text of the current string token into `out`. */
static int json_decode(struct json_state *j, pstring_t *out) {
    pstrclear(out);

    if (pstrlen(&j->raw) > 0 && pstrdec_json(out, &j->raw))
        return PSTRING_EOBJECT;

    return PSTRING_OK;
}

static int json_scalar(struct json_state *j, int kind, pserde_scan_t *t) {
    int rc;

    switch (kind) {
    case '"':
        if ((rc = json_decode(j, &j->text)))
            return rc;
        return pstrobj_wrap_pstring(t->scalar, &j->text);
    case 't':
    case 'f':
        return pstrobj_set_bool(t->scalar, kind == 't');
    case 'n':
        return pstrobj_set_null(t->scalar);
    case 'd':
        rc = pstr__parse_number(t->scalar, pstrbuf(&j->raw), pstrlen(&j->raw));
        return rc == PSTRING_EINVAL ? PSTRING_EOBJECT : rc;
    default:
        return PSTRING_EOBJECT;
    }
}

static char json_top(struct json_state *j) {
    size_t n = pstrlen(&j->closer);
    return n > 0 ? pstrget(&j->closer, n - 1) : '\0';
}

static int json_close_container(struct json_state *j, pserde_scan_t *t) {
    pstr__setlen(&j->closer, pstrlen(&j->closer) - 1);
    j->expect = EXPECT_AFTER;
    t->token = PSERDE_TOKEN_CLOSE;
    return PSTRING_OK;
}

static int json_value(struct json_state *j, int kind, pserde_scan_t *t) {
    if (kind == '{' || kind == '[') {
        if (pstrcatc(&j->closer, kind == '{' ? '}' : ']'))
            return PSTRING_ENOMEM;

        j->expect = kind == '{' ? EXPECT_FIRST_KEY : EXPECT_FIRST_ITEM;
        t->token = kind == '{' ? PSERDE_TOKEN_BEGIN_DICT
                               : PSERDE_TOKEN_BEGIN_LIST;
        return PSTRING_OK;
    }

    j->expect = EXPECT_AFTER;
    t->token = PSERDE_TOKEN_SCALAR;
    return json_scalar(j, kind, t);
}

static int json_scan(struct json_state *j, pserde_scan_t *t) {
    int kind, rc;

    for (;;) {
        if (j->expect == EXPECT_DONE) {
            t->token = PSERDE_TOKEN_END;
            return PSTRING_OK;
        }

        pstrclear(&j->raw);
        kind = json_read_token(&j->rd, &j->raw);

        if (kind == PSTRING_ENOMEM)
            return kind;
        if (kind < 0)
            return PSTRING_EOBJECT;

        switch (j->expect) {
        case EXPECT_FIRST_ITEM:
            if (kind == ']')
                return json_close_container(j, t);
            /* fallthrough */
        case EXPECT_VALUE:
            if (kind == JSON_EOF || kind == ']' || kind == '}' || kind == ','
                || kind == ':')
                return PSTRING_EOBJECT;
            return json_value(j, kind, t);

        case EXPECT_FIRST_KEY:
            if (kind == '}')
                return json_close_container(j, t);
            /* fallthrough */
        case EXPECT_KEY:
            if (kind != '"')
                return PSTRING_EOBJECT;
            if ((rc = json_decode(j, t->key)))
                return rc;

            pstrclear(&j->raw);
            if (json_read_token(&j->rd, &j->raw) != ':')
                return PSTRING_EOBJECT;

            j->expect = EXPECT_VALUE;
            t->token = PSERDE_TOKEN_KEY;
            return PSTRING_OK;

        case EXPECT_AFTER:
            if (json_top(j) == '\0') {
                if (kind != JSON_EOF)
                    return PSTRING_EOBJECT;
                j->expect = EXPECT_DONE;
                continue;
            }

            if (kind == json_top(j))
                return json_close_container(j, t);
            if (kind != ',')
                return PSTRING_EOBJECT;

            j->expect = json_top(j) == '}' ? EXPECT_KEY : EXPECT_VALUE;
            continue;

        default:
            return PSTRING_EOBJECT;
        }
    }
}

/* ==================================================================
   writer
   ================================================================== */

static int json_newline(struct json_state *j, pf_stream_t *s, int depth) {
    static const char spaces[] = "                                ";
    size_t count = (size_t)j->indent * (size_t)depth;
    int rc;

    if (j->indent <= 0)
        return PSTRING_OK;

    if ((rc = pf_stream_putc(s, '\n')))
        return rc;

    while (count > 0) {
        size_t n = count < sizeof(spaces) - 1 ? count : sizeof(spaces) - 1;

        if ((rc = pf_stream_write_all(s, spaces, n)))
            return rc;
        count -= n;
    }

    return PSTRING_OK;
}

/* Writes `str` quoted. Bytes from 0x80 up are UTF-8 and written as is. */
static int json_write_string(pf_stream_t *s, const pstring_t *str) {
    static const char hex[] = "0123456789ABCDEF";
    const char *p = pstrbuf(str);
    size_t len = pstrlen(str), run = 0;
    int rc;

    if ((rc = pf_stream_putc(s, '"')))
        return rc;

    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)p[i];
        char esc[6] = { '\\', 0 };
        size_t n = 2;

        switch (c) {
            /* clang-format off */
        case '"': case '\\': case '/': esc[1] = (char)c; break;
        case '\b': esc[1] = 'b'; break;
        case '\f': esc[1] = 'f'; break;
        case '\n': esc[1] = 'n'; break;
        case '\r': esc[1] = 'r'; break;
        case '\t': esc[1] = 't'; break;
            /* clang-format on */
        default:
            if (c >= 0x20)
                continue;
            memcpy(esc + 1, "u00", 3);
            esc[4] = hex[c >> 4];
            esc[5] = hex[c & 0xF];
            n = 6;
            break;
        }

        if ((rc = pf_stream_write_all(s, p + run, i - run))
            || (rc = pf_stream_write_all(s, esc, n)))
            return rc;
        run = i + 1;
    }

    if ((rc = pf_stream_write_all(s, p + run, len - run)))
        return rc;

    return pf_stream_putc(s, '"');
}

/* Separates a list item or the root from what comes before it. */
static int json_before_value(struct json_state *j, pf_stream_t *s) {
    int rc;

    if (j->afterKey) {
        j->afterKey = PSTRING_FALSE;
        return PSTRING_OK;
    }

    if (j->depth == 0)
        return PSTRING_OK;

    if (!j->first && (rc = pf_stream_putc(s, ',')))
        return rc;

    j->first = PSTRING_FALSE;
    return json_newline(j, s, j->depth);
}

static int json_begin(pserde_t *s, int kind) {
    struct json_state *j = s->format_data;
    int rc;

    if ((rc = json_before_value(j, s->stream))
        || (rc = pf_stream_putc(s->stream, kind == PSTROBJ_DICT ? '{' : '[')))
        return rc;

    j->depth++;
    j->first = PSTRING_TRUE;
    return PSTRING_OK;
}

static int json_end(pserde_t *s, int kind) {
    struct json_state *j = s->format_data;
    int rc;

    j->depth--;

    if (!j->first && (rc = json_newline(j, s->stream, j->depth)))
        return rc;

    j->first = PSTRING_FALSE;
    return pf_stream_putc(s->stream, kind == PSTROBJ_DICT ? '}' : ']');
}

static int json_key(pserde_t *s, const pstring_t *key) {
    struct json_state *j = s->format_data;
    int rc;

    if ((!j->first && (rc = pf_stream_putc(s->stream, ',')))
        || (rc = json_newline(j, s->stream, j->depth))
        || (rc = json_write_string(s->stream, key))
        || (rc = pf_stream_putc(s->stream, ':'))
        || (j->indent > 0 && (rc = pf_stream_putc(s->stream, ' '))))
        return rc;

    j->first = PSTRING_FALSE;
    j->afterKey = PSTRING_TRUE;
    return PSTRING_OK;
}

static int json_scalar_write(pserde_t *s, const pstrobj_t *o) {
    struct json_state *j = s->format_data;
    pf_stream_t *st = s->stream;
    char buf[PSTROBJ_TOML_DATETIME_MAX + 1];
    int len = 0, rc;

    if (o->type == PSTROBJ_DOUBLE
        && (len = pstr__format_double(buf, sizeof(buf), o->as.double_)) < 0)
        return len;
    if (o->type == PSTROBJ_TOML_DATETIME
        && (len = pstrobj__toml_datetime_format(buf, &o->as.toml_datetime)) < 0)
        return len;
    if (o->type == PSTROBJ_POINTER || o->type < PSTROBJ_NULL
        || o->type > PSTROBJ_TOML_DATETIME)
        return PSTRING_EINVAL;

    if ((rc = json_before_value(j, st)))
        return rc;

    switch (o->type) {
    case PSTROBJ_NULL:
        return pf_stream_puts(st, "null");
    case PSTROBJ_BOOL:
        return pf_stream_puts(st, o->as.bool_ ? "true" : "false");
    case PSTROBJ_LONG:
        return pstr__stream_printf(st, "%lld", (long long)o->as.long_);
    case PSTROBJ_ULONG:
        return pstr__stream_printf(
            st, "%llu", (unsigned long long)o->as.ulong_
        );
    case PSTROBJ_DOUBLE:
        return pf_stream_write_all(st, buf, (size_t)len);
    case PSTROBJ_STRING:
        return json_write_string(st, o->as.string);
    case PSTROBJ_TOML_DATETIME:
        return pstr__stream_printf(st, "\"%s\"", buf);
    default:
        return PSTRING_EINVAL;
    }
}

static int json_read(pserde_t *s, pserde_scan_t *t) {
    struct json_state *j = s->format_data;
    int rc = json_scan(j, t);

    if (rc == PSTRING_EOBJECT)
        pserde_fail(s, rc, "syntax error at line %zu", j->rd.line + 1);
    return rc;
}

const pserde_format_t pserde__json = {
    .name = "json",
    .open = json_open,
    .close = json_close,
    .begin = json_begin,
    .end = json_end,
    .key = json_key,
    .scalar = json_scalar_write,
    .read = json_read,
};

/* ==================================================================
   pstrobj
   ================================================================== */

pstrobj_t *pstrobj_load_json(pf_stream_t *stream, allocator_t *allocator) {
    if (!stream)
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    int rc = PSTRING_OK;
    pstrobj_t *obj = pserde__load_tree(&pserde__json, stream, allocator, &rc);

    if (!obj)
        PSTRTHROW(
            rc == PSTRING_ENOMEM ? rc : PSTRING_EOBJECT, pserde_last_error()
        );

    return obj;
}

int pstrobj_save_json_pretty(
    const pstrobj_t *obj, pf_stream_t *stream, int indent
) {
    if (!obj || !stream || indent < 0)
        return PSTRTHROW_EINVAL;

    int rc = pserde__save_tree(obj, &pserde__json, stream, indent);
    return rc ? PSTRTHROW(rc, NULL) : PSTRING_OK;
}

int pstrobj_save_json(const pstrobj_t *obj, pf_stream_t *stream) {
    return pstrobj_save_json_pretty(obj, stream, 0);
}
