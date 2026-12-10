/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

/* TOML 1.1 (https://toml.io/en/v1.1.0), loaded into and saved from whole
   `pstrobj_t` trees. */

#include <pstring/core.h>
#include <pstring/object.h>
#include <pstring/serde.h>
#include <pstring/transform.h>
#include <pstring/unicode.h>

#include <cpolyfill/io.h>
#include <cpolyfill/unicode.h>

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "../../stream.h"
#include "backend.h"
#include "number.h"

/* ==================================================================
   reader
   ================================================================== */

/* Bits of `pstrobj_t.flags` that the loader sets on the tables it builds,
   above those of `enum pstrobj_flag`. They are cleared before it returns. */
enum {
    /* Defined by a header, or by dotted keys in an earlier section: no
       header or dotted key may define it again. */
    TOML_EXPLICIT = 0x100,
    /* Defined by dotted keys in the current section, which may add to it.
       It becomes explicit at the next header. */
    TOML_PENDING = 0x200,
    /* An inline table, which nothing may add to. */
    TOML_FROZEN = 0x400,
    /* A list made by `[[name]]` headers, as opposed to a static array. */
    TOML_ARRAY_OF_TABLES = 0x800,
    TOML_FLAGS = 0xF00,
};

struct toml_parser {
    const char *p, *end;
    allocator_t *alloc;
    pstrobj_t *table; /* of the current section */
    int depth;        /* of `table`: the root is 0 */
    pstring_t key;    /* the key part being read */
    pstring_t str;    /* the string or number being read */

    /* The first syntax error: what it is, and where. */
    const char *message;
    const char *errorAt;
};

/* Records a syntax error at `where`, unless one was already found, and
   returns EOBJECT. */
static int syntax_error(
    struct toml_parser *t, const char *where, const char *message
) {
    if (!t->message) {
        t->message = message;
        t->errorAt = where;
    }
    return PSTRING_EOBJECT;
}

static int is_ws(char c) { return c == ' ' || c == '\t'; }

static int is_bare(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')
        || (c >= '0' && c <= '9') || c == '_' || c == '-';
}

/* Control characters other than tab, which strings and comments refuse. */
static int is_control(unsigned char c) {
    return (c < 0x20 && c != '\t') || c == 0x7F;
}

static int at(const struct toml_parser *t, char c) {
    return t->p < t->end && *t->p == c;
}

static int at3(const struct toml_parser *t, char c) {
    return t->end - t->p >= 3 && t->p[0] == c && t->p[1] == c && t->p[2] == c;
}

static void skip_ws(struct toml_parser *t) {
    while (t->p < t->end && is_ws(*t->p))
        t->p++;
}

static int read_newline(struct toml_parser *t) {
    if (at(t, '\n')) {
        t->p++;
        return PSTRING_TRUE;
    }
    if (t->end - t->p >= 2 && t->p[0] == '\r' && t->p[1] == '\n') {
        t->p += 2;
        return PSTRING_TRUE;
    }
    return PSTRING_FALSE;
}

static int skip_comment(struct toml_parser *t) {
    if (!at(t, '#'))
        return PSTRING_OK;

    for (t->p++; t->p < t->end && *t->p != '\n'; t->p++) {
        if (*t->p == '\r' && t->end - t->p >= 2 && t->p[1] == '\n')
            continue;
        if (is_control((unsigned char)*t->p))
            return syntax_error(t, t->p, "control character in a comment");
    }

    return PSTRING_OK;
}

/* Whitespace, comments and newlines. */
static int skip_blank(struct toml_parser *t) {
    int rc;

    for (;;) {
        skip_ws(t);
        if ((rc = skip_comment(t)))
            return rc;
        if (!read_newline(t))
            return PSTRING_OK;
    }
}

/* Whitespace and a comment, then a newline or the end of the document. */
static int end_line(struct toml_parser *t) {
    int rc;

    skip_ws(t);
    if ((rc = skip_comment(t)))
        return rc;
    if (t->p == t->end || read_newline(t))
        return PSTRING_OK;
    return syntax_error(t, t->p, "expected the end of the line");
}

static int append(pstring_t *dst, const char *src, size_t len) {
    return pstrcatb(dst, src, len) ? PSTRING_ENOMEM : PSTRING_OK;
}

