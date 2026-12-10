/*  pstring - fully-featured string library for C

    Copyright 2025-2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include <pstring/encoding.h>
#include <pstring/io.h>
#include <pstring/object.h>
#include <pstring/pstring.h>
#include <pstring/serde.h>

#include <cpolyfill/io.h>

#include "../../stream.h"
#include "backend.h"
#include "number.h"

#include <string.h>

/* ==================================================================
   names
   ================================================================== */

static int is_name_start(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'
        || c == ':' || (unsigned char)c >= 0x80;
}

static int is_name_char(char c) {
    return is_name_start(c) || pstr__isdigit(c) || c == '-' || c == '.';
}

/* Whether the writer can use `name` as an element or attribute name. Only
   ASCII names are accepted, so the check doesn't need Unicode tables. */
static int is_valid_name(const char *name, size_t len) {
    if (len == 0 || !is_name_start(name[0]))
        return PSTRING_FALSE;

    for (size_t i = 0; i < len; i++)
        if ((unsigned char)name[i] >= 0x80 || !is_name_char(name[i]))
            return PSTRING_FALSE;

    return PSTRING_TRUE;
}

static int is_scalar(const pstrobj_t *obj) {
    return obj->type == PSTROBJ_BOOL || obj->type == PSTROBJ_LONG
        || obj->type == PSTROBJ_ULONG || obj->type == PSTROBJ_DOUBLE
        || obj->type == PSTROBJ_STRING || obj->type == PSTROBJ_TOML_DATETIME;
}

static int key_is(const pstrobj_t *obj, const char *text) {
    return obj->key && pstrequals(obj->key, text, 0);
}

/* ==================================================================
   writer
   ================================================================== */

struct xml_writer {
    pf_stream_t *stream;
    int indent;
};

