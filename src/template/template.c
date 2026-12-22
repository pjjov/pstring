/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include <pstring/core.h>
#include <pstring/encoding.h>
#include <pstring/io.h>
#include <pstring/object.h>
#include <pstring/search.h>
#include <pstring/template.h>
#include <pstring/transform.h>

#include <allocator.h>
#include <allocator_std.h>
#include <cpolyfill/attribute.h>
#include <cpolyfill/io.h>
#include <cpolyfill/stdc.h>

#include "../guard.h"
#include "../serde/format/number.h"

#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* A template is a flat array of operations. Their text and names are slices of
   a copy of the source, and a section knows the index of its end. */

enum op_type {
    OP_TEXT,
    OP_VALUE,
    OP_SECTION,
    OP_INVERTED,
    OP_END,
    OP_PARTIAL,
};

enum op_special {
    SPECIAL_NONE,
    SPECIAL_FIRST,
    SPECIAL_LAST,
    SPECIAL_INDEX,
};

struct op {
    unsigned char type;
    unsigned char special;
    bool raw;       /* value: no default encoding */
    bool lineStart; /* text: starts a line of the source */
    bool alone;     /* partial: alone on its line */
    pstring_t text; /* the text, the name or the indentation of a partial */
    size_t name;    /* the first name in `names` */
    size_t nnames;  /* parts of a dotted name, 0 for `.` */
    size_t nencs;   /* encodings after them, null-terminated */
    size_t end;     /* section: its OP_END. While it's open: its parent */
    size_t line;
};

struct pstrtmpl_t {
    allocator_t *allocator;
    char *source;
    size_t size; /* allocated for `source` */
    struct op *ops;
    size_t nops;
    size_t capacity;
    pstrarray_t names;
};

#define NO_SECTION SIZE_MAX
#define LAST_ERROR_SIZE 256

#if PF_HAS_THREAD_LOCAL
static PF_THREAD_LOCAL char last_error[LAST_ERROR_SIZE];
#else
static char last_error[LAST_ERROR_SIZE];
#endif

const char *pstrtmpl_last_error(void) { return last_error; }

/* Sets the message and returns `rc`. */
PF_PRINTF(2, 3)
static int fail(int rc, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vsnprintf(last_error, sizeof(last_error), fmt, args);
    va_end(args);
    return rc;
}

/* Arguments for "%.*s". Long names are cut, to leave room for the rest. */
#define NAME_ARGS(str)                                         \
    (int)(pstrlen(str) < 80 ? pstrlen(str) : 80), pstrbuf(str)

/* Ends `guard` and throws `rc`. The message is the one from `fail`, or else
   the one of an exception thrown by a function that was called. */
static int finish(pstr__guard_t *guard, int rc, const char *func) {
    const pf_exception_t *e = pf_exception_resume(
        pf_exception_thread_stack(), guard
    );

    if (rc == 0)
        return PSTRING_OK;

    /* callbacks and encodings can return the result of `||` */
    if (rc > 0)
        rc = PSTRING_EINVAL;

    if (!last_error[0] && e && e->code == rc) {
        if (e->msg)
            snprintf(last_error, sizeof(last_error), "%s", e->msg);
        return pstrrethrow(e);
    }

    return pstrthrow(rc, func, last_error[0] ? last_error : NULL);
}

/* ==================================================================
   compiling
   ================================================================== */

struct compiler {
    pstrtmpl_t *tmpl;
    const char *start;
    const char *end;
    const char *pos;
    const char *counted; /* lines are counted up to here */
    size_t nlines;
    size_t line;    /* of the current tag */
    size_t section; /* innermost open one */
    pstring_t open, close;
};

static pstring_t slice(const char *from, const char *to) {
    pstring_t out;
    pstrwrapb(&out, (char *)from, (size_t)(to - from), (size_t)(to - from));
    return out;
}