static int append_code(pstring_t *dst, uint32_t c) {
    char b[4];
    size_t n;

    if (c < 0x80) {
        b[0] = (char)c;
        n = 1;
    } else if (c < 0x800) {
        b[0] = (char)(0xC0 | (c >> 6));
        b[1] = (char)(0x80 | (c & 0x3F));
        n = 2;
    } else if (c < 0x10000) {
        b[0] = (char)(0xE0 | (c >> 12));
        b[1] = (char)(0x80 | ((c >> 6) & 0x3F));
        b[2] = (char)(0x80 | (c & 0x3F));
        n = 3;
    } else {
        b[0] = (char)(0xF0 | (c >> 18));
        b[1] = (char)(0x80 | ((c >> 12) & 0x3F));
        b[2] = (char)(0x80 | ((c >> 6) & 0x3F));
        b[3] = (char)(0x80 | (c & 0x3F));
        n = 4;
    }

    return append(dst, b, n);
}

static int hex_value(char c) {
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

/* An escape after the backslash at `t->p - 1`, in a basic string. */
static int read_escape(struct toml_parser *t, pstring_t *dst) {
    const char *start = t->p - 1;
    char c;
    int digits = 0;

    if (t->p >= t->end)
        return syntax_error(t, start, "invalid escape");

    switch ((c = *t->p++)) {
        /* clang-format off */
    case 'b': return append(dst, "\b", 1);
    case 't': return append(dst, "\t", 1);
    case 'n': return append(dst, "\n", 1);
    case 'f': return append(dst, "\f", 1);
    case 'r': return append(dst, "\r", 1);
    case 'e': return append(dst, "\x1B", 1);
    case '"': return append(dst, "\"", 1);
    case '\\': return append(dst, "\\", 1);
    case 'x': digits = 2; break;
    case 'u': digits = 4; break;
    case 'U': digits = 8; break;
    default: return syntax_error(t, start, "invalid escape");
        /* clang-format on */
    }

    uint32_t code = 0;

    if (t->end - t->p < digits)
        return syntax_error(t, start, "invalid escape");

    for (int i = 0; i < digits; i++) {
        int v = hex_value(*t->p++);

        if (v < 0)
            return syntax_error(t, start, "invalid escape");
        code = code << 4 | (uint32_t)v;
    }

    if (code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF))
        return syntax_error(t, start, "escape of an invalid code point");

    return append_code(dst, code);
}

/* After a backslash that ends a line in a multi-line basic string: skips
   whitespace and newlines up to the next character. */
static int trim_line_end(struct toml_parser *t) {
    const char *start = t->p - 1;

    skip_ws(t);
    if (!read_newline(t))
        return syntax_error(t, start, "invalid escape");

    for (;;) {
        skip_ws(t);
        if (!read_newline(t))
            return PSTRING_OK;
    }
}

/* Appends a string at `t->p` (at its opening quote) to `dst`. Multi-line
   strings are refused unless `multiline` is set. */
static int read_string(struct toml_parser *t, pstring_t *dst, int multiline) {
    const char *open = t->p;
    char quote = *t->p;
    int basic = quote == '"', many = at3(t, quote);
    int rc;

    if (many && !multiline)
        return syntax_error(t, open, "a key can't be a multi-line string");

    t->p += many ? 3 : 1;
    if (many)
        read_newline(t); /* trimmed after the opening delimiter */

    const char *run = t->p;

    for (;;) {
        if (t->p >= t->end)
            return syntax_error(t, open, "unterminated string");

        char c = *t->p;

        if (c == quote && (!many || at3(t, quote))) {
            size_t quotes = 0;

            if ((rc = append(dst, run, (size_t)(t->p - run))))
                return rc;

            if (!many) {
                t->p++;
                return PSTRING_OK;
            }

            /* up to two quotes before the closing delimiter are content */
            while (t->p + quotes < t->end && t->p[quotes] == quote)
                quotes++;
            if (quotes > 5)
                return syntax_error(t, t->p, "too many quotes");

            t->p += quotes;
            return append(dst, t->p - quotes, quotes - 3);
        }

        if (basic && c == '\\') {
            if ((rc = append(dst, run, (size_t)(t->p - run))))
                return rc;
            t->p++;

            if (many && t->p < t->end
                && (is_ws(*t->p) || *t->p == '\n' || *t->p == '\r'))
                rc = trim_line_end(t);
            else
                rc = read_escape(t, dst);

            if (rc)
                return rc;
            run = t->p;
            continue;
        }

        if (many && (c == '\n' || c == '\r')) {
            if (!read_newline(t))
                return syntax_error(t, t->p, "control character in a string");
            continue;
        }

        if (is_control((unsigned char)c)) {
            /* a newline in a one-line string is most likely its end */
            if (c == '\n' || c == '\r')
                return syntax_error(t, open, "unterminated string");
            return syntax_error(t, t->p, "control character in a string");
        }
        t->p++;
    }
}

/* Reads one part of a key into `t->key`. */
static int read_key_part(struct toml_parser *t) {
    pstrclear(&t->key);

    if (at(t, '"') || at(t, '\''))
        return read_string(t, &t->key, PSTRING_FALSE);

    const char *start = t->p;

    while (t->p < t->end && is_bare(*t->p))
        t->p++;

    if (t->p == start)
        return syntax_error(t, t->p, "expected a key");
    return append(&t->key, start, (size_t)(t->p - start));
}

