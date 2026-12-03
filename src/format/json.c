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

#include <cpolyfill/io.h>

#include "../stream.h"
#include "number.h"

#include <string.h>

#define JSON_BUFFER_SIZE 4096
#define JSON_EOF 0

/* ==================================================================
   reader

   Tokens are copied out of the read buffer into `currValue` and
   `prevValue`, so they may be of any length and stay valid while the
   buffer is refilled. `curr` is one token of lookahead.
   ================================================================== */

struct json_reader {
    pf_stream_t *stream;
    size_t start;
    size_t end;
    int eof;
    int failed;
    int prev, curr;
    pstring_t prevValue, currValue;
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

    while ((c = json_peek(json)) == ' ' || c == '\n' || c == '\r' || c == '\t')
        json->start++;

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

static void json_advance(struct json_reader *json) {
    pstring_t spare = json->prevValue;

    json->prev = json->curr;
    json->prevValue = json->currValue;
    json->currValue = spare;
    pstrclear(&json->currValue);

    json->curr = json_read_token(json, &json->currValue);
    if (json->curr < 0)
        json->failed = PSTRING_TRUE;
}

static int json_match(struct json_reader *json, int kind) {
    if (json->failed || json->curr != kind)
        return PSTRING_FALSE;

    json_advance(json);
    return PSTRING_TRUE;
}

static int json_expect(struct json_reader *json, int kind) {
    if (!json_match(json, kind))
        json->failed = PSTRING_TRUE;
    return !json->failed;
}

/* Decodes the previous string token into `dst`, owned by `obj`. */
static int json_take_string(
    struct json_reader *json, pstrobj_t *obj, pstring_t *dst
) {
    pstring_t *raw = &json->prevValue;

    if (pstralloc(dst, pstrlen(raw), obj->allocator))
        return PSTRING_ENOMEM;

    if (pstrlen(raw) > 0 && pstrdec_json(dst, raw)) {
        pstrfree(dst);
        return PSTRING_EINVAL;
    }

    return PSTRING_OK;
}

static int json_read_value(struct json_reader *json, pstrobj_t *out, int depth);

static int json_read_item(
    struct json_reader *json, pstrobj_t *out, int depth, int keyed
) {
    pstrobj_t *child;
    pstring_t key;
    int rc;

    if (!(child = pstrobj__new(out->allocator)))
        return PSTRING_ENOMEM;

    if (keyed) {
        if (!json_expect(json, '"')) {
            pstrobj_free(child);
            return PSTRING_EINVAL;
        }

        if ((rc = json_take_string(json, child, &key))) {
            pstrobj_free(child);
            return rc;
        }

        pstrobj__set_key(child, &key);

        if (!json_expect(json, ':')) {
            pstrobj_free(child);
            return PSTRING_EINVAL;
        }
    }

    if ((rc = json_read_value(json, child, depth))
        || (rc = pstrobj__append(out, child))) {
        pstrobj_free(child);
        return rc;
    }

    return PSTRING_OK;
}

static int json_read_container(
    struct json_reader *json, pstrobj_t *out, int depth, char close
) {
    int keyed = close == '}';
    int rc;

    if (depth > PSTROBJ_MAX_DEPTH)
        return PSTRING_ERANGE;

    if (keyed)
        pstrobj_set_dict(out);
    else
        pstrobj_set_list(out);

    if (json_match(json, close))
        return PSTRING_OK;

    do {
        if ((rc = json_read_item(json, out, depth, keyed)))
            return rc;
    } while (json_match(json, ','));

    return json_expect(json, close) ? PSTRING_OK : PSTRING_EINVAL;
}

static int json_read_value(
    struct json_reader *json, pstrobj_t *out, int depth
) {
    pstring_t text;
    int rc;

    json_advance(json);

    if (json->failed)
        return PSTRING_EINVAL;

    switch (json->prev) {
    case '{':
        return json_read_container(json, out, depth + 1, '}');
    case '[':
        return json_read_container(json, out, depth + 1, ']');
    case '"':
        if ((rc = json_take_string(json, out, &text)))
            return rc;
        pstrobj__set_string(out, &text);
        return PSTRING_OK;
    case 't':
    case 'f':
        return pstrobj_set_bool(out, json->prev == 't');
    case 'n':
        return pstrobj_set_null(out);
    case 'd':
        return pstr__parse_number(
            out, pstrbuf(&json->prevValue), pstrlen(&json->prevValue)
        );
    default:
        return PSTRING_EINVAL;
    }
}

pstrobj_t *pstrobj_load_json(pf_stream_t *stream, allocator_t *allocator) {
    if (!stream)
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    struct json_reader json;
    memset(&json, 0, sizeof(json));
    json.stream = stream;

    pstrobj_t *obj = pstrobj__new(allocator);
    if (!obj)
        return PSTRTHROW_NULL(PSTRING_ENOMEM);

    json_advance(&json);
    int rc = json_read_value(&json, obj, 0);

    /* Anything but the end of input after the value is an error. */
    if (!rc && (json.failed || json.curr != JSON_EOF))
        rc = PSTRING_EINVAL;

    pstrfree(&json.prevValue);
    pstrfree(&json.currValue);

    if (rc) {
        pstrobj_free(obj);
        return PSTRTHROW_NULL(rc == PSTRING_ENOMEM ? rc : PSTRING_EOBJECT);
    }

    return obj;
}

/* ==================================================================
   writer
   ================================================================== */

struct json_writer {
    pf_stream_t *stream;
    int indent;
};

static int json_newline(struct json_writer *w, int depth) {
    static const char spaces[] = "                                ";
    size_t count = (size_t)w->indent * (size_t)depth;
    int rc;

    if (w->indent <= 0)
        return PSTRING_OK;

    if ((rc = pf_stream_putc(w->stream, '\n')))
        return rc;

    while (count > 0) {
        size_t n = count < sizeof(spaces) - 1 ? count : sizeof(spaces) - 1;

        if ((rc = pf_stream_write_all(w->stream, spaces, n)))
            return rc;
        count -= n;
    }

    return PSTRING_OK;
}

static int json_write_string(pf_stream_t *s, const pstring_t *str) {
    if (pstrlen(str) == 0)
        return pf_stream_puts(s, "\"\"");
    return pstrfprintf(s, "\"%!json%P\"", str);
}

static int json_write(struct json_writer *w, const pstrobj_t *o, int depth) {
    pf_stream_t *s = w->stream;
    char buf[32];
    int rc;

    switch (o->type) {
    case PSTROBJ_NULL:
        return pf_stream_puts(s, "null");
    case PSTROBJ_BOOL:
        return pf_stream_puts(s, o->as.bool_ ? "true" : "false");
    case PSTROBJ_LONG:
        return pstr__stream_printf(s, "%lld", (long long)o->as.long_);
    case PSTROBJ_DOUBLE:
        if ((rc = pstr__format_double(buf, sizeof(buf), o->as.double_)) < 0)
            return rc;
        return pf_stream_write_all(s, buf, (size_t)rc);
    case PSTROBJ_STRING:
        return json_write_string(s, o->as.string);
    case PSTROBJ_LIST:
    case PSTROBJ_DICT:
        break;
    default:
        return PSTRING_EINVAL;
    }

    if (depth >= PSTROBJ_MAX_DEPTH)
        return PSTRING_ERANGE;

    int isDict = o->type == PSTROBJ_DICT;

    if ((rc = pf_stream_putc(s, isDict ? '{' : '[')))
        return rc;

    for (const pstrobj_t *child = o->child; child; child = child->next) {
        if (child != o->child && (rc = pf_stream_putc(s, ',')))
            return rc;
        if ((rc = json_newline(w, depth + 1)))
            return rc;

        if (isDict) {
            if ((rc = json_write_string(s, child->key))
                || (rc = pf_stream_putc(s, ':'))
                || (w->indent > 0 && (rc = pf_stream_putc(s, ' '))))
                return rc;
        }

        if ((rc = json_write(w, child, depth + 1)))
            return rc;
    }

    if (o->child && (rc = json_newline(w, depth)))
        return rc;

    return pf_stream_putc(s, isDict ? '}' : ']');
}

int pstrobj_save_json_pretty(pstrobj_t *obj, pf_stream_t *stream, int indent) {
    if (!obj || !stream || indent < 0)
        return PSTRTHROW_EINVAL;

    struct json_writer w = { stream, indent };
    int rc = json_write(&w, obj, 0);
    return rc ? PSTRTHROW(rc, NULL) : PSTRING_OK;
}

int pstrobj_save_json(pstrobj_t *obj, pf_stream_t *stream) {
    return pstrobj_save_json_pretty(obj, stream, 0);
}
