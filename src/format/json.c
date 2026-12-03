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

#include <stdlib.h>
#include <string.h>

#include <cpolyfill/io.h>

#include "../stream.h"

#define JSON_BUFFER_SIZE 4096

struct json_lexer {
    pf_stream_t *stream;
    size_t start;
    size_t end;
    int eof;
    char buf[JSON_BUFFER_SIZE];
};

struct json_reader {
    struct json_lexer lexer;
    int prev, curr;
    unsigned int failed : 1;
    pstring_t prevValue, currValue;
};

static int json_isblank(char c) {
    return c == ' ' || c == '\n' || c == '\r' || c == '\t';
}

static int json_reserve(struct json_lexer *lex, size_t count) {
    size_t diff = lex->end - lex->start;

    if (lex->eof || diff >= count)
        return PSTRING_OK;

    if (lex->start > 0) {
        if (diff > 0)
            memmove(lex->buf, &lex->buf[lex->start], diff);
        lex->start = 0;
        lex->end = diff;
    }

    pf_ssize_t got = pf_stream_read(
        lex->stream, &lex->buf[lex->end], JSON_BUFFER_SIZE - diff
    );

    /* A read error ends the input like the end of the stream does. */
    size_t read = got > 0 ? (size_t)got : 0;
    if (read == 0)
        lex->eof = PSTRING_TRUE;
    lex->end += read;

    return diff + read < count ? PSTRING_ENOMEM : PSTRING_OK;
}

static int json_skip_blank(struct json_lexer *lex) {
    while (!json_reserve(lex, 1)) {
        if (!json_isblank(lex->buf[lex->start]))
            break;
        lex->start++;
    }

    return lex->eof == 0 ? PSTRING_OK : PSTRING_EIO;
}