/* A new node, appended to `container` under `key` if it is a dict. */
static int add_node(
    struct toml_parser *t,
    pstrobj_t *container,
    const pstring_t *key,
    pstrobj_t **out
) {
    pstrobj_t *node = pstrobj__new(t->alloc);
    int rc;

    if (!node)
        return PSTRING_ENOMEM;

    if (key) {
        pstring_t copy = { 0 };

        if (pstrdup(&copy, key, node->allocator)) {
            pstrobj_free(node);
            return PSTRING_ENOMEM;
        }
        pstrobj__set_key(node, &copy);
    }

    if ((rc = pstrobj__append(container, node))) {
        pstrobj_free(node);
        return rc == PSTRING_EEXIST ? syntax_error(t, t->p, "duplicate key")
                                    : rc;
    }

    *out = node;
    return PSTRING_OK;
}

/* A new table or array at `depth`. */
static int add_container(
    struct toml_parser *t,
    pstrobj_t *parent,
    const pstring_t *key,
    int type,
    int depth,
    pstrobj_t **out
) {
    int rc;

    if (depth >= PSTROBJ_MAX_DEPTH)
        return syntax_error(t, t->p, "nested too deeply");
    if ((rc = add_node(t, parent, key, out)))
        return rc;

    (*out)->type = type;
    return PSTRING_OK;
}

static int read_value(struct toml_parser *t, pstrobj_t *obj, int depth);
static int read_keyval(struct toml_parser *t, pstrobj_t *table, int depth);

static int read_array(struct toml_parser *t, pstrobj_t *obj, int depth) {
    const char *open = t->p;
    int rc;

    if (depth >= PSTROBJ_MAX_DEPTH)
        return syntax_error(t, t->p, "nested too deeply");

    obj->type = PSTROBJ_LIST;
    t->p++; /* '[' */

    for (;;) {
        pstrobj_t *item;

        if ((rc = skip_blank(t)))
            return rc;
        if (at(t, ']')) {
            t->p++;
            return PSTRING_OK;
        }
        if (t->p == t->end)
            return syntax_error(t, open, "unterminated array");

        if ((rc = add_node(t, obj, NULL, &item))
            || (rc = read_value(t, item, depth + 1)) || (rc = skip_blank(t)))
            return rc;

        if (at(t, ',')) {
            t->p++;
        } else if (at(t, ']')) {
            t->p++;
            return PSTRING_OK;
        } else if (t->p == t->end) {
            return syntax_error(t, open, "unterminated array");
        } else {
            return syntax_error(t, t->p, "expected ',' or ']'");
        }
    }
}

static int read_inline_table(struct toml_parser *t, pstrobj_t *obj, int depth) {
    const char *open = t->p;
    int rc;

    if (depth >= PSTROBJ_MAX_DEPTH)
        return syntax_error(t, t->p, "nested too deeply");

    obj->type = PSTROBJ_DICT;
    t->p++; /* '{' */

    if ((rc = skip_blank(t)))
        return rc;

    while (!at(t, '}')) {
        if (t->p == t->end)
            return syntax_error(t, open, "unterminated inline table");
        if ((rc = read_keyval(t, obj, depth)) || (rc = skip_blank(t)))
            return rc;

        if (at(t, ',')) {
            t->p++;
            if ((rc = skip_blank(t)))
                return rc;
        } else if (t->p == t->end) {
            return syntax_error(t, open, "unterminated inline table");
        } else if (!at(t, '}')) {
            return syntax_error(t, t->p, "expected ',' or '}'");
        }
    }

    t->p++;
    obj->flags |= TOML_FROZEN;
    return PSTRING_OK;
}

static int set_string(pstrobj_t *obj, const pstring_t *str) {
    pstring_t copy = { 0 };

    if (pstrdup(&copy, str, obj->allocator))
        return PSTRING_ENOMEM;

    pstrobj__set_string(obj, &copy);
    return PSTRING_OK;
}

/* Digits of `is_digit` with single underscores between them, at `*i`.
   Returns how many digits there were, or -1 for a misplaced underscore. */
static int read_digits(
    const char *s, size_t len, size_t *i, int (*is_digit)(char)
) {
    int count = 0;

    while (*i < len) {
        if (is_digit(s[*i])) {
            count++;
            (*i)++;
        } else if (s[*i] == '_') {
            if (count == 0 || *i + 1 >= len || !is_digit(s[*i + 1]))
                return -1;
            (*i)++;
        } else {
            break;
        }
    }

    return count;
}