static int xml_newline(struct xml_writer *w, int depth) {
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

/* An `@name` item of a dict written as an attribute. Inside a
   `<field key="...">` element, `@key` is written as a child instead. */
static int is_attribute(const pstrobj_t *item, int inField) {
    const pstring_t *key = item->key;

    return key && pstrlen(key) > 1 && pstrget(key, 0) == '@' && is_scalar(item)
        && is_valid_name(pstrbuf(key) + 1, pstrlen(key) - 1)
        && !(inField && pstrequals(key, "@key", 4));
}

static int is_text(const pstrobj_t *item) {
    return is_scalar(item) && key_is(item, "#text");
}

static int xml_write_scalar(pf_stream_t *s, const pstrobj_t *obj) {
    char buf[PSTROBJ_TOML_DATETIME_MAX + 1];
    int rc;

    switch (obj->type) {
    case PSTROBJ_BOOL:
        return pf_stream_puts(s, obj->as.bool_ ? "true" : "false");
    case PSTROBJ_LONG:
        return pstr__stream_printf(s, "%lld", (long long)obj->as.long_);
    case PSTROBJ_ULONG:
        return pstr__stream_printf(
            s, "%llu", (unsigned long long)obj->as.ulong_
        );
    case PSTROBJ_DOUBLE:
        if ((rc = pstr__format_double(buf, sizeof(buf), obj->as.double_)) < 0)
            return rc;
        return pf_stream_write_all(s, buf, (size_t)rc);
    case PSTROBJ_STRING:
        if (pstrlen(obj->as.string) == 0)
            return PSTRING_OK;
        return pstrfprintf(s, "%!xml%P", obj->as.string);
    case PSTROBJ_TOML_DATETIME:
        if ((rc = pstrobj__toml_datetime_format(buf, &obj->as.toml_datetime))
            < 0)
            return rc;
        return pf_stream_write_all(s, buf, (size_t)rc);
    default:
        return PSTRING_EINVAL;
    }
}

/* Whether `obj` gives its element any content besides attributes. */
static int has_content(const pstrobj_t *obj, int inField) {
    if (obj->type == PSTROBJ_NULL)
        return PSTRING_FALSE;
    if (obj->type != PSTROBJ_DICT)
        return obj->type != PSTROBJ_LIST || obj->child;

    for (const pstrobj_t *c = obj->child; c; c = c->next)
        if (!is_attribute(c, inField))
            return PSTRING_TRUE;

    return PSTRING_FALSE;
}

static int xml_write_element(
    struct xml_writer *w, const pstring_t *name, const pstrobj_t *obj, int depth
);

static int xml_write_content(
    struct xml_writer *w, const pstrobj_t *obj, int depth, int inField
) {
    int elements = PSTRING_FALSE;
    int rc;

    if (is_scalar(obj))
        return xml_write_scalar(w->stream, obj);
    if (obj->type != PSTROBJ_LIST && obj->type != PSTROBJ_DICT)
        return PSTRING_EINVAL;

    for (const pstrobj_t *c = obj->child; c; c = c->next) {
        if (obj->type == PSTROBJ_DICT && is_attribute(c, inField))
            continue;

        if (obj->type == PSTROBJ_DICT && is_text(c)) {
            if ((rc = xml_write_scalar(w->stream, c)))
                return rc;
            continue;
        }

        const pstring_t *name = obj->type == PSTROBJ_LIST ? PSTR("item")
                                                          : c->key;

        if ((rc = xml_newline(w, depth + 1))
            || (rc = xml_write_element(w, name, c, depth + 1)))
            return rc;

        elements = PSTRING_TRUE;
    }

    return elements ? xml_newline(w, depth) : PSTRING_OK;
}

static int xml_write_element(
    struct xml_writer *w, const pstring_t *name, const pstrobj_t *obj, int depth
) {
    pf_stream_t *s = w->stream;
    int inField = !is_valid_name(pstrbuf(name), pstrlen(name));
    int rc;

    if (depth > PSTROBJ_MAX_DEPTH)
        return PSTRING_ERANGE;

    if (inField && pstrlen(name) > 0)
        rc = pstrfprintf(s, "<field key=\"%!xml%P\"", name);
    else if (inField)
        rc = pf_stream_puts(s, "<field key=\"\"");
    else if (pf_stream_putc(s, '<') || pf_stream_putp(s, name))
        rc = PSTRING_EIO;
    else
        rc = PSTRING_OK;

    if (rc)
        return rc;

    if (obj->type == PSTROBJ_DICT) {
        for (const pstrobj_t *c = obj->child; c; c = c->next) {
            if (!is_attribute(c, inField))
                continue;

            pstring_t attr;
            pstrslice(&attr, c->key, 1, pstrlen(c->key));

            if ((rc = pf_stream_putc(s, ' ')) || (rc = pf_stream_putp(s, &attr))
                || (rc = pf_stream_puts(s, "=\""))
                || (rc = xml_write_scalar(s, c))
                || (rc = pf_stream_putc(s, '"')))
                return rc;
        }
    }

    if (!has_content(obj, inField))
        return pf_stream_puts(s, "/>");

    if ((rc = pf_stream_putc(s, '>'))
        || (rc = xml_write_content(w, obj, depth, inField)))
        return rc;

    if (inField)
        return pf_stream_puts(s, "</field>");

    return pf_stream_puts(s, "</") || pf_stream_putp(s, name)
            || pf_stream_putc(s, '>')
        ? PSTRING_EIO
        : PSTRING_OK;
}

static int xml_save(const pstrobj_t *obj, pf_stream_t *stream, int indent) {
    struct xml_writer w = { stream, indent };
    int rc = pf_stream_puts(
        stream, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
    );

    if (!rc)
        rc = xml_newline(&w, 0);
    if (!rc)
        rc = xml_write_element(&w, PSTR("root"), obj, 0);
    if (!rc && indent > 0)
        rc = pf_stream_putc(stream, '\n');

    return rc;
}

int pstrobj_save_xml_pretty(
    const pstrobj_t *obj, pf_stream_t *stream, int indent
) {
    if (!obj || !stream || indent < 0)
        return PSTRTHROW_EINVAL;

    int rc = xml_save(obj, stream, indent);
    return rc ? PSTRTHROW(rc, NULL) : PSTRING_OK;
}

int pstrobj_save_xml(const pstrobj_t *obj, pf_stream_t *stream) {
    return pstrobj_save_xml_pretty(obj, stream, 0);
}

/* ==================================================================
   reader

   The whole document is read into memory and parsed by recursive
   descent over that buffer.
   ================================================================== */

struct xml_parser {
    const char *p;
    const char *end;
    allocator_t *alloc;
    int error;
};

static int xml_isspace(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static void xml_skip_ws(struct xml_parser *x) {
    while (x->p < x->end && xml_isspace(*x->p))
        x->p++;
}

static int xml_starts_with(struct xml_parser *x, const char *tok) {
    size_t len = strlen(tok);
    return (size_t)(x->end - x->p) >= len && 0 == memcmp(x->p, tok, len);
}

/* Moves past `tok`; returns the text before it, or fails at the end. */
static const char *xml_skip_past(struct xml_parser *x, const char *tok) {
    size_t len = strlen(tok);
    const char *start = x->p;

    while (x->p < x->end && !xml_starts_with(x, tok))
        x->p++;

    if (x->p >= x->end) {
        x->error = PSTRING_EINVAL;
        return NULL;
    }

    x->p += len;
    return start;
}

/* Skips a comment or processing instruction at `x->p`, if there is one. */
static int xml_skip_comment(struct xml_parser *x) {
    if (xml_starts_with(x, "<!--"))
        return xml_skip_past(x, "-->") != NULL;
    if (xml_starts_with(x, "<?"))
        return xml_skip_past(x, "?>") != NULL;
    return PSTRING_FALSE;
}

/* Skips what may surround the root element: whitespace, comments,
   processing instructions and the doctype, with its internal subset. */
static void xml_skip_misc(struct xml_parser *x) {
    for (;;) {
        xml_skip_ws(x);

        if (xml_skip_comment(x))
            continue;
        if (x->error)
            break;

        if (!xml_starts_with(x, "<!"))
            break;

        int depth = 0;

        for (x->p += 2; x->p < x->end; x->p++) {
            if (*x->p == '[')
                depth++;
            else if (*x->p == ']')
                depth--;
            else if (*x->p == '>' && depth <= 0)
                break;
        }

        if (x->p >= x->end) {
            x->error = PSTRING_EINVAL;
            break;
        }
        x->p++;
    }
}

static void xml_read_name(struct xml_parser *x, pstring_t *name) {
    const char *start = x->p;

    if (x->p < x->end && is_name_start(*x->p))
        while (++x->p < x->end && is_name_char(*x->p))
            ;

    pstrrange(name, NULL, start, x->p);
}

/* Appends `raw` to `text`, decoding entities. */
static int xml_append_decoded(pstring_t *text, const char *raw, size_t len) {
    pstring_t src;

    if (len == 0)
        return PSTRING_OK;

    pstrrange(&src, NULL, raw, raw + len);
    return pstrdec_xml(text, &src) ? PSTRING_EINVAL : PSTRING_OK;
}

/* Sets `obj` to the value of the trimmed `text`: null when empty, a bool,
   a number in the JSON grammar, or else a string. */
static int xml_set_scalar(pstrobj_t *obj, pstring_t *text) {
    pstring_t trimmed, copy = { 0 };

    pstrslice(&trimmed, text, 0, pstrlen(text));
    pstrlstrip(&trimmed, " \t\r\n");
    pstrrstrip(&trimmed, " \t\r\n");

    if (pstrlen(&trimmed) == 0)
        return pstrobj_set_null(obj);
    if (pstrequals(&trimmed, "true", 4))
        return pstrobj_set_bool(obj, 1);
    if (pstrequals(&trimmed, "false", 5))
        return pstrobj_set_bool(obj, 0);
    if (pstr__number_kind(pstrbuf(&trimmed), pstrlen(&trimmed)))
        return pstr__parse_number(obj, pstrbuf(&trimmed), pstrlen(&trimmed));

    if (pstrdup(&copy, &trimmed, obj->allocator))
        return PSTRING_ENOMEM;

    pstrobj__set_string(obj, &copy);
    return PSTRING_OK;
}

/* Creates a detached object with a copy of `key`, or NULL on failure. */
static pstrobj_t *xml_new(struct xml_parser *x, const pstring_t *key) {
    pstrobj_t *obj = pstrobj__new(x->alloc);
    pstring_t copy = { 0 };

    if (!obj) {
        x->error = PSTRING_ENOMEM;
        return NULL;
    }

    if (key) {
        if (pstrdup(&copy, key, obj->allocator)) {
            pstrobj_free(obj);
            x->error = PSTRING_ENOMEM;
            return NULL;
        }
        pstrobj__set_key(obj, &copy);
    }

    return obj;
}

/* Appends `item` to `container`, or frees it and records the error. */
static void xml_append(
    struct xml_parser *x, pstrobj_t *container, pstrobj_t *item
) {
    int rc = pstrobj__append(container, item);

    if (rc) {
        pstrobj_free(item);
        x->error = rc;
    }
}

/* Parses the attributes of a start tag into `*attrs`, a dict created on
   the first attribute. For a `<field>`, `hasKey` is non-NULL: its `key`
   attribute goes to `fieldKey` instead and sets `*hasKey`. Returns true for
   a self-closing tag. */
static int xml_parse_attrs(
    struct xml_parser *x, pstrobj_t **attrs, pstring_t *fieldKey, int *hasKey
) {
    pstring_t name, raw, at = { 0 };
    int selfClosing = PSTRING_FALSE;

    while (!x->error) {
        xml_skip_ws(x);

        if (xml_starts_with(x, "/>")) {
            x->p += 2;
            selfClosing = PSTRING_TRUE;
            break;
        }
        if (x->p < x->end && *x->p == '>') {
            x->p++;
            break;
        }

        xml_read_name(x, &name);
        xml_skip_ws(x);

        if (pstrlen(&name) == 0 || x->p >= x->end || *x->p != '=') {
            x->error = PSTRING_EINVAL;
            break;
        }

        x->p++;
        xml_skip_ws(x);

        char quote = x->p < x->end ? *x->p : 0;

        if (quote != '"' && quote != '\'') {
            x->error = PSTRING_EINVAL;
            break;
        }

        const char *value = ++x->p;

        if (!xml_skip_past(x, quote == '"' ? "\"" : "'"))
            break;

        pstrrange(&raw, NULL, value, x->p - 1);

        if (hasKey && pstrequals(&name, "key", 3)) {
            pstrclear(fieldKey);
            x->error = xml_append_decoded(fieldKey, value, pstrlen(&raw));
            *hasKey = PSTRING_TRUE;
            continue;
        }

        if (!*attrs) {
            if (!(*attrs = xml_new(x, NULL)))
                break;
            pstrobj_set_dict(*attrs);
        }

        pstrclear(&at);
        if (pstrcatc(&at, '@') || pstrcat(&at, &name)) {
            x->error = PSTRING_ENOMEM;
            break;
        }

        pstring_t text = { 0 };
        pstrobj_t *item;

        x->error = xml_append_decoded(&text, value, pstrlen(&raw));

        if (!x->error && (item = xml_new(x, &at))) {
            if ((x->error = xml_set_scalar(item, &text)))
                pstrobj_free(item);
            else
                xml_append(x, *attrs, item);
        }

        pstrfree(&text);
    }

    pstrfree(&at);
    return selfClosing;
}

static pstrobj_t *xml_parse_element(
    struct xml_parser *x, int depth, int *named
);

/* Gathers the child elements and text of an element up to its end tag.
   Children go to `kids`, a list, each keyed by its name. */
static void xml_parse_content(
    struct xml_parser *x,
    pstrobj_t *kids,
    pstring_t *text,
    int *allItems,
    int depth
) {
    while (!x->error && x->p < x->end) {
        const char *start = x->p;

        while (x->p < x->end && *x->p != '<')
            x->p++;

        if ((x->error = xml_append_decoded(
                 text, start, (size_t)(x->p - start)
             )))
            return;

        if (x->p >= x->end) {
            x->error = PSTRING_EINVAL; /* unterminated element */
            return;
        }

        if (xml_starts_with(x, "</"))
            return;

        if (xml_starts_with(x, "<![CDATA[")) {
            x->p += 9;
            const char *data = xml_skip_past(x, "]]>");
            if (data && (size_t)(x->p - 3 - data) > 0
                && pstrcats(text, data, (size_t)(x->p - 3 - data)))
                x->error = PSTRING_ENOMEM;
            continue;
        }

        if (xml_skip_comment(x))
            continue;
        if (x->error)
            return; /* unterminated comment */

        int named = PSTRING_FALSE;
        pstrobj_t *child = xml_parse_element(x, depth + 1, &named);

        if (!child)
            return;

        if (named || !key_is(child, "item"))
            *allItems = PSTRING_FALSE;

        xml_append(x, kids, child);
    }
}

/* Builds the value of an element from its attributes, children and text. */
static pstrobj_t *xml_build(
    struct xml_parser *x,
    pstrobj_t *attrs,
    pstrobj_t *kids,
    pstring_t *text,
    int allItems
) {
    pstrobj_t *result = attrs;
    pstrobj_t *child, *counts = NULL;

    if (!kids->child && !attrs) {
        if ((result = xml_new(x, NULL))
            && (x->error = xml_set_scalar(result, text))) {
            pstrobj_free(result);
            return NULL;
        }
        return result;
    }

    /* children all named "item": an anonymous list */
    if (!attrs && allItems) {
        result = xml_new(x, NULL);
        if (!result || pstrobj_set_list(result))
            return result;

        while ((child = kids->child)) {
            pstrobj_detach(child);
            pstrobj__clear_key(child);
            xml_append(x, result, child);
        }
        return result;
    }

    if (!result) {
        if (!(result = xml_new(x, NULL)))
            return NULL;
        pstrobj_set_dict(result);
    }

    /* count the names, so that a repeated one becomes a list */
    if (!(counts = xml_new(x, NULL)))
        return result;
    pstrobj_set_dict(counts);

    for (child = kids->child; child && !x->error; child = child->next) {
        pstrobj_t *count = pstrobj_dict_get(counts, child->key);

        if (count) {
            count->as.long_++;
        } else if ((count = xml_new(x, child->key))) {
            pstrobj_set_int64(count, 1);
            xml_append(x, counts, count);
        }
    }

    while (!x->error && (child = kids->child)) {
        pstrobj_detach(child);

        if (pstrobj_get_int64(pstrobj_dict_get(counts, child->key), 1) == 1) {
            xml_append(x, result, child);
            continue;
        }

        pstrobj_t *list = pstrobj_dict_get(result, child->key);

        if (!list) {
            if (!(list = xml_new(x, child->key))) {
                pstrobj_free(child);
                break;
            }
            pstrobj_set_list(list);
            xml_append(x, result, list);
        } else if (list->type != PSTROBJ_LIST) {
            x->error = PSTRING_EEXIST; /* the name of an attribute */
            pstrobj_free(child);
            break;
        }

        pstrobj__clear_key(child);
        xml_append(x, list, child);
    }

    pstrobj_free(counts);

    /* text next to attributes or child elements */
    pstring_t trimmed;
    pstrslice(&trimmed, text, 0, pstrlen(text));
    pstrlstrip(&trimmed, " \t\r\n");

    if (!x->error && pstrlen(&trimmed) > 0) {
        pstrobj_t *item = xml_new(x, PSTR("#text"));

        if (item && (x->error = xml_set_scalar(item, text)))
            pstrobj_free(item);
        else if (item)
            xml_append(x, result, item);
    }

    return result;
}

/* Parses the element at `x->p`, returning its value keyed by its name, or
   by the `key` attribute of a `<field>`, in which case `named` is set. */
static pstrobj_t *xml_parse_element(
    struct xml_parser *x, int depth, int *named
) {
    pstring_t name, fieldKey = { 0 }, text = { 0 };
    pstrobj_t *attrs = NULL, *kids = NULL, *result = NULL;

    if (depth > PSTROBJ_MAX_DEPTH) {
        x->error = PSTRING_ERANGE;
        return NULL;
    }

    x->p++; /* '<' */
    xml_read_name(x, &name);

    if (pstrlen(&name) == 0) {
        x->error = PSTRING_EINVAL;
        return NULL;
    }

    int hasKey = PSTRING_FALSE;
    int isField = pstrequals(&name, "field", 5);
    int selfClosing = xml_parse_attrs(
        x, &attrs, &fieldKey, isField ? &hasKey : NULL
    );

    if (!x->error && !selfClosing && (kids = xml_new(x, NULL))) {
        int allItems = PSTRING_TRUE;
        pstring_t close;

        pstrobj_set_list(kids);
        xml_parse_content(x, kids, &text, &allItems, depth);

        if (!x->error) {
            x->p += 2; /* "</" */
            xml_read_name(x, &close);
            xml_skip_ws(x);

            if (!pstrequal(&close, &name) || x->p >= x->end || *x->p != '>')
                x->error = PSTRING_EINVAL;
            else
                x->p++;
        }

        if (!x->error)
            result = xml_build(x, attrs, kids, &text, allItems);
    } else if (!x->error) {
        result = attrs ? attrs : xml_new(x, NULL);
    }

    if (result == attrs)
        attrs = NULL;

    pstrobj_free(attrs);
    pstrobj_free(kids);
    pstrfree(&text);

    if (result && !x->error) {
        pstring_t key = { 0 };

        if (pstrdup(&key, hasKey ? &fieldKey : &name, x->alloc))
            x->error = PSTRING_ENOMEM;
        else
            pstrobj__set_key(result, &key);
    }

    pstrfree(&fieldKey);

    if (x->error) {
        pstrobj_free(result);
        return NULL;
    }

    *named = hasKey;
    return result;
}

static int xml_load(pserde_t *s, pstrobj_t **out) {
    pstring_t buffer = { 0 };
    char chunk[4096];
    pf_ssize_t n;

    *out = NULL;

    while ((n = pf_stream_read(s->stream, chunk, sizeof(chunk))) > 0) {
        if (pstrcats(&buffer, chunk, (size_t)n)) {
            pstrfree(&buffer);
            return PSTRING_ENOMEM;
        }
    }

    struct xml_parser x = {
        .p = pstrbuf(&buffer),
        .end = pstrend(&buffer),
        .alloc = s->allocator,
        .error = 0,
    };

    pstrobj_t *result = NULL;
    int named;

    xml_skip_misc(&x);

    if (!x.error && x.p < x.end && *x.p == '<')
        result = xml_parse_element(&x, 0, &named);
    else if (!x.error)
        x.error = PSTRING_EINVAL; /* no root element */

    if (!x.error)
        xml_skip_misc(&x);

    if (!x.error && x.p < x.end)
        x.error = PSTRING_EINVAL; /* content after the root element */

    if (x.error && x.error != PSTRING_ENOMEM) {
        size_t line = 1;

        for (const char *p = pstrbuf(&buffer); p < x.p && p < x.end; p++)
            line += *p == '\n';

        pserde_fail(
            s,
            PSTRING_EOBJECT,
            "%s at line %zu",
            x.error == PSTRING_ERANGE ? "nested too deeply" : "syntax error",
            line
        );
    }

    pstrfree(&buffer);

    if (x.error) {
        pstrobj_free(result);
        return x.error == PSTRING_ENOMEM ? x.error : PSTRING_EOBJECT;
    }

    pstrobj__clear_key(result);
    *out = result;
    return PSTRING_OK;
}

pstrobj_t *pstrobj_load_xml(pf_stream_t *stream, allocator_t *allocator) {
    if (!stream)
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    int rc = PSTRING_OK;
    pstrobj_t *result = pserde__load_tree(&pserde__xml, stream, allocator, &rc);

    if (!result)
        PSTRTHROW(rc, pserde_last_error());
    return result;
}

const pserde_format_t pserde__xml = {
    .name = "xml",
    .flags = PSERDE_FORMAT_TEXT,
    .load = xml_load,
    .save = xml_save,
};