static int json_read_number(struct json_lexer *lex) {
    int len = 1;

    while (!json_reserve(lex, len + 1)) {
        char c = lex->buf[lex->start + len];

        if (!((c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.'
              || c == 'e' || c == 'E'))
            return len;

        len++;
    }

    return lex->eof == 0 ? PSTRING_OK : PSTRING_EIO;
}

static int json_read_string(struct json_lexer *lex, pstring_t *out) {
    int len = 1;
    int escape = PSTRING_FALSE;
    int quote = PSTRING_FALSE;

    while (!json_reserve(lex, len)) {
        char c = lex->buf[lex->start + len];

        if (c == '"' && !escape) {
            quote = PSTRING_TRUE;
            break;
        }

        if (c == '\\' || escape)
            escape = !escape;

        len++;
    }

    if (quote) {
        pstrrange(
            out, NULL, &lex->buf[lex->start + 1], &lex->buf[lex->start + len]
        );

        lex->start += len + 1;
    }

    return lex->eof == 0 || quote ? PSTRING_OK : PSTRING_EIO;
}

static int json_read_keyword(
    struct json_lexer *lex, const char *kw, size_t len
) {
    if (json_reserve(lex, len))
        return PSTRING_EINVAL;

    if (memcmp(kw, &lex->buf[lex->start], len))
        return PSTRING_EINVAL;

    lex->start += len;
    return PSTRING_OK;
}

static int json_read_token(struct json_lexer *lex, pstring_t *out) {
    json_skip_blank(lex);

    if (json_reserve(lex, 1))
        return PSTRING_EIO;

    char c = lex->buf[lex->start];

    switch (c) {
    case '{':
    case '}':
    case '[':
    case ']':
    case ':':
    case ',':
        lex->start++;
        return c;
    case '"':
        if (json_read_string(lex, out))
            return PSTRING_EINVAL;
        return '"';
    case 't':
        if (json_read_keyword(lex, "true", 4))
            return PSTRING_EINVAL;
        return 't';
    case 'f':
        if (json_read_keyword(lex, "false", 5))
            return PSTRING_EINVAL;
        return 'f';
    case 'n':
        if (json_read_keyword(lex, "null", 4))
            return PSTRING_EINVAL;
        return 'n';
    default:
        if (c == '-' || c == '+' || (c >= '0' && c <= '9')) {
            int len = json_read_number(lex);

            pstrrange(
                out, NULL, &lex->buf[lex->start], &lex->buf[lex->start + len]
            );

            lex->start += len;
            return 'd';
        }

        return PSTRING_EINVAL;
    }
}

static void json_advance(struct json_reader *json) {
    json->prev = json->curr;
    json->prevValue = json->currValue;
    json->curr = json_read_token(&json->lexer, &json->currValue);
}

static int json_match(struct json_reader *json, int kind) {
    if (json->curr == kind) {
        json_advance(json);
        return PSTRING_TRUE;
    }

    return PSTRING_FALSE;
}

static void json_consume(struct json_reader *json, int kind) {
    if (!json_match(json, kind))
        json->failed = 1;
}

static bool json_expect(struct json_reader *json, int kind) {
    if (!json_match(json, kind)) {
        json->failed = 1;
        return PSTRING_FALSE;
    }

    return PSTRING_TRUE;
}

static int json_read_obj(struct json_reader *json, pstrobj_t *out);

static int obj_copy_string(pstrobj_t *obj, pstring_t *dst, pstring_t *src) {
    if (pstralloc(dst, pstrlen(src), obj->allocator))
        return PSTRING_ENOMEM;

    if (pstrlen(src) == 0)
        return PSTRING_OK;

    if (pstrdec_json(dst, src)) {
        pstrfree(dst);
        return PSTRING_EINVAL;
    }

    return PSTRING_OK;
}

static int json_read_obj_pair(
    struct json_reader *json, pstrobj_t *out, pstrobj_t *child
) {
    pstring_t tmp;
    int result;

    if (!json_expect(json, '"')) /* key */
        return PSTRING_EINVAL;

    if ((result = obj_copy_string(child, &tmp, &json->prevValue)))
        return result;
    pstrobj__set_key(child, &tmp);

    json_consume(json, ':');

    if ((result = json_read_obj(json, child)))
        return result;

    if ((result = pstrobj_dict_insert(out, child)))
        return result;

    return PSTRING_OK;
}

static int json_read_obj_index(
    struct json_reader *json, pstrobj_t *out, pstrobj_t *child, size_t index
) {
    int result;

    if ((result = json_read_obj(json, child)))
        return result;

    if ((result = pstrobj_list_insert(out, child, index)))
        return result;

    return PSTRING_OK;
}

static int json_read_obj(struct json_reader *json, pstrobj_t *out) {
    int result;
    json_advance(json);

    switch (json->prev) {
    case '{': {
        pstrobj_t *child;
        pstrobj_set_dict(out);

        while (!json->failed && !json_match(json, '}')) {
            if (out->child != NULL)
                json_consume(json, ',');

            if (!(child = pstrobj_new(out->allocator)))
                return PSTRING_ENOMEM;

            if ((result = json_read_obj_pair(json, out, child))) {
                pstrobj_free(child);
                return result;
            }
        }

        return PSTRING_OK;
    }

    case '[': {
        pstrobj_t *child;
        size_t count = 0;
        pstrobj_set_list(out);

        while (!json->failed && !json_match(json, ']')) {
            if (out->child != NULL)
                json_consume(json, ',');

            if (!(child = pstrobj_new(out->allocator)))
                return PSTRING_ENOMEM;

            if ((result = json_read_obj_index(json, out, child, count++))) {
                pstrobj_free(child);
                return result;
            }
        }

        return PSTRING_OK;
    }

    case '"': {
        pstring_t tmp;

        if ((result = obj_copy_string(out, &tmp, &json->prevValue)))
            return result;

        pstrobj__set_string(out, &tmp);
        return PSTRING_OK;
    }

    case 't':
    case 'f':
        return pstrobj_set_bool(out, json->prev == 't');
    case 'n':
        return pstrobj_set_null(out);

    case 'd': {
        pstring_t *text = &json->prevValue;
        int isFloat = NULL != pstrpbrk(text, ".eE");

        char buf[64];
        const char *cstr = pstrterms(text, buf, sizeof(buf));
        if (!cstr)
            return PSTRING_EINVAL;

        if (isFloat)
            return pstrobj_set_double(out, strtod(cstr, NULL));

        return pstrobj_set_long(out, strtol(cstr, NULL, 10));
    }

    default:
        break;
    }

    return PSTRING_EINVAL;
}

pstrobj_t *pstrobj_load_json(pf_stream_t *stream, allocator_t *allocator) {
    if (!stream)
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    pstrobj_t *obj;
    struct json_reader json;
    json.failed = 0;
    json.lexer.stream = stream;
    json.lexer.eof = 0;
    json.lexer.start = 0;
    json.lexer.end = 0;

    if (!(obj = pstrobj_new(allocator)))
        return PSTRTHROW_NULL(PSTRING_ENOMEM);

    json_advance(&json);
    if (json_read_obj(&json, obj) || json.failed) {
        pstrobj_free(obj);
        return PSTRTHROW_NULL(PSTRING_EOBJECT);
    }

    return obj;
}

static int json_write_obj(pstrobj_t *o, pf_stream_t *s) {
    switch (o->type) {
        /* clang-format off */
    case PSTROBJ_NULL: return pf_stream_puts(s, "null");
    case PSTROBJ_BOOL: return pf_stream_puts(s, o->as.bool_ ? "true" : "false");
    case PSTROBJ_LONG: return pstr__stream_printf(s, "%lld", (long long)o->as.long_);
    case PSTROBJ_DOUBLE: return pstr__stream_printf(s, "%.17g", o->as.double_);
        /* clang-format on */

    case PSTROBJ_STRING:
        if (pstrlen(o->as.string) > 0)
            return pstrfprintf(s, "\"%!json%P\"", o->as.string);
        else
            return pf_stream_puts(s, "\"\"");

    case PSTROBJ_LIST: {
        pstrobj_t *child;
        int result = PSTRING_OK;
        pf_stream_putc(s, '[');

        for (child = o->child; !result && child; child = child->next) {
            if (child != o->child)
                pf_stream_putc(s, ',');
            result = json_write_obj(child, s);
        }

        pf_stream_putc(s, ']');
        return result;
    }
    case PSTROBJ_DICT: {
        pstrobj_t *ch;
        int result = PSTRING_OK;
        pf_stream_putc(s, '{');

        for (ch = o->child; !result && ch; ch = ch->next) {
            if (ch != o->child)
                pf_stream_putc(s, ',');

            result = pstrfprintf(s, "\"%!json%P\":", ch->key)
                || json_write_obj(ch, s);
        }

        pf_stream_putc(s, '}');
        return result;
    }

    default:
        return PSTRING_EINVAL;
    }
}

int pstrobj_save_json(pstrobj_t *obj, pf_stream_t *stream) {
    if (!obj || !stream)
        return PSTRTHROW_EINVAL;

    int rc = json_write_obj(obj, stream);
    return PSTRTHROW(rc, NULL);
}