static int is_hex(char c) { return hex_value(c) >= 0; }
static int is_octal(char c) { return c >= '0' && c <= '7'; }
static int is_binary(char c) { return c == '0' || c == '1'; }

/* `0x`, `0o` or `0b` followed by digits. */
static int set_radix(pstrobj_t *obj, const char *s, size_t len) {
    int (*is_digit)(char) = s[1] == 'x' ? is_hex
        : s[1] == 'o'                   ? is_octal
                                        : is_binary;
    int shift = s[1] == 'x' ? 4 : s[1] == 'o' ? 3 : 1;
    uint64_t value = 0;
    size_t i = 2;

    if (read_digits(s, len, &i, is_digit) <= 0 || i != len)
        return PSTRING_EOBJECT;

    for (i = 2; i < len; i++) {
        if (s[i] == '_')
            continue;
        if (value > ((uint64_t)INT64_MAX >> shift))
            return PSTRING_ERANGE;
        value = value << shift | (uint64_t)hex_value(s[i]);
    }

    obj->type = PSTROBJ_LONG;
    obj->as.long_ = (int64_t)value;
    return PSTRING_OK;
}

/* A decimal integer or a float, or `inf` and `nan` with an optional sign. */
static int set_number(
    struct toml_parser *t, pstrobj_t *obj, const char *s, size_t len
) {
    size_t i = 0, digits;
    int isFloat = PSTRING_FALSE, rc;

    if (len >= 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'o' || s[1] == 'b'))
        return set_radix(obj, s, len);

    if (s[0] == '+' || s[0] == '-')
        i++;

    if (len - i == 3
        && (memcmp(s + i, "inf", 3) == 0 || memcmp(s + i, "nan", 3) == 0)) {
        obj->type = PSTROBJ_DOUBLE;
        obj->as.double_ = s[i] == 'n' ? NAN
            : s[0] == '-'             ? -INFINITY
                                      : INFINITY;
        return PSTRING_OK;
    }

    size_t start = i;
    int n = read_digits(s, len, &i, pstr__isdigit);

    /* no leading zeros */
    if (n <= 0 || (s[start] == '0' && i - start > 1))
        return PSTRING_EOBJECT;

    if (i < len && s[i] == '.') {
        i++;
        isFloat = PSTRING_TRUE;
        if (read_digits(s, len, &i, pstr__isdigit) <= 0)
            return PSTRING_EOBJECT;
    }

    if (i < len && (s[i] == 'e' || s[i] == 'E')) {
        i++;
        isFloat = PSTRING_TRUE;
        if (i < len && (s[i] == '+' || s[i] == '-'))
            i++;
        if (read_digits(s, len, &i, pstr__isdigit) <= 0)
            return PSTRING_EOBJECT;
    }

    if (i != len)
        return PSTRING_EOBJECT;

    /* the text without underscores, with the decimal point of the locale */
    pstrclear(&t->str);
    for (digits = 0; digits < len; digits++) {
        char c = s[digits] == '.' ? pstr__decimal_point() : s[digits];

        if (c != '_' && (rc = append(&t->str, &c, 1)))
            return rc;
    }

    const char *text = pstrbuf(&t->str);

    if (isFloat) {
        obj->type = PSTROBJ_DOUBLE;
        obj->as.double_ = strtod(text, NULL);
        return PSTRING_OK;
    }

    /* an integer: its magnitude must fit in int64_t */
    uint64_t value = 0;
    uint64_t limit = s[0] == '-' ? (uint64_t)INT64_MAX + 1 : INT64_MAX;

    for (const char *p = text + (start > 0); *p; p++) {
        unsigned d = (unsigned)(*p - '0');

        if (value > (limit - d) / 10)
            return PSTRING_ERANGE;
        value = value * 10 + d;
    }

    obj->type = PSTROBJ_LONG;
    if (s[0] != '-')
        obj->as.long_ = (int64_t)value;
    else if (value > (uint64_t)INT64_MAX)
        obj->as.long_ = INT64_MIN;
    else
        obj->as.long_ = -(int64_t)value;
    return PSTRING_OK;
}

static int is_datetime_char(char c) {
    return pstr__isdigit(c) || c == ':' || c == '.' || c == '-' || c == '+'
        || c == 'Z' || c == 'z';
}