static bool is_space(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

static void trim(pstring_t *str) {
    const char *from = pstrbuf(str), *to = pstrend(str);
    while (from < to && is_space(*from))
        from++;
    while (from < to && is_space(to[-1]))
        to--;
    *str = slice(from, to);
}

static bool has_space(const pstring_t *str) {
    for (size_t i = 0; i < pstrlen(str); i++)
        if (is_space(pstrbuf(str)[i]))
            return true;
    return false;
}

static struct op *add_op(struct compiler *c, int type, const pstring_t *text) {
    pstrtmpl_t *t = c->tmpl;

    if (t->nops == t->capacity) {
        size_t capacity = t->capacity ? t->capacity * 2 : 16;
        if (capacity > SIZE_MAX / sizeof(struct op))
            return NULL;

        struct op *ops = reallocate(
            t->allocator,
            t->ops,
            t->capacity * sizeof(struct op),
            capacity * sizeof(struct op)
        );
        if (!ops)
            return NULL;

        t->ops = ops;
        t->capacity = capacity;
    }

    struct op *op = &t->ops[t->nops++];
    memset(op, 0, sizeof(*op));
    op->type = (unsigned char)type;
    op->text = *text;
    op->name = t->names.length;
    op->line = c->line;
    return op;
}

static bool at_line_start(const struct compiler *c, const char *pos) {
    return pos == c->start || pos[-1] == '\n';
}

static int add_text(struct compiler *c, const char *from, const char *to) {
    if (from == to)
        return PSTRING_OK;

    pstring_t text = slice(from, to);
    struct op *op = add_op(c, OP_TEXT, &text);
    if (!op)
        return PSTRING_ENOMEM;

    op->lineStart = at_line_start(c, from);
    return PSTRING_OK;
}

static int check_encoding(const char *name) {
    pstring_t out = { 0 };
    int rc = pstrenc(&out, PSTR(""), name);
    pstrfree(&out);
    return rc;
}

/* Splits `a.b|enc` from `expr` into the names of `op`. */
static int add_names(struct compiler *c, struct op *op, pstring_t expr) {
    pstrarray_t *names = &c->tmpl->names;
    const char *end = pstrend(&expr);
    const char *bar = pstrchr(&expr, '|');
    int rc;

    pstring_t name = slice(pstrbuf(&expr), bar ? bar : end);
    trim(&name);
    op->text = name;

    if (pstrlen(&name) == 0)
        return fail(PSTRING_EINVAL, "tag without a name at line %zu", c->line);
    if (has_space(&name))
        return fail(
            PSTRING_EINVAL,
            "whitespace in the name '%.*s' at line %zu",
            NAME_ARGS(&name),
            c->line
        );

    if (pstrequals(&name, "-first", 0)) {
        op->special = SPECIAL_FIRST;
    } else if (pstrequals(&name, "-last", 0)) {
        op->special = SPECIAL_LAST;
    } else if (pstrequals(&name, "-index", 0)) {
        op->special = SPECIAL_INDEX;
    } else if (!pstrequals(&name, ".", 0)) {
        const char *from = pstrbuf(&name), *to = pstrend(&name);

        for (const char *dot; from; from = dot ? dot + 1 : NULL) {
            dot = memchr(from, '.', (size_t)(to - from));
            pstring_t part = slice(from, dot ? dot : to);

            if (pstrlen(&part) == 0)
                return fail(
                    PSTRING_EINVAL,
                    "invalid name '%.*s' at line %zu",
                    NAME_ARGS(&name),
                    c->line
                );
            if ((rc = pstrarray_push(names, &part)))
                return rc;
            op->nnames++;
        }
    }

    if (bar && op->type != OP_VALUE)
        return fail(
            PSTRING_EINVAL,
            "encoding of the section '%.*s' at line %zu",
            NAME_ARGS(&name),
            c->line
        );

    while (bar) {
        const char *from = bar + 1;
        bar = memchr(from, '|', (size_t)(end - from));

        pstring_t enc = slice(from, bar ? bar : end);
        trim(&enc);

        /* The end is a space, a `|` or the closing delimiter, which were all
           read already. */
        *pstrend(&enc) = '\0';

        if ((rc = check_encoding(pstrbuf(&enc))))
            return rc == PSTRING_ENOMEM ? rc
                                        : fail(
                                              rc,
                                              "unknown encoding '%.*s' at "
                                              "line %zu",
                                              NAME_ARGS(&enc),
                                              c->line
                                          );
        if ((rc = pstrarray_push(names, &enc)))
            return rc;
        op->nencs++;
    }

    return PSTRING_OK;
}

static int end_section(struct compiler *c, pstring_t name) {
    trim(&name);

    if (c->section == NO_SECTION)
        return fail(
            PSTRING_EINVAL,
            "'%.*s' closes no section at line %zu",
            NAME_ARGS(&name),
            c->line
        );

    if (!pstrequal(&c->tmpl->ops[c->section].text, &name))
        return fail(
            PSTRING_EINVAL,
            "'%.*s' closes the section '%.*s' at line %zu",
            NAME_ARGS(&name),
            NAME_ARGS(&c->tmpl->ops[c->section].text),
            c->line
        );

    if (!add_op(c, OP_END, &name))
        return PSTRING_ENOMEM;

    struct op *section = &c->tmpl->ops[c->section];
    c->section = section->end;
    section->end = c->tmpl->nops - 1;
    return PSTRING_OK;
}

static int set_delimiters(struct compiler *c, pstring_t text) {
    trim(&text);
    const char *from = pstrbuf(&text), *to = pstrend(&text);
    const char *mid = from;

    while (mid < to && !is_space(*mid))
        mid++;

    pstring_t open = slice(from, mid), close = slice(mid, to);
    trim(&close);

    if (pstrlen(&open) == 0 || pstrlen(&close) == 0 || has_space(&close)
        || pstrchr(&text, '='))
        return fail(PSTRING_EINVAL, "invalid delimiters at line %zu", c->line);

    c->open = open;
    c->close = close;
    return PSTRING_OK;
}

static int add_partial(
    struct compiler *c, pstring_t name, const pstring_t *indent
) {
    struct op *op = add_op(c, OP_PARTIAL, indent ? indent : PSTR(""));
    if (!op)
        return PSTRING_ENOMEM;

    trim(&name);
    if (pstrlen(&name) == 0 || has_space(&name))
        return fail(
            PSTRING_EINVAL, "invalid name of a partial at line %zu", c->line
        );

    op->alone = indent != NULL;
    op->nnames = 1;
    return pstrarray_push(&c->tmpl->names, &name);
}

/* If the tag between `*from` and `*to` is alone on its line, extends it to the
   whole line, with the line ending. */
static bool take_line(
    const struct compiler *c, const char **from, const char **to
) {
    const char *first = *from, *last = *to;

    while (first > c->start && (first[-1] == ' ' || first[-1] == '\t'))
        first--;
    while (last < c->end && (*last == ' ' || *last == '\t'))
        last++;

    if (!at_line_start(c, first))
        return false;

    if (last < c->end) {
        if (*last == '\r' && c->end - last > 1)
            last++;
        if (*last != '\n')
            return false;
        last++;
    }

    *from = first;
    *to = last;
    return true;
}

static void count_lines(struct compiler *c, const char *pos) {
    for (; c->counted < pos; c->counted++)
        c->nlines += *c->counted == '\n';
}

/* Compiles the tag at `tag`, with the text before it. */
static int compile_tag(struct compiler *c, const char *tag) {
    const char *body = tag + pstrlen(&c->open);
    count_lines(c, tag);
    c->line = c->nlines;

    while (body < c->end && is_space(*body))
        body++;

    char sigil = body < c->end ? *body : '\0';
    if (sigil && strchr("#^/>&!={", sigil))
        body++;
    else
        sigil = '\0';

    /* `{{{name}}}` and `{{=<% %>=}}` have another character at the end */
    char extra = sigil == '{' ? '}' : sigil == '=' ? '=' : '\0';
    pstring_t rest = slice(body, c->end);
    const char *close;

    while ((close = pstrstr(&rest, &c->close)) && extra
           && (close == body || close[-1] != extra))
        rest = slice(close + 1, c->end);

    if (!close)
        return fail(PSTRING_EINVAL, "tag is not closed at line %zu", c->line);

    pstring_t text = slice(body, extra ? close - 1 : close);
    const char *from = tag, *to = close + pstrlen(&c->close);
    count_lines(c, to); /* before `add_names` writes to the source */
    bool alone = sigil && !strchr("&{", sigil) && take_line(c, &from, &to);
    int rc = add_text(c, c->pos, from);

    /* A partial can be indented, which is added before the first operation of
       every line. Text does that, so a line that starts with a tag gets an
       empty one. */
    if (!rc && !alone && at_line_start(c, tag)) {
        struct op *op = add_op(c, OP_TEXT, PSTR(""));
        if (op)
            op->lineStart = true;
        else
            rc = PSTRING_ENOMEM;
    }

    c->pos = to;
    if (rc)
        return rc;

    switch (sigil) {
    case '!':
        return PSTRING_OK;
    case '=':
        return set_delimiters(c, text);
    case '/':
        return end_section(c, text);
    case '>': {
        pstring_t indent = slice(from, tag);
        return add_partial(c, text, alone ? &indent : NULL);
    }
    case '#':
    case '^': {
        struct op *op = add_op(
            c, sigil == '#' ? OP_SECTION : OP_INVERTED, &text
        );
        if (!op)
            return PSTRING_ENOMEM;
        op->end = c->section;
        c->section = c->tmpl->nops - 1;
        return add_names(c, op, text);
    }
    default: {
        struct op *op = add_op(c, OP_VALUE, &text);
        if (!op)
            return PSTRING_ENOMEM;
        op->raw = sigil != '\0';
        return add_names(c, op, text);
    }
    }
}

static int compile(struct compiler *c) {
    int rc;

    while (c->pos < c->end) {
        pstring_t rest = slice(c->pos, c->end);
        const char *tag = pstrstr(&rest, &c->open);

        if (!tag) {
            if ((rc = add_text(c, c->pos, c->end)))
                return rc;
            break;
        }
        if ((rc = compile_tag(c, tag)))
            return rc;
    }

    if (c->section != NO_SECTION) {
        const struct op *op = &c->tmpl->ops[c->section];
        return fail(
            PSTRING_EINVAL,
            "section '%.*s' is not closed at line %zu",
            NAME_ARGS(&op->text),
            op->line
        );
    }

    return PSTRING_OK;
}

pstrtmpl_t *pstrtmpl_compile(const pstring_t *src, allocator_t *allocator) {
    last_error[0] = '\0';

    if (!src) {
        fail(PSTRING_EINVAL, "invalid argument");
        return PSTRTHROW_NULL(PSTRING_EINVAL);
    }

    if (!allocator)
        allocator = &standard_allocator;

    size_t length = pstrlen(src);
    pstrtmpl_t *t = zallocate(allocator, sizeof(*t));
    char *source = t ? allocate(allocator, length + 1) : NULL;

    if (!source) {
        if (t)
            deallocate(allocator, t, sizeof(*t));
        fail(PSTRING_ENOMEM, "out of memory");
        return PSTRTHROW_NULL(PSTRING_ENOMEM);
    }

    memcpy(source, pstrbuf(src), length);
    source[length] = '\0';

    t->allocator = allocator;
    t->source = source;
    t->size = length + 1;
    t->names.allocator = allocator;

    struct compiler c = {
        .tmpl = t,
        .start = source,
        .end = source + length,
        .pos = source,
        .counted = source,
        .nlines = 1,
        .section = NO_SECTION,
        .open = PSTRWRAP("{{"),
        .close = PSTRWRAP("}}"),
    };

    pstr__guard_t guard;
    pstr__guard_begin(&guard);

    int rc = compile(&c);
    if (rc == PSTRING_ENOMEM)
        fail(rc, "out of memory");
    if (rc)
        pstrtmpl_free(t);

    return finish(&guard, rc, __func__) ? NULL : t;
}

void pstrtmpl_free(pstrtmpl_t *tmpl) {
    if (!tmpl)
        return;

    allocator_t *allocator = tmpl->allocator;
    pstrarray_free(&tmpl->names);
    if (tmpl->ops)
        deallocate(allocator, tmpl->ops, tmpl->capacity * sizeof(struct op));
    deallocate(allocator, tmpl->source, tmpl->size);
    deallocate(allocator, tmpl, sizeof(*tmpl));
}

/* ==================================================================
   rendering
   ================================================================== */

/* A value that names are looked up in, on the C stack. */
struct frame {
    const struct frame *up;
    const pstrobj_t *obj;
    bool item; /* of a list */
    size_t index;
};

struct renderer {
    pf_stream_t *stream;
    const char *encoding; /* NULL for none */
    pstrtmpl_partial_fn *partial;
    void *user;
    bool strict;
    int depth;
    pstring_t scratch[2];
    /* Added to lines, starting from `indentStart`. The part before it is for
       the templates that include this one. */
    pstring_t indent;
    size_t indentStart;
};

static int write_bytes(struct renderer *r, const char *data, size_t length) {
    return length ? pf_stream_write_all(r->stream, data, length) : 0;
}

static int write_text(struct renderer *r, const struct op *op) {
    const char *pos = pstrbuf(&op->text), *end = pstrend(&op->text);
    const char *indent = pstrbuf(&r->indent) + r->indentStart;
    size_t length = pstrlen(&r->indent) - r->indentStart;
    bool lineStart = op->lineStart;
    int rc;

    if (length == 0)
        return write_bytes(r, pos, (size_t)(end - pos));

    do {
        const char *next = memchr(pos, '\n', (size_t)(end - pos));
        bool blank = next == pos || (next == pos + 1 && *pos == '\r');
        next = next ? next + 1 : end;

        if ((lineStart && !blank && (rc = write_bytes(r, indent, length)))
            || (rc = write_bytes(r, pos, (size_t)(next - pos))))
            return rc;

        lineStart = true;
        pos = next;
    } while (pos < end);

    return PSTRING_OK;
}

/* Finds the value of a name, or returns NULL. `tmp` holds the value of
   `-first`, `-last` and `-index`. */
static const pstrobj_t *find_value(
    const pstrtmpl_t *t,
    const struct op *op,
    const struct frame *frame,
    pstrobj_t *tmp
) {
    if (op->special != SPECIAL_NONE) {
        while (frame && !frame->item)
            frame = frame->up;
        if (!frame)
            return NULL;

        if (op->special == SPECIAL_INDEX) {
            tmp->type = PSTROBJ_LONG;
            tmp->as.long_ = (int64_t)frame->index;
        } else {
            tmp->type = PSTROBJ_BOOL;
            tmp->as.bool_ = op->special == SPECIAL_FIRST
                ? frame->index == 0
                : frame->obj->next == NULL;
        }
        return tmp;
    }

    if (op->nnames == 0)
        return frame->obj;

    const pstring_t *names = &t->names.items[op->name];
    const pstrobj_t *obj = NULL;

    for (; !obj && frame; frame = frame->up)
        if (frame->obj && frame->obj->type == PSTROBJ_DICT)
            obj = pstrobj_dict_get(frame->obj, &names[0]);

    /* only the first name is looked up in the sections around */
    for (size_t i = 1; obj && i < op->nnames; i++)
        obj = obj->type == PSTROBJ_DICT ? pstrobj_dict_get(obj, &names[i])
                                        : NULL;
    return obj;
}

static bool is_empty(const pstrobj_t *obj) {
    if (!obj)
        return true;

    switch (obj->type) {
    case PSTROBJ_NULL:
        return true;
    case PSTROBJ_BOOL:
        return !obj->as.bool_;
    case PSTROBJ_STRING:
        return pstrlen(obj->as.string) == 0;
    case PSTROBJ_LIST:
        return obj->child == NULL;
    default:
        return false;
    }
}

/* Slices the text of `obj`, written to `buf` if it isn't a string. */
static int value_text(
    pstring_t *out, const pstrobj_t *obj, char *buf, size_t size
) {
    int len = 0;

    switch (obj->type) {
    case PSTROBJ_NULL:
        break;
    case PSTROBJ_BOOL:
        len = snprintf(buf, size, "%s", obj->as.bool_ ? "true" : "false");
        break;
    case PSTROBJ_LONG:
        len = snprintf(buf, size, "%lld", (long long)obj->as.long_);
        break;
    case PSTROBJ_ULONG:
        len = snprintf(buf, size, "%llu", (unsigned long long)obj->as.ulong_);
        break;
    case PSTROBJ_DOUBLE:
        if (isfinite(obj->as.double_))
            len = pstr__format_double(buf, size, obj->as.double_);
        else /* the names in TOML, as JSON has none */
            len = snprintf(
                buf,
                size,
                "%s",
                isnan(obj->as.double_)    ? "nan"
                    : obj->as.double_ < 0 ? "-inf"
                                          : "inf"
            );
        break;
    case PSTROBJ_STRING:
        return pstrslice(out, obj->as.string, 0, pstrlen(obj->as.string));
    case PSTROBJ_TOML_DATETIME:
        len = pstrobj_toml_datetime_format(buf, &obj->as.toml_datetime);
        break;
    default:
        return PSTRING_EOBJECT;
    }

    return len < 0 ? len : pstrwrapb(out, buf, (size_t)len, (size_t)len);
}

static int write_value(
    struct renderer *r,
    const pstrtmpl_t *t,
    const struct op *op,
    const struct frame *frame
) {
    char buf[64];
    pstring_t text;
    pstrobj_t tmp;
    const pstrobj_t *obj = find_value(t, op, frame, &tmp);
    int rc;

    if (!obj)
        return !r->strict ? PSTRING_OK
                          : fail(
                                PSTRING_ENOENT,
                                "no value for '%.*s' at line %zu",
                                NAME_ARGS(&op->text),
                                op->line
                            );

    if ((rc = value_text(&text, obj, buf, sizeof(buf))))
        return fail(
            rc,
            "'%.*s' can't be written as text at line %zu",
            NAME_ARGS(&op->text),
            op->line
        );

    const pstring_t *src = &text;
    size_t count = op->nencs;
    if (count == 0 && !op->raw && r->encoding)
        count = 1;

    for (size_t i = 0; i < count; i++) {
        pstring_t *dst = &r->scratch[i % 2];
        const char *name = op->nencs
            ? pstrbuf(&t->names.items[op->name + op->nnames + i])
            : r->encoding;

        pstrclear(dst);
        if ((rc = pstrenc(dst, src, name)))
            return fail(
                rc,
                "can't encode '%.*s' as '%.40s' at line %zu",
                NAME_ARGS(&op->text),
                name,
                op->line
            );
        src = dst;
    }

    return write_bytes(r, pstrbuf(src), pstrlen(src));
}

static int render(
    struct renderer *r,
    const pstrtmpl_t *t,
    size_t from,
    size_t to,
    const struct frame *frame
);

static int render_section(
    struct renderer *r,
    const pstrtmpl_t *t,
    size_t index,
    const struct frame *frame
) {
    const struct op *op = &t->ops[index];
    pstrobj_t tmp;
    const pstrobj_t *obj = find_value(t, op, frame, &tmp);
    int rc = PSTRING_OK;

    if (is_empty(obj) != (op->type == OP_INVERTED))
        return PSTRING_OK;

    /* these don't change what `.` is */
    if (op->type == OP_INVERTED || op->special != SPECIAL_NONE)
        return render(r, t, index + 1, op->end, frame);

    struct frame inner = { .up = frame, .obj = obj };
    if (obj->type != PSTROBJ_LIST)
        return render(r, t, index + 1, op->end, &inner);

    inner.item = true;
    for (inner.obj = obj->child; !rc && inner.obj; inner.index++) {
        rc = render(r, t, index + 1, op->end, &inner);
        inner.obj = inner.obj->next;
    }
    return rc;
}

static int render_partial(
    struct renderer *r,
    const pstrtmpl_t *t,
    const struct op *op,
    const struct frame *frame
) {
    const pstring_t *name = &t->names.items[op->name];
    const pstrtmpl_t *partial = NULL;
    int rc = PSTRING_OK;

    if (r->partial) {
        pstr__guard_t guard;
        last_error[0] = '\0';
        pstr__guard_begin(&guard);
        rc = r->partial(&partial, name, r->user);

        const pf_exception_t *e = pf_exception_resume(
            pf_exception_thread_stack(), &guard
        );
        if (rc && rc != PSTRING_ENOENT && e && e->code == rc)
            return pstrrethrow(e); /* `finish` throws it to the caller */
    }

    /* keeps the message if the callback failed to compile it */
    if (rc && rc != PSTRING_ENOENT)
        return last_error[0] ? rc
                             : fail(
                                   rc,
                                   "can't load the partial '%.*s' at line %zu",
                                   NAME_ARGS(name),
                                   op->line
                               );
    if (rc || !partial)
        return !r->strict ? PSTRING_OK
                          : fail(
                                PSTRING_ENOENT,
                                "no partial '%.*s' at line %zu",
                                NAME_ARGS(name),
                                op->line
                            );

    size_t length = pstrlen(&r->indent), start = r->indentStart;

    /* in the middle of a line, only the text around it is indented */
    if (!op->alone)
        r->indentStart = length;
    else if ((rc = pstrcat(&r->indent, &op->text)))
        return rc;

    rc = render(r, partial, 0, partial->nops, frame);
    pstr__setlen(&r->indent, length);
    r->indentStart = start;
    return rc;
}

static int render(
    struct renderer *r,
    const pstrtmpl_t *t,
    size_t from,
    size_t to,
    const struct frame *frame
) {
    int rc = PSTRING_OK;

    if (r->depth == PSTRTMPL_MAX_DEPTH)
        return fail(
            PSTRING_ERANGE, "more than %d levels deep", PSTRTMPL_MAX_DEPTH
        );
    r->depth++;

    for (size_t i = from; !rc && i < to; i++) {
        const struct op *op = &t->ops[i];

        switch (op->type) {
        case OP_TEXT:
            rc = write_text(r, op);
            break;
        case OP_VALUE:
            rc = write_value(r, t, op, frame);
            break;
        case OP_SECTION:
        case OP_INVERTED:
            rc = render_section(r, t, i, frame);
            i = op->end;
            break;
        case OP_PARTIAL:
            rc = render_partial(r, t, op, frame);
            break;
        }
    }

    r->depth--;
    return rc;
}

int pstrtmpl_render(
    const pstrtmpl_t *tmpl,
    const pstrobj_t *data,
    const pstrtmpl_options_t *options,
    pf_stream_t *stream
) {
    last_error[0] = '\0';

    if (!tmpl || !stream) {
        fail(PSTRING_EINVAL, "invalid argument");
        return PSTRTHROW_EINVAL;
    }

    struct renderer r = { .stream = stream, .encoding = "html" };
    struct frame root = { .obj = data };

    if (options) {
        if (options->encoding)
            r.encoding = *options->encoding ? options->encoding : NULL;
        r.partial = options->partial;
        r.user = options->user;
        r.strict = options->strict != 0;
    }

    pstr__guard_t guard;
    pstr__guard_begin(&guard);

    int rc = render(&r, tmpl, 0, tmpl->nops, &root);
    pstrfree(&r.scratch[0]);
    pstrfree(&r.scratch[1]);
    pstrfree(&r.indent);

    return finish(&guard, rc, __func__);
}

int pstrtmpl_render_buffer(
    const pstrtmpl_t *tmpl,
    const pstrobj_t *data,
    const pstrtmpl_options_t *options,
    pstring_t *dst
) {
    last_error[0] = '\0';

    if (!tmpl || !dst || !pstrowned(dst)) {
        fail(PSTRING_EINVAL, "invalid argument");
        return PSTRTHROW_EINVAL;
    }

    size_t length = pstrlen(dst);
    pf_stream_t stream;
    pstr__guard_t guard;
    pstr__guard_begin(&guard);

    int rc = pf_stream_pstring(&stream, dst);
    if (!rc) {
        rc = pstrtmpl_render(tmpl, data, options, &stream);
        pf_stream_close(&stream);
        if (rc)
            pstr__setlen(dst, length);
    }

    return finish(&guard, rc, __func__);
}