/* A date at `t->p`, with a time after `T` or a space, or a time alone. */
static int set_datetime(struct toml_parser *t, pstrobj_t *obj, int isTime) {
    const char *start = t->p;

    if (isTime) {
        while (t->p < t->end
               && (pstr__isdigit(*t->p) || *t->p == ':' || *t->p == '.'))
            t->p++;
    } else {
        t->p += 10; /* YYYY-MM-DD */

        if (t->end - t->p >= 3 && (*t->p == 'T' || *t->p == 't' || *t->p == ' ')
            && pstr__isdigit(t->p[1]) && pstr__isdigit(t->p[2])) {
            for (t->p++; t->p < t->end && is_datetime_char(*t->p); t->p++)
                ;
        }
    }

    pstrobj_toml_datetime_t v;

    if (pstrobj__toml_datetime_parse(&v, start, (size_t)(t->p - start)))
        return syntax_error(t, start, "invalid date or time");

    obj->type = PSTROBJ_TOML_DATETIME;
    obj->as.toml_datetime = v;
    return PSTRING_OK;
}

static int read_word(struct toml_parser *t, const char *word) {
    size_t n = strlen(word);

    if ((size_t)(t->end - t->p) < n || memcmp(t->p, word, n) != 0)
        return PSTRING_FALSE;
    if ((size_t)(t->end - t->p) > n && is_bare(t->p[n]))
        return PSTRING_FALSE;

    t->p += n;
    return PSTRING_TRUE;
}

/* The value at `t->p`, into the null node `obj` at `depth`. */
static int read_value(struct toml_parser *t, pstrobj_t *obj, int depth) {
    const char *p = t->p;
    size_t left = (size_t)(t->end - p);
    int rc;

    if (left == 0)
        return syntax_error(t, p, "expected a value");

    switch (*p) {
    case '"':
    case '\'':
        pstrclear(&t->str);
        if ((rc = read_string(t, &t->str, PSTRING_TRUE)))
            return rc;
        return set_string(obj, &t->str);
    case '[':
        return read_array(t, obj, depth);
    case '{':
        return read_inline_table(t, obj, depth);
    case 't':
    case 'f':
        if (!read_word(t, "true") && !read_word(t, "false"))
            return syntax_error(t, p, "invalid value");
        obj->type = PSTROBJ_BOOL;
        obj->as.bool_ = *p == 't';
        return PSTRING_OK;
    default:
        break;
    }

    if (left >= 5 && pstr__isdigit(p[0]) && pstr__isdigit(p[1])
        && pstr__isdigit(p[2]) && pstr__isdigit(p[3]) && p[4] == '-')
        return set_datetime(t, obj, PSTRING_FALSE);
    if (left >= 3 && pstr__isdigit(p[0]) && pstr__isdigit(p[1]) && p[2] == ':')
        return set_datetime(t, obj, PSTRING_TRUE);

    while (t->p < t->end && (is_bare(*t->p) || *t->p == '.' || *t->p == '+'))
        t->p++;

    if (t->p == p)
        return syntax_error(t, p, "expected a value");

    rc = set_number(t, obj, p, (size_t)(t->p - p));
    if (rc == PSTRING_ERANGE)
        return syntax_error(t, p, "integer out of range");
    if (rc == PSTRING_EOBJECT)
        return syntax_error(t, p, "invalid number");
    return rc;
}

/* `key = value`, with a dotted key relative to `table` at `depth`. */
static int read_keyval(struct toml_parser *t, pstrobj_t *table, int depth) {
    pstrobj_t *node;
    int rc;

    for (;;) {
        if ((rc = read_key_part(t)))
            return rc;
        skip_ws(t);

        if (!at(t, '.'))
            break;
        t->p++;
        skip_ws(t);

        /* a table that dotted keys define, here or before in this section */
        node = pstrobj_dict_get(table, &t->key);

        if (!node) {
            if ((rc = add_container(
                     t, table, &t->key, PSTROBJ_DICT, depth + 1, &node
                 )))
                return rc;
        } else if (
            node->type != PSTROBJ_DICT
            || (node->flags & (TOML_EXPLICIT | TOML_FROZEN))
        ) {
            return syntax_error(t, t->p, "key already defined");
        }

        node->flags |= TOML_PENDING;
        table = node;
        depth++;
    }

    if (!at(t, '='))
        return syntax_error(t, t->p, "expected '='");
    t->p++;
    skip_ws(t);

    if ((rc = add_node(t, table, &t->key, &node)))
        return rc;
    return read_value(t, node, depth + 1);
}

/* Makes the tables that dotted keys defined in the section of `table`
   explicit. */
static void finish_section(pstrobj_t *table) {
    for (pstrobj_t *c = table->child; c; c = c->next) {
        if (c->type == PSTROBJ_DICT && (c->flags & TOML_PENDING)) {
            c->flags = (c->flags & ~TOML_PENDING) | TOML_EXPLICIT;
            finish_section(c);
        }
    }
}

/* `[table]` or `[[array of tables]]`, at `t->p`. */
static int read_header(struct toml_parser *t, pstrobj_t *root) {
    int many = t->end - t->p >= 2 && t->p[1] == '[';
    pstrobj_t *table = root, *node;
    int depth = 0, rc;

    finish_section(t->table);
    t->p += many ? 2 : 1;
    skip_ws(t);

    for (;;) {
        if ((rc = read_key_part(t)))
            return rc;
        skip_ws(t);

        int last = !at(t, '.');

        if (!last) {
            t->p++;
            skip_ws(t);
        }

        node = pstrobj_dict_get(table, &t->key);

        if (!last) {
            if (!node) {
                if ((rc = add_container(
                         t, table, &t->key, PSTROBJ_DICT, depth + 1, &node
                     )))
                    return rc;
            } else if (
                node->type == PSTROBJ_LIST
                && (node->flags & TOML_ARRAY_OF_TABLES)
            ) {
                node = node->as.container.tail;
                depth++;
            } else if (
                node->type != PSTROBJ_DICT || (node->flags & TOML_FROZEN)
            ) {
                return syntax_error(t, t->p, "key already defined");
            }

            table = node;
            depth++;
            continue;
        }

        if (many) {
            if (!node) {
                if ((rc = add_container(
                         t, table, &t->key, PSTROBJ_LIST, depth + 1, &node
                     )))
                    return rc;
                node->flags |= TOML_ARRAY_OF_TABLES;
            } else if (
                node->type != PSTROBJ_LIST
                || !(node->flags & TOML_ARRAY_OF_TABLES)
            ) {
                return syntax_error(t, t->p, "key already defined");
            }

            if ((rc = add_container(
                     t, node, NULL, PSTROBJ_DICT, depth + 2, &table
                 )))
                return rc;
            depth += 2;
        } else {
            if (!node) {
                if ((rc = add_container(
                         t, table, &t->key, PSTROBJ_DICT, depth + 1, &node
                     )))
                    return rc;
            } else if (
                node->type != PSTROBJ_DICT
                || (node->flags & (TOML_EXPLICIT | TOML_PENDING | TOML_FROZEN))
            ) {
                return syntax_error(
                    t,
                    t->p,
                    node->type == PSTROBJ_DICT ? "table already defined"
                                               : "key already defined"
                );
            }

            table = node;
            depth++;
        }

        table->flags |= TOML_EXPLICIT;
        break;
    }

    if (!at(t, ']') || (many && (t->end - t->p < 2 || t->p[1] != ']')))
        return syntax_error(t, t->p, many ? "expected ']]'" : "expected ']'");
    t->p++;
    t->p += many;

    t->table = table;
    t->depth = depth;
    return end_line(t);
}

static int read_document(struct toml_parser *t, pstrobj_t *root) {
    int rc;

    for (;;) {
        if ((rc = skip_blank(t)))
            return rc;
        if (t->p == t->end)
            return PSTRING_OK;

        if (at(t, '['))
            rc = read_header(t, root);
        else if (!(rc = read_keyval(t, t->table, t->depth)))
            rc = end_line(t);

        if (rc)
            return rc;
    }
}

/* Removes the flags of the loader from every node of `root`. */
static void clear_flags(pstrobj_t *root) {
    for (pstrobj_t *n = root; n;) {
        n->flags &= ~TOML_FLAGS;

        if (n->child) {
            n = n->child;
            continue;
        }

        while (n != root && !n->next)
            n = n->parent;
        n = n == root ? NULL : n->next;
    }
}

/* Reports `message` with the line of `where` in `text`. */
static void report_error(
    pserde_t *s, const char *text, const char *where, const char *message
) {
    size_t line = 1;

    for (const char *p = text; p < where; p++)
        line += *p == '\n';

    pserde_fail(
        s,
        PSTRING_EOBJECT,
        "%s at line %zu",
        message ? message : "syntax error",
        line
    );
}

static int toml_load(pserde_t *s, pstrobj_t **out) {
    allocator_t *allocator = s->allocator;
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

    if (n < 0) {
        pstrfree(&buffer);
        return PSTRING_EIO;
    }

    size_t valid = pf_utf8_valid_prefix(pstrbuf(&buffer), pstrlen(&buffer));

    if (valid != pstrlen(&buffer)) {
        report_error(
            s, pstrbuf(&buffer), pstrbuf(&buffer) + valid, "invalid UTF-8"
        );
        pstrfree(&buffer);
        return PSTRING_EOBJECT;
    }

    struct toml_parser t = {
        .p = pstrbuf(&buffer),
        .end = pstrend(&buffer),
        .alloc = allocator,
    };
    pstrobj_t *root = pstrobj__new(allocator);
    int rc = PSTRING_ENOMEM;

    /* a byte order mark */
    if (t.end - t.p >= 3 && memcmp(t.p, "\xEF\xBB\xBF", 3) == 0)
        t.p += 3;

    if (root) {
        root->type = PSTROBJ_DICT;
        t.table = root;
        rc = read_document(&t, root);
    }

    if (rc && rc != PSTRING_ENOMEM)
        report_error(
            s, pstrbuf(&buffer), t.message ? t.errorAt : t.p, t.message
        );

    pstrfree(&t.key);
    pstrfree(&t.str);
    pstrfree(&buffer);

    if (rc) {
        pstrobj_free(root);
        return rc == PSTRING_ENOMEM ? rc : PSTRING_EOBJECT;
    }

    clear_flags(root);
    *out = root;
    return PSTRING_OK;
}

/* ==================================================================
   writer
   ================================================================== */

struct toml_writer {
    pf_stream_t *stream;
    const pstrobj_t *root;
    int started; /* whether anything was written, for blank lines */
};

static int write_string(pf_stream_t *s, const pstring_t *str) {
    static const char hex[] = "0123456789ABCDEF";
    const char *p = pstrbuf(str);
    size_t len = pstrlen(str), run = 0;
    int rc;

    if (!pstrisutf8(str))
        return PSTRING_EDOM;
    if ((rc = pf_stream_putc(s, '"')))
        return rc;

    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)p[i];
        char esc[6] = { '\\', 0 };
        size_t n = 2;

        switch (c) {
            /* clang-format off */
        case '"': case '\\': esc[1] = (char)c; break;
        case '\b': esc[1] = 'b'; break;
        case '\t': esc[1] = 't'; break;
        case '\n': esc[1] = 'n'; break;
        case '\f': esc[1] = 'f'; break;
        case '\r': esc[1] = 'r'; break;
            /* clang-format on */
        default:
            if (!is_control(c))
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

static int write_key(pf_stream_t *s, const pstring_t *key) {
    const char *p = pstrbuf(key);
    size_t len = pstrlen(key), i = 0;

    while (i < len && is_bare(p[i]))
        i++;

    if (len > 0 && i == len)
        return pf_stream_write_all(s, p, len);
    return write_string(s, key);
}

static int write_scalar(pf_stream_t *s, const pstrobj_t *obj) {
    char buf[PSTROBJ_TOML_DATETIME_MAX + 1];
    double d;
    int len;

    switch (obj->type) {
    case PSTROBJ_BOOL:
        return pf_stream_puts(s, obj->as.bool_ ? "true" : "false");
    case PSTROBJ_LONG:
        return pstr__stream_printf(s, "%lld", (long long)obj->as.long_);
    case PSTROBJ_DOUBLE:
        d = obj->as.double_;
        if (isnan(d))
            return pf_stream_puts(s, "nan");
        if (isinf(d))
            return pf_stream_puts(s, d < 0 ? "-inf" : "inf");
        if ((len = pstr__format_double(buf, sizeof(buf), d)) < 0)
            return len;
        return pf_stream_write_all(s, buf, (size_t)len);
    case PSTROBJ_STRING:
        return write_string(s, obj->as.string);
    case PSTROBJ_TOML_DATETIME:
        if ((len = pstrobj__toml_datetime_format(buf, &obj->as.toml_datetime))
            < 0)
            return len;
        return pf_stream_write_all(s, buf, (size_t)len);
    case PSTROBJ_NULL:
    case PSTROBJ_ULONG:
        return PSTRING_EDOM;
    default:
        return PSTRING_EINVAL;
    }
}

/* A value inside an array or inline table, or after `key = `. */
static int write_inline(pf_stream_t *s, const pstrobj_t *obj, int depth) {
    int list = obj->type == PSTROBJ_LIST, first = PSTRING_TRUE, rc;

    if (!list && obj->type != PSTROBJ_DICT)
        return write_scalar(s, obj);
    if (depth >= PSTROBJ_MAX_DEPTH)
        return PSTRING_ERANGE;

    if ((rc = pf_stream_putc(s, list ? '[' : '{')))
        return rc;

    for (const pstrobj_t *c = obj->child; c; c = c->next) {
        if (!list && c->type == PSTROBJ_NULL)
            continue;

        if ((!first && (rc = pf_stream_puts(s, ", ")))
            || (!list && first && (rc = pf_stream_putc(s, ' ')))
            || (!list
                && ((rc = write_key(s, c->key))
                    || (rc = pf_stream_puts(s, " = "))))
            || (rc = write_inline(s, c, depth + 1)))
            return rc;
        first = PSTRING_FALSE;
    }

    if (!list && !first && (rc = pf_stream_putc(s, ' ')))
        return rc;
    return pf_stream_putc(s, list ? ']' : '}');
}

/* A list written as `[[name]]` sections: one that only holds tables. */
static int is_array_of_tables(const pstrobj_t *obj) {
    if (obj->type != PSTROBJ_LIST || !obj->child)
        return PSTRING_FALSE;

    for (const pstrobj_t *c = obj->child; c; c = c->next)
        if (c->type != PSTROBJ_DICT)
            return PSTRING_FALSE;

    return PSTRING_TRUE;
}

static int is_section(const pstrobj_t *obj) {
    return obj->type == PSTROBJ_DICT || is_array_of_tables(obj);
}

/* The keys from the root to `node`, separated by dots. */
static int write_path(
    struct toml_writer *w, const pstrobj_t *node, int *first
) {
    int rc;

    if (node == w->root)
        return PSTRING_OK;
    if ((rc = write_path(w, node->parent, first)))
        return rc;
    if (node->parent->type != PSTROBJ_DICT)
        return PSTRING_OK; /* a table in an array of tables */

    if (!*first && (rc = pf_stream_putc(w->stream, '.')))
        return rc;
    *first = PSTRING_FALSE;
    return write_key(w->stream, node->key);
}

static int write_header(struct toml_writer *w, const pstrobj_t *table) {
    int many = table->parent->type == PSTROBJ_LIST, first = PSTRING_TRUE;
    int rc;

    if ((w->started && (rc = pf_stream_putc(w->stream, '\n')))
        || (rc = pf_stream_puts(w->stream, many ? "[[" : "["))
        || (rc = write_path(w, table, &first))
        || (rc = pf_stream_puts(w->stream, many ? "]]\n" : "]\n")))
        return rc;

    w->started = PSTRING_TRUE;
    return PSTRING_OK;
}

static int write_table(
    struct toml_writer *w, const pstrobj_t *table, int depth, int header
) {
    pf_stream_t *s = w->stream;
    int values = PSTRING_FALSE, sections = PSTRING_FALSE, rc;

    if (depth >= PSTROBJ_MAX_DEPTH)
        return PSTRING_ERANGE;

    for (const pstrobj_t *c = table->child; c; c = c->next) {
        if (is_section(c))
            sections = PSTRING_TRUE;
        else if (c->type != PSTROBJ_NULL)
            values = PSTRING_TRUE;
    }

    /* `[a.b]` defines `a`, unless `a` has values of its own */
    if (header && (values || !sections) && (rc = write_header(w, table)))
        return rc;

    for (const pstrobj_t *c = table->child; c; c = c->next) {
        if (is_section(c) || c->type == PSTROBJ_NULL)
            continue;

        if ((rc = write_key(s, c->key)) || (rc = pf_stream_puts(s, " = "))
            || (rc = write_inline(s, c, depth + 1))
            || (rc = pf_stream_putc(s, '\n')))
            return rc;
        w->started = PSTRING_TRUE;
    }

    for (const pstrobj_t *c = table->child; c; c = c->next) {
        if (c->type == PSTROBJ_DICT) {
            rc = write_table(w, c, depth + 1, PSTRING_TRUE);
        } else if (is_array_of_tables(c)) {
            if (depth + 1 >= PSTROBJ_MAX_DEPTH)
                return PSTRING_ERANGE;

            rc = PSTRING_OK;
            for (const pstrobj_t *e = c->child; e && !rc; e = e->next) {
                if (!(rc = write_header(w, e)))
                    rc = write_table(w, e, depth + 2, PSTRING_FALSE);
            }
        } else {
            continue;
        }

        if (rc)
            return rc;
    }

    return PSTRING_OK;
}

static int toml_save(const pstrobj_t *obj, pf_stream_t *stream, int indent) {
    struct toml_writer w = { stream, obj, PSTRING_FALSE };

    (void)indent;

    if (obj->type == PSTROBJ_POINTER)
        return PSTRING_EINVAL;
    if (obj->type != PSTROBJ_DICT)
        return PSTRING_EDOM;

    return write_table(&w, obj, 0, PSTRING_FALSE);
}

/* ==================================================================
   public
   ================================================================== */

pstrobj_t *pstrobj_load_toml(pf_stream_t *stream, allocator_t *allocator) {
    if (!stream)
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    int rc = PSTRING_OK;
    pstrobj_t *result = pserde__load_tree(
        &pserde__toml, stream, allocator, &rc
    );

    if (!result)
        PSTRTHROW(rc, pserde_last_error());
    return result;
}

int pstrobj_save_toml(const pstrobj_t *obj, pf_stream_t *stream) {
    if (!obj || !stream)
        return PSTRTHROW_EINVAL;

    int rc = toml_save(obj, stream, 0);
    return rc ? PSTRTHROW(rc, NULL) : PSTRING_OK;
}

const pserde_format_t pserde__toml = {
    .name = "toml",
    .load = toml_load,
    .save = toml_save,
};
