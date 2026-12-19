/*  pstring - fully-featured string library for C

    Copyright 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include <pstring/core.h>
#include <pstring/format.h>
#include <pstring/io.h>
#include <pstring/object.h>
#include <pstring/serde.h>
#include <pstring/transform.h>

#include <allocator.h>
#include <allocator_std.h>
#include <cpolyfill/attribute.h>
#include <cpolyfill/io.h>
#include <cpolyfill/stdc.h>

#include "../guard.h"
#include "format/backend.h"
#include "format/number.h"

#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ==================================================================
   state
   ================================================================== */

enum { CTX_OBJECT, CTX_VALUE };

/* One segment of the JSON Pointer of the current value: a key, or an
   index when `name` is NULL. Segments live on the stack of the functions
   that push them. */
struct seg {
    struct seg *up;
    const char *name;
    size_t len;
    size_t index;
};

/* What the running callback describes: the fields of an object, or one
   value (a list item, the root, the value of `pserde_value`). */
struct ctx {
    int kind;
    const pstring_t *key; /* load, object: the pending key */
    bool pending;         /* load: a value waits to be taken */
    bool end;             /* load, object: the call after all keys */
    bool written;         /* save, value: the value was written */
    pstrobj_t *seen;      /* load, object: the keys taken */
};

/* Builds a tree from events. The first value replaces the value of
   `root`, and the rest goes inside it. */
struct builder {
    pstrobj_t *root;
    pstrobj_t *cur; /* the innermost open container */
    allocator_t *alloc;
    pstring_t key;
    bool hasKey;
    bool started;
    bool done;
    int depth;
    int maxDepth;
};

/* Reads a tree as tokens, without recursion. */
struct walker {
    const pstrobj_t *root;
    const pstrobj_t *cont; /* the innermost open container */
    const pstrobj_t *node; /* the next item of `cont`, NULL to close it */
    int closed;            /* the kind of the container just closed */
    bool key;              /* the key of `node` comes first */
    bool started;
    bool done;
};

struct pserde__impl {
    const pserde_format_t *format;
    int mode;
    bool ran;
    bool opened;
    bool stop;
    size_t errors;

    /* reading */
    int (*read)(pserde_t *s, pserde_scan_t *token);
    pserde_scan_t tok;
    pstring_t keyScratch;
    pstrobj_t *scalarScratch;
    struct walker walker;
    const pstrobj_t *source; /* pserde_init_obj */
    pstrobj_t *loaded;       /* loaded with `format->load` */

    /* writing */
    bool building;
    struct builder builder;
    pstrobj_t *target; /* pserde_init_obj */
    pstrobj_t *built;  /* to be saved with `format->save` */

    struct ctx *ctx;
    struct seg *seg;
    int depth;
    pstring_t path;

    pserde_error_fn errorFn;
    void *errorUser;
};

#define LAST_ERROR_SIZE 512

#if PF_HAS_THREAD_LOCAL
static PF_THREAD_LOCAL char last_error[LAST_ERROR_SIZE];
#else
static char last_error[LAST_ERROR_SIZE];
#endif

static void set_last_error(const char *msg) {
    snprintf(last_error, sizeof(last_error), "%s", msg ? msg : "");
}

const char *pserde_last_error(void) { return last_error; }

/* ==================================================================
   formats
   ================================================================== */

#define MAX_FORMATS 32

static const pserde_format_t *registered[MAX_FORMATS];
static size_t nregistered;

static const pserde_format_t *const builtin[] = {
    &pserde__json,
    &pserde__xml,
    &pserde__toml,
};

static bool can_save(const pserde_format_t *f) {
    return (f->begin && f->end && f->key && f->scalar) || f->save;
}

static bool can_load(const pserde_format_t *f) { return f->read || f->load; }

const pserde_format_t *pserde_find_format(const char *name) {
    if (!name)
        return NULL;

    for (size_t i = nregistered; i-- > 0;)
        if (0 == strcmp(registered[i]->name, name))
            return registered[i];

    for (size_t i = 0; i < sizeof(builtin) / sizeof(*builtin); i++)
        if (0 == strcmp(builtin[i]->name, name))
            return builtin[i];

    return NULL;
}

int pserde_register(const pserde_format_t *format) {
    if (!format || !format->name || (!can_save(format) && !can_load(format)))
        return PSTRTHROW_EINVAL;

    for (size_t i = 0; i < nregistered; i++) {
        if (0 == strcmp(registered[i]->name, format->name)) {
            registered[i] = format;
            return PSTRING_OK;
        }
    }

    if (nregistered >= MAX_FORMATS)
        return PSTRTHROW(PSTRING_ENOMEM, "too many formats");

    registered[nregistered++] = format;
    return PSTRING_OK;
}

static bool is_text(const pserde_t *s) {
    const pserde_format_t *f = s->impl->format;
    return f && (f->flags & PSERDE_FORMAT_TEXT);
}

/* ==================================================================
   errors and paths
   ================================================================== */

static void path_segment(pstring_t *out, const struct seg *g) {
    char buf[32];

    pstrcatc(out, '/');

    if (!g->name) {
        snprintf(buf, sizeof(buf), "%zu", g->index);
        pstrcats(out, buf, strlen(buf));
        return;
    }

    for (size_t i = 0; i < g->len; i++) {
        if (g->name[i] == '~')
            pstrcats(out, "~0", 2);
        else if (g->name[i] == '/')
            pstrcats(out, "~1", 2);
        else
            pstrcatc(out, g->name[i]);
    }
}

const char *pserde_path(pserde_t *s) {
    if (!s || !s->impl)
        return "";

    struct pserde__impl *I = s->impl;
    size_t count = 0;

    pstrclear(&I->path);

    for (const struct seg *g = I->seg; g; g = g->up)
        count++;

    /* Segments link from the leaf up: write them from the root down. */
    for (size_t n = count; n > 0; n--) {
        const struct seg *g = I->seg;

        for (size_t i = 1; i < n; i++)
            g = g->up;
        path_segment(&I->path, g);
    }

    return pstrbuf(&I->path);
}

static void report(pserde_t *s, int code, const char *fmt, va_list args) {
    struct pserde__impl *I = s ? s->impl : NULL;
    char text[256];

    if (!I)
        return;

    vsnprintf(text, sizeof(text), fmt, args);

    const char *path = pserde_path(s);
    I->errors++;

    if (!s->failed) {
        s->failed = true;
        s->error = code;
        pstrclear(&s->message);

        if (*path) {
            pstrcats(&s->message, path, strlen(path));
            pstrcats(&s->message, ": ", 2);
        }
        pstrcats(&s->message, text, strlen(text));
    }

    if (s->err && *path)
        fprintf(s->err, "%s: %s\n", path, text);
    else if (s->err)
        fprintf(s->err, "%s\n", text);

    if (I->errorFn)
        I->errorFn(s, code, path, text, I->errorUser);

    if (code != PSTRING_EINVAL || I->mode != PSERDE_LOAD)
        I->stop = true;
}

PF_PRINTF(3, 4)
static void fail(pserde_t *s, int code, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    report(s, code, fmt, args);
    va_end(args);
}

void pserde_fail(pserde_t *s, int code, const char *fmt, ...) {
    if (!s || !s->impl || !fmt || code >= 0)
        return;

    va_list args;
    va_start(args, fmt);
    report(s, code, fmt, args);
    va_end(args);
}

void pserde_verror(pserde_t *s, const char *fmt, va_list args) {
    if (s && s->impl && fmt)
        report(s, PSTRING_EINVAL, fmt, args);
}

void pserde_error(pserde_t *s, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    pserde_verror(s, fmt, args);
    va_end(args);
}

static void stop_with(pserde_t *s, int code, const char *msg) {
    if (!s->impl->stop)
        fail(s, code, "%s", msg);
    s->impl->stop = true;
}

/* A NULL argument or a field used where it can't be: a bug of the
   caller, so the run stops. */
static bool bad_arg(pserde_t *s, const char *msg) {
    if (s && s->impl)
        stop_with(s, PSTRING_EINVAL, msg);
    return false;
}

static void callback_result(pserde_t *s, int rc) {
    if (rc < 0 && !s->impl->stop) {
        if (!s->failed)
            fail(s, rc, "the callback failed with error %d", rc);
        s->impl->stop = true;
    }
}

static void push(pserde_t *s, struct seg *g, const char *name, size_t len) {
    g->up = s->impl->seg;
    g->name = name;
    g->len = len;
    g->index = 0;
    s->impl->seg = g;
}

static void push_index(pserde_t *s, struct seg *g, size_t index) {
    push(s, g, NULL, 0);
    g->index = index;
}

static void pop(pserde_t *s, struct seg *g) {
    if (s->impl->seg == g)
        s->impl->seg = g->up;
}

/* Enters a list or dict, refusing to go deeper than `max_depth`. */
static bool deeper(pserde_t *s) {
    struct pserde__impl *I = s->impl;

    if (I->depth >= s->max_depth) {
        stop_with(
            s,
            I->mode == PSERDE_LOAD ? PSTRING_EOBJECT : PSTRING_ERANGE,
            "nested too deeply"
        );
        return false;
    }

    I->depth++;
    return true;
}

/* ==================================================================
   tree builder
   ================================================================== */

static void builder_init(
    struct builder *b, pstrobj_t *root, allocator_t *alloc, int maxDepth
) {
    memset(b, 0, sizeof(*b));
    b->root = root;
    b->alloc = alloc;
    b->maxDepth = maxDepth;
}

static void builder_free(struct builder *b) {
    pstrfree(&b->key);
    b->hasKey = false;
}

/* The node of the next value: the root, or a new item of `cur`. */
static int builder_node(struct builder *b, pstrobj_t **out) {
    pstrobj_t *node;
    int rc;

    if (b->done)
        return PSTRING_EINVAL;

    if (!b->started) {
        b->started = true;
        *out = b->root;
        return PSTRING_OK;
    }

    if (!(node = pstrobj__new(b->alloc)))
        return PSTRING_ENOMEM;

    if (b->cur->type == PSTROBJ_DICT) {
        if (!b->hasKey) {
            pstrobj_free(node);
            return PSTRING_EINVAL;
        }

        pstrobj__set_key(node, &b->key);
        memset(&b->key, 0, sizeof(b->key));
        b->hasKey = false;
    }

    if ((rc = pstrobj__append(b->cur, node))) {
        pstrobj_free(node);
        return rc;
    }

    *out = node;
    return PSTRING_OK;
}

static int builder_begin(struct builder *b, int kind) {
    pstrobj_t *node;
    int rc;

    if (b->depth >= b->maxDepth)
        return PSTRING_ERANGE;

    if ((rc = builder_node(b, &node)))
        return rc;

    if ((rc = kind == PSTROBJ_DICT ? pstrobj_set_dict(node)
                                   : pstrobj_set_list(node)))
        return rc;

    b->cur = node;
    b->depth++;
    return PSTRING_OK;
}

static int builder_end(struct builder *b) {
    if (!b->cur)
        return PSTRING_EINVAL;

    b->depth--;

    if (b->cur == b->root) {
        b->cur = NULL;
        b->done = true;
    } else {
        b->cur = b->cur->parent;
    }

    return PSTRING_OK;
}

static int builder_key(struct builder *b, const pstring_t *key) {
    if (!b->cur || b->cur->type != PSTROBJ_DICT || b->hasKey)
        return PSTRING_EINVAL;

    pstrfree(&b->key);
    memset(&b->key, 0, sizeof(b->key));

    if (pstrdup(&b->key, key, b->alloc))
        return PSTRING_ENOMEM;

    b->hasKey = true;
    return PSTRING_OK;
}

static int builder_scalar(struct builder *b, const pstrobj_t *value) {
    pstrobj_t *node;
    int rc;

    if (value->type == PSTROBJ_LIST || value->type == PSTROBJ_DICT)
        return PSTRING_EINVAL;

    if ((rc = builder_node(b, &node)) || (rc = pstrobj__assign(node, value)))
        return rc;

    if (node == b->root)
        b->done = true;

    return PSTRING_OK;
}

/* ==================================================================
   tree walker
   ================================================================== */

static void walker_init(struct walker *w, const pstrobj_t *root) {
    memset(w, 0, sizeof(*w));
    w->root = root;
}

static void walker_value(
    struct walker *w, const pstrobj_t *n, pserde_scan_t *t
) {
    if (n->type == PSTROBJ_LIST || n->type == PSTROBJ_DICT) {
        t->token = n->type == PSTROBJ_DICT ? PSERDE_TOKEN_BEGIN_DICT
                                           : PSERDE_TOKEN_BEGIN_LIST;
        w->cont = n;
        w->node = n->child;
        w->key = n->type == PSTROBJ_DICT;
        return;
    }

    t->token = PSERDE_TOKEN_SCALAR;
    t->scalar = (pstrobj_t *)n;

    if (n == w->root)
        w->done = true;
}

static void walker_next(struct walker *w, pserde_scan_t *t) {
    if (w->done) {
        t->token = PSERDE_TOKEN_END;
        return;
    }

    if (!w->started) {
        w->started = true;
        walker_value(w, w->root, t);
        return;
    }

    if (!w->node) {
        t->token = PSERDE_TOKEN_CLOSE;
        w->closed = w->cont->type;

        if (w->cont == w->root) {
            w->done = true;
            return;
        }

        w->node = w->cont->next;
        w->cont = w->cont->parent;
        w->key = w->cont->type == PSTROBJ_DICT;
        return;
    }

    if (w->key) {
        static pstring_t empty;

        t->token = PSERDE_TOKEN_KEY;
        t->key = w->node->key ? w->node->key : &empty;
        w->key = false;
        return;
    }

    const pstrobj_t *n = w->node;

    w->node = n->next;
    w->key = w->cont->type == PSTROBJ_DICT;
    walker_value(w, n, t);
}

static int tree_read(pserde_t *s, pserde_scan_t *t) {
    walker_next(&s->impl->walker, t);
    return PSTRING_OK;
}

/* ==================================================================
   reading
   ================================================================== */

static bool is_value_token(int token) {
    return token == PSERDE_TOKEN_BEGIN_DICT || token == PSERDE_TOKEN_BEGIN_LIST
        || token == PSERDE_TOKEN_SCALAR;
}

static const char *read_message(int rc) {
    switch (rc) {
    case PSTRING_EOBJECT:
        return "syntax error";
    case PSTRING_ENOMEM:
        return "out of memory";
    case PSTRING_EIO:
        return "read error";
    default:
        return "invalid document";
    }
}

/* Reads the next token into `I->tok`; END after a fatal error. */
static void next(pserde_t *s) {
    struct pserde__impl *I = s->impl;

    I->tok.token = PSERDE_TOKEN_END;
    I->tok.key = &I->keyScratch;
    I->tok.scalar = I->scalarScratch;

    if (I->stop)
        return;

    size_t errors = I->errors;
    int rc = I->read(s, &I->tok);

    if (rc < 0) {
        I->tok.token = PSERDE_TOKEN_END;
        if (errors == I->errors)
            fail(s, rc, "%s", read_message(rc));
        I->stop = true;
    }
}

/* The type of the value whose first token is pending, or -1. */
static int tok_type(const struct pserde__impl *I) {
    switch (I->tok.token) {
    case PSERDE_TOKEN_BEGIN_DICT:
        return PSTROBJ_DICT;
    case PSERDE_TOKEN_BEGIN_LIST:
        return PSTROBJ_LIST;
    case PSERDE_TOKEN_SCALAR:
        return I->tok.scalar->type;
    default:
        return -1;
    }
}

static bool tok_null(const struct pserde__impl *I) {
    return I->tok.token == PSERDE_TOKEN_SCALAR
        && I->tok.scalar->type == PSTROBJ_NULL;
}

static void unexpected_end(pserde_t *s) {
    stop_with(s, PSTRING_EOBJECT, "unexpected end of the document");
}

/* Skips the rest of the value whose first token is pending. */
static void skip_value(pserde_t *s) {
    struct pserde__impl *I = s->impl;
    size_t depth = 1;

    if (I->tok.token != PSERDE_TOKEN_BEGIN_DICT
        && I->tok.token != PSERDE_TOKEN_BEGIN_LIST)
        return;

    while (depth > 0 && !I->stop) {
        next(s);

        switch (I->tok.token) {
        case PSERDE_TOKEN_BEGIN_DICT:
        case PSERDE_TOKEN_BEGIN_LIST:
            depth++;
            break;
        case PSERDE_TOKEN_CLOSE:
            depth--;
            break;
        case PSERDE_TOKEN_END:
            unexpected_end(s);
            return;
        default:
            break;
        }
    }
}

static const char *type_name(int type) {
    switch (type) {
    case PSTROBJ_NULL:
        return "null";
    case PSTROBJ_BOOL:
        return "a boolean";
    case PSTROBJ_LONG:
    case PSTROBJ_ULONG:
        return "an integer";
    case PSTROBJ_DOUBLE:
        return "a number";
    case PSTROBJ_STRING:
        return "a string";
    case PSTROBJ_TOML_DATETIME:
        return "a date-time";
    case PSTROBJ_LIST:
        return "a list";
    case PSTROBJ_DICT:
        return "an object";
    default:
        return "a value";
    }
}

/* Reports that the pending value isn't `expected`, and skips it. */
static void mismatch(pserde_t *s, const char *expected) {
    fail(
        s,
        PSTRING_EINVAL,
        "expected %s, got %s",
        expected,
        type_name(tok_type(s->impl))
    );
    skip_value(s);
}

/* Copies the pending value, its first token already read, into `b`. */
static int read_into(pserde_t *s, struct builder *b) {
    struct pserde__impl *I = s->impl;
    int rc;

    for (;;) {
        switch (I->tok.token) {
        case PSERDE_TOKEN_BEGIN_DICT:
            rc = builder_begin(b, PSTROBJ_DICT);
            break;
        case PSERDE_TOKEN_BEGIN_LIST:
            rc = builder_begin(b, PSTROBJ_LIST);
            break;
        case PSERDE_TOKEN_CLOSE:
            rc = builder_end(b);
            break;
        case PSERDE_TOKEN_KEY:
            rc = builder_key(b, I->tok.key);
            break;
        case PSERDE_TOKEN_SCALAR:
            rc = builder_scalar(b, I->tok.scalar);
            break;
        default:
            unexpected_end(s);
            return PSTRING_EOBJECT;
        }

        if (rc == PSTRING_ERANGE) {
            stop_with(s, PSTRING_EOBJECT, "nested too deeply");
            return PSTRING_EOBJECT;
        } else if (rc == PSTRING_EEXIST) {
            stop_with(s, PSTRING_EOBJECT, "duplicate key");
            return PSTRING_EOBJECT;
        } else if (rc) {
            stop_with(s, rc, read_message(rc));
            return rc;
        }

        if (b->done)
            return PSTRING_OK;

        next(s);

        if (I->stop)
            return s->error ? s->error : PSTRING_EOBJECT;
    }
}

/* ==================================================================
   writing
   ================================================================== */

static const char *write_message(int rc) {
    switch (rc) {
    case PSTRING_EIO:
        return "write error";
    case PSTRING_EDOM:
        return "the format can't represent the value";
    case PSTRING_ENOMEM:
        return "out of memory";
    case PSTRING_EEXIST:
        return "duplicate key";
    case PSTRING_ERANGE:
        return "nested too deeply";
    default:
        return "the value can't be saved";
    }
}

static bool written(pserde_t *s, int rc) {
    if (rc >= 0)
        return true;

    stop_with(s, rc, write_message(rc));
    return false;
}

static bool w_begin(pserde_t *s, int kind) {
    struct pserde__impl *I = s->impl;

    if (I->stop)
        return false;
    if (I->building)
        return written(s, builder_begin(&I->builder, kind));
    return written(s, I->format->begin(s, kind));
}

static bool w_end(pserde_t *s, int kind) {
    struct pserde__impl *I = s->impl;

    if (I->stop)
        return false;
    if (I->building)
        return written(s, builder_end(&I->builder));
    return written(s, I->format->end(s, kind));
}

static bool w_key(pserde_t *s, const pstring_t *key) {
    struct pserde__impl *I = s->impl;

    if (I->stop)
        return false;
    if (I->building)
        return written(s, builder_key(&I->builder, key));
    return written(s, I->format->key(s, key));
}

static bool w_scalar(pserde_t *s, const pstrobj_t *value) {
    struct pserde__impl *I = s->impl;

    if (I->stop)
        return false;
    if (I->building)
        return written(s, builder_scalar(&I->builder, value));
    return written(s, I->format->scalar(s, value));
}

static void wrap_name(pstring_t *out, const char *name) {
    size_t len = strlen(name);
    pstrwrapb(out, (char *)name, len, len);
}

/* Writes the tree `tree` as a value. */
static void write_tree(pserde_t *s, const pstrobj_t *tree) {
    struct pserde__impl *I = s->impl;
    struct walker w;
    pserde_scan_t t;
    int depth = 0;

    walker_init(&w, tree);

    while (!w.done && !I->stop) {
        walker_next(&w, &t);

        switch (t.token) {
        case PSERDE_TOKEN_BEGIN_DICT:
        case PSERDE_TOKEN_BEGIN_LIST:
            if (!deeper(s))
                break;
            depth++;
            w_begin(
                s,
                t.token == PSERDE_TOKEN_BEGIN_DICT ? PSTROBJ_DICT : PSTROBJ_LIST
            );
            break;
        case PSERDE_TOKEN_CLOSE:
            depth--;
            I->depth--;
            w_end(s, w.closed);
            break;
        case PSERDE_TOKEN_KEY:
            w_key(s, t.key);
            break;
        case PSERDE_TOKEN_SCALAR:
            w_scalar(s, t.scalar);
            break;
        default:
            break;
        }
    }

    I->depth -= depth;
}

/* A scalar on the stack, only for writing: never pass it to functions
   that change it. */
static void scalar_init(pstrobj_t *o, int type) {
    memset(o, 0, sizeof(*o));
    o->type = type;
}

/* ==================================================================
   running callbacks
   ================================================================== */

/* A value callback or a list item callback. */
struct call {
    pserde_fn fn;
    void *value;
    pserde_item_fn item;
    size_t index;
    void *user;
};

static int invoke(pserde_t *s, const struct call *c) {
    return c->fn ? c->fn(s, c->value) : c->item(s, c->index, c->user);
}

/* Runs a value callback: on the pending value when loading, to write one
   value when saving, or to release it. */
static void run_value(pserde_t *s, const struct call *call) {
    struct pserde__impl *I = s->impl;
    struct ctx c = { .kind = CTX_VALUE, .pending = I->mode == PSERDE_LOAD };
    struct ctx *prev = I->ctx;

    I->ctx = &c;
    int rc = invoke(s, call);
    I->ctx = prev;
    callback_result(s, rc);

    if (I->stop)
        return;

    if (I->mode == PSERDE_LOAD && c.pending) {
        fail(s, PSTRING_EINVAL, "unexpected %s", type_name(tok_type(I)));
        skip_value(s);
    } else if (I->mode == PSERDE_SAVE && !c.written) {
        fail(s, PSTRING_EINVAL, "no value was written");
    }
}

/* Runs an object callback once (saving, releasing). */
static void run_object(pserde_t *s, pserde_fn fn, void *value) {
    struct pserde__impl *I = s->impl;
    struct ctx c = { .kind = CTX_OBJECT };
    struct ctx *prev = I->ctx;

    I->ctx = &c;
    int rc = fn(s, value);
    I->ctx = prev;
    callback_result(s, rc);
}

static void mark_seen(pserde_t *s, struct ctx *c, const pstring_t *key) {
    if (!c->seen) {
        if (!(c->seen = pstrobj__new(NULL)) || pstrobj_set_dict(c->seen)) {
            stop_with(s, PSTRING_ENOMEM, "out of memory");
            return;
        }
    }

    if (!pstrobj_dict_put(c->seen, key))
        stop_with(s, PSTRING_ENOMEM, "out of memory");
}

/* Loads the pending object: calls `fn` for each key and at the end. */
static void load_object(pserde_t *s, pserde_fn fn, void *value) {
    struct pserde__impl *I = s->impl;
    bool empty = is_text(s) && tok_null(I);
    pstring_t key = { 0 };
    int rc;

    if (!empty && I->tok.token != PSERDE_TOKEN_BEGIN_DICT) {
        mismatch(s, "an object");
        return;
    }

    if (!deeper(s))
        return;

    struct ctx c = { .kind = CTX_OBJECT };
    struct ctx *prev = I->ctx;
    I->ctx = &c;

    while (!empty && !I->stop) {
        struct seg g;

        next(s);

        if (I->tok.token == PSERDE_TOKEN_CLOSE)
            break;
        if (I->tok.token != PSERDE_TOKEN_KEY) {
            if (!I->stop)
                stop_with(s, PSTRING_EOBJECT, "syntax error: expected a key");
            break;
        }

        if (pstrcpy(&key, I->tok.key)) {
            stop_with(s, PSTRING_ENOMEM, "out of memory");
            break;
        }

        push(s, &g, pstrbuf(&key), pstrlen(&key));
        next(s);

        if (!is_value_token(I->tok.token)) {
            if (!I->stop)
                unexpected_end(s);
            pop(s, &g);
            break;
        }

        if (c.seen && pstrobj_dict_get(c.seen, &key)) {
            fail(s, PSTRING_EINVAL, "duplicate key");
            skip_value(s);
        } else {
            c.key = &key;
            c.pending = true;
            rc = fn(s, value);
            callback_result(s, rc);
            c.key = NULL;

            if (!I->stop && c.pending) {
                c.pending = false;
                if (!s->allow_unknown)
                    fail(s, PSTRING_EINVAL, "unknown key");
                skip_value(s);
            } else if (!I->stop) {
                mark_seen(s, &c, &key);
            }
        }

        pop(s, &g);
    }

    if (!I->stop) {
        c.end = true;
        rc = fn(s, value);
        callback_result(s, rc);
    }

    I->ctx = prev;
    I->depth--;
    pstrobj_free(c.seen);
    pstrfree(&key);
}

/* Loading: whether the pending value can be read as a list. Reports and
   skips anything else. */
static bool pending_list(pserde_t *s) {
    struct pserde__impl *I = s->impl;

    if (I->tok.token == PSERDE_TOKEN_BEGIN_LIST || (is_text(s) && tok_null(I)))
        return true;

    mismatch(s, "a list");
    return false;
}

/* Loads the pending list: runs `item` with each item pending. */
static void load_items(pserde_t *s, pserde_item_fn item, void *user) {
    struct pserde__impl *I = s->impl;

    if (is_text(s) && tok_null(I))
        return;

    if (I->tok.token != PSERDE_TOKEN_BEGIN_LIST) {
        mismatch(s, "a list");
        return;
    }

    if (!deeper(s))
        return;

    for (size_t i = 0; !I->stop; i++) {
        struct call call = { .item = item, .index = i, .user = user };
        struct seg g;

        next(s);

        if (I->tok.token == PSERDE_TOKEN_CLOSE)
            break;
        if (!is_value_token(I->tok.token)) {
            if (!I->stop)
                unexpected_end(s);
            break;
        }

        push_index(s, &g, i);
        run_value(s, &call);
        pop(s, &g);
    }

    I->depth--;
}

/* Saves a list of `count` items, or releases them. */
static void each_item(
    pserde_t *s, size_t count, pserde_item_fn item, void *user
) {
    struct pserde__impl *I = s->impl;
    bool saving = I->mode == PSERDE_SAVE;

    if (saving) {
        if (!deeper(s))
            return;
        if (!w_begin(s, PSTROBJ_LIST)) {
            I->depth--;
            return;
        }
    }

    for (size_t i = 0; i < count && !I->stop; i++) {
        struct call call = { .item = item, .index = i, .user = user };
        struct seg g;

        push_index(s, &g, i);
        run_value(s, &call);
        pop(s, &g);
    }

    if (saving) {
        w_end(s, PSTROBJ_LIST);
        I->depth--;
    }
}

/* ==================================================================
   field functions: common parts
   ================================================================== */

/* Saving: writes the key of a named field, or claims the value of a
   value callback. True when the value should be written. */
static bool save_begin(pserde_t *s, const char *name, struct seg *g) {
    struct pserde__impl *I = s ? s->impl : NULL;

    if (!I || I->stop || I->mode != PSERDE_SAVE || !I->ctx)
        return false;

    struct ctx *c = I->ctx;

    if (c->kind == CTX_OBJECT) {
        pstring_t key;

        if (!name)
            return bad_arg(s, "a field of an object needs a name");

        push(s, g, name, strlen(name));
        wrap_name(&key, name);

        if (!w_key(s, &key)) {
            pop(s, g);
            return false;
        }
        return true;
    }

    if (name) {
        stop_with(s, PSTRING_EINVAL, "a value outside an object has no name");
        return false;
    }
    if (c->written) {
        stop_with(s, PSTRING_EINVAL, "a value was already written");
        return false;
    }

    c->written = true;
    return true;
}

static bool release_begin(pserde_t *s, const char *name, struct seg *g) {
    struct pserde__impl *I = s ? s->impl : NULL;

    if (!I || I->stop || I->mode != PSERDE_RELEASE || !I->ctx)
        return false;

    if (name && I->ctx->kind == CTX_OBJECT)
        push(s, g, name, strlen(name));
    return true;
}

/* Loading: whether `name` names the pending value. */
static bool matches(const pserde_t *s, const char *name) {
    const struct pserde__impl *I = s ? s->impl : NULL;

    if (!I || I->stop || I->mode != PSERDE_LOAD || !I->ctx || !I->ctx->pending)
        return false;

    if (I->ctx->kind == CTX_VALUE)
        return name == NULL;

    return name && pstrequalb(I->ctx->key, name, strlen(name));
}

static void take(pserde_t *s) { s->impl->ctx->pending = false; }

/* Loading: the pending scalar, or NULL when there is nothing to store:
   after a mismatch, or for a null that `allow_null` leaves alone. */
static const pstrobj_t *load_scalar(pserde_t *s, const char *expected) {
    struct pserde__impl *I = s->impl;

    if (I->tok.token != PSERDE_TOKEN_SCALAR) {
        mismatch(s, expected);
        return NULL;
    }

    if (I->tok.scalar->type == PSTROBJ_NULL) {
        if (!s->allow_null)
            mismatch(s, expected);
        return NULL;
    }

    return I->tok.scalar;
}

/* Loading: the pending value as text in `out`, which may use `buf`. A
   text format gives any scalar as text, and every format a TOML date-time.
   `size` is at least PSTROBJ_TOML_DATETIME_MAX + 1. */
static bool load_text(pserde_t *s, pstring_t *out, char *buf, size_t size) {
    struct pserde__impl *I = s->impl;
    const pstrobj_t *o = I->tok.scalar;
    int len = 0;

    if (I->tok.token != PSERDE_TOKEN_SCALAR) {
        mismatch(s, "a string");
        return false;
    }

    if (o->type == PSTROBJ_STRING) {
        pstrslice(out, o->as.string, 0, pstrlen(o->as.string));
        return true;
    }

    if (o->type == PSTROBJ_TOML_DATETIME) {
        len = pstrobj__toml_datetime_format(buf, &o->as.toml_datetime);
        if (len < 0)
            len = 0;
        pstrwrapb(out, buf, (size_t)len, (size_t)len);
        return true;
    }

    if (!is_text(s) || o->type == PSTROBJ_POINTER) {
        if (o->type != PSTROBJ_NULL || !s->allow_null)
            mismatch(s, "a string");
        return false;
    }

    switch (o->type) {
    case PSTROBJ_BOOL:
        len = snprintf(buf, size, "%s", o->as.bool_ ? "true" : "false");
        break;
    case PSTROBJ_LONG:
        len = snprintf(buf, size, "%lld", (long long)o->as.long_);
        break;
    case PSTROBJ_ULONG:
        len = snprintf(buf, size, "%llu", (unsigned long long)o->as.ulong_);
        break;
    case PSTROBJ_DOUBLE:
        len = pstr__format_double(buf, size, o->as.double_);
        break;
    default:
        len = 0;
        break;
    }

    if (len < 0)
        len = 0;

    pstrwrapb(out, buf, (size_t)len, (size_t)len);
    return true;
}

/* ==================================================================
   running
   ================================================================== */

static int init_impl(
    pserde_t *s, const pserde_format_t *format, int mode, pf_stream_t *stream
) {
    memset(s, 0, sizeof(*s));
    s->max_depth = PSTROBJ_MAX_DEPTH;

    if (mode != PSERDE_SAVE && mode != PSERDE_LOAD && mode != PSERDE_RELEASE)
        return PSTRING_EINVAL;

    if (mode == PSERDE_SAVE && format && !can_save(format))
        return PSTRING_ENOSYS;
    if (mode == PSERDE_LOAD && format && !can_load(format))
        return PSTRING_ENOSYS;

    struct pserde__impl *I = allocate(&standard_allocator, sizeof(*I));

    if (!I)
        return PSTRING_ENOMEM;

    memset(I, 0, sizeof(*I));
    I->format = format;
    I->mode = mode;
    s->impl = I;
    s->stream = stream;
    return PSTRING_OK;
}

static int init_named(
    pserde_t *s, const char *format, int mode, pf_stream_t *stream
) {
    const pserde_format_t *f = NULL;
    char msg[128];

    if (!s || (mode != PSERDE_RELEASE && (!format || !stream))) {
        set_last_error("invalid argument");
        return PSTRING_EINVAL;
    }

    if (mode != PSERDE_RELEASE && !(f = pserde_find_format(format))) {
        snprintf(msg, sizeof(msg), "unknown format \"%s\"", format);
        set_last_error(msg);
        memset(s, 0, sizeof(*s));
        return PSTRING_ENOSYS;
    }

    int rc = init_impl(s, f, mode, stream);

    if (rc == PSTRING_ENOSYS) {
        snprintf(msg, sizeof(msg), "the format \"%s\" can't do that", format);
        set_last_error(msg);
    } else if (rc) {
        set_last_error(rc == PSTRING_ENOMEM ? "out of memory" : "invalid mode");
    }

    return rc;
}

int pserde_init_format(
    pserde_t *s, const pserde_format_t *format, int mode, pf_stream_t *stream
) {
    if (!s || (mode != PSERDE_RELEASE && (!format || !stream)))
        return PSTRTHROW_EINVAL;

    int rc = init_impl(s, format, mode, stream);
    return rc ? PSTRTHROW(rc, NULL) : PSTRING_OK;
}

int pserde_init(
    pserde_t *s, const char *format, int mode, pf_stream_t *stream
) {
    int rc = init_named(s, format, mode, stream);
    return rc ? PSTRTHROW(rc, last_error) : PSTRING_OK;
}

int pserde_init_obj(pserde_t *s, int mode, pstrobj_t *obj) {
    if (!s || (mode != PSERDE_RELEASE && !obj))
        return PSTRTHROW_EINVAL;

    int rc = init_impl(s, NULL, mode, NULL);

    if (rc)
        return PSTRTHROW(rc, NULL);

    if (mode == PSERDE_SAVE)
        s->impl->target = obj;
    else if (mode == PSERDE_LOAD)
        s->impl->source = obj;

    return PSTRING_OK;
}

void pserde_free(pserde_t *s) {
    if (!s)
        return;

    struct pserde__impl *I = s->impl;

    if (I) {
        if (I->opened && I->format->close)
            I->format->close(s);

        builder_free(&I->builder);
        pstrobj_free(I->loaded);
        pstrobj_free(I->built);
        pstrobj_free(I->scalarScratch);
        pstrfree(&I->keyScratch);
        pstrfree(&I->path);
        deallocate(&standard_allocator, I, sizeof(*I));
        s->impl = NULL;
    }

    pstrfree(&s->message);
    memset(&s->message, 0, sizeof(s->message));
}

void pserde_set_error_fn(pserde_t *s, pserde_error_fn fn, void *user) {
    if (s && s->impl) {
        s->impl->errorFn = fn;
        s->impl->errorUser = user;
    }
}

static bool open_format(pserde_t *s) {
    struct pserde__impl *I = s->impl;
    int rc;

    if (I->format->open && (rc = I->format->open(s))) {
        stop_with(
            s, rc, rc == PSTRING_ENOMEM ? "out of memory" : "open failed"
        );
        return false;
    }

    I->opened = true;
    return true;
}

/* Sets up the reader or writer of a run. */
static int prepare(pserde_t *s) {
    struct pserde__impl *I = s->impl;
    const pserde_format_t *f = I->format;
    int rc;

    if (s->max_depth <= 0)
        s->max_depth = PSTROBJ_MAX_DEPTH;

    if (I->mode == PSERDE_LOAD) {
        if (I->source) {
            walker_init(&I->walker, I->source);
            I->read = tree_read;
        } else if (f->read) {
            if (!(I->scalarScratch = pstrobj__new(NULL))) {
                stop_with(s, PSTRING_ENOMEM, "out of memory");
                return s->error;
            }
            if (!open_format(s))
                return s->error;
            I->read = f->read;
        } else {
            if ((rc = f->load(s, &I->loaded))) {
                stop_with(s, rc, read_message(rc));
                return rc;
            }
            walker_init(&I->walker, I->loaded);
            I->read = tree_read;
        }
    } else if (I->mode == PSERDE_SAVE) {
        if (I->target) {
            builder_init(&I->builder, I->target, s->allocator, INT_MAX);
            I->building = true;
        } else if (f->begin) {
            if (!open_format(s))
                return s->error;
        } else {
            if (!(I->built = pstrobj__new(NULL))) {
                stop_with(s, PSTRING_ENOMEM, "out of memory");
                return s->error;
            }
            builder_init(&I->builder, I->built, NULL, INT_MAX);
            I->building = true;
        }
    }

    return PSTRING_OK;
}

static int run_body(pserde_t *s, pserde_fn fn, void *value, bool isValue) {
    struct pserde__impl *I = s->impl;

    if (I->ran) {
        set_last_error("a pserde_t runs only once");
        return PSTRING_EINVAL;
    }

    I->ran = true;

    if (prepare(s) == PSTRING_OK) {
        struct ctx root = {
            .kind = CTX_VALUE,
            .pending = I->mode == PSERDE_LOAD,
        };

        I->ctx = &root;

        if (I->mode == PSERDE_LOAD)
            next(s);

        if (isValue)
            pserde_value(s, NULL, fn, value);
        else
            pserde_object(s, NULL, fn, value);

        if (I->mode == PSERDE_LOAD && !I->stop) {
            next(s);
            if (I->tok.token != PSERDE_TOKEN_END && !I->stop)
                stop_with(
                    s, PSTRING_EOBJECT, "syntax error: content after the value"
                );
        }

        if (I->mode == PSERDE_SAVE && I->built && !I->stop)
            written(s, I->format->save(I->built, s->stream, s->indent));

        I->ctx = NULL;
    }

    if (s->failed)
        set_last_error(pstrbuf(&s->message));

    return s->failed ? s->error : PSTRING_OK;
}

/* Runs in a guard: the callbacks and what they call may throw, which would
   leave `s` half done. The callers throw the result with its message. */
static int run(pserde_t *s, pserde_fn fn, void *value, bool isValue) {
    pstr__guard_t guard;
    pstr__guard_begin(&guard);

    int rc = run_body(s, fn, value, isValue);
    pstr__guard_end(&guard);
    return rc;
}

static int run_checked(pserde_t *s, pserde_fn fn, void *value, bool isValue) {
    if (!s || !s->impl || !fn)
        return PSTRTHROW_EINVAL;

    int rc = run(s, fn, value, isValue);
    return rc ? PSTRTHROW(rc, last_error) : PSTRING_OK;
}

int pserde_run(pserde_t *s, pserde_fn fn, void *value) {
    return run_checked(s, fn, value, false);
}

int pserde_run_value(pserde_t *s, pserde_fn fn, void *value) {
    return run_checked(s, fn, value, true);
}

/* Like pserde_save, but never throws. */
static int save_value(
    const char *format, pf_stream_t *stream, pserde_fn fn, const void *value
) {
    pserde_t s;
    int rc;

    if (!fn) {
        set_last_error("invalid argument");
        return PSTRING_EINVAL;
    }

    if ((rc = init_named(&s, format, PSERDE_SAVE, stream)))
        return rc;

    rc = run(&s, fn, (void *)value, false);
    pserde_free(&s);
    return rc;
}

/* `%J` */
static int format_json(
    pf_stream_t *dst, const char *spec, pstrfmt_args_t *args
) {
    (void)spec;
    pserde_fn fn = va_arg(args->list, pserde_fn);
    const void *value = va_arg(args->list, const void *);
    return save_value("json", dst, fn, value);
}

/* When linking statically, this file is only included if something else uses
   it. Every `pserde_fn` that does anything, which `%J` needs, also does. */
PF_CONSTRUCTOR(register_json) { pstrfmt_register('J', format_json); }

int pserde_save(
    const char *format, pf_stream_t *stream, pserde_fn fn, const void *value
) {
    int rc = save_value(format, stream, fn, value);
    return rc ? PSTRTHROW(rc, last_error) : PSTRING_OK;
}

/* Like pserde_load, but never throws. */
static int load_stream(
    const char *format, pf_stream_t *stream, pserde_fn fn, void *value
) {
    pserde_t s;
    int rc;

    if (!fn) {
        set_last_error("invalid argument");
        return PSTRING_EINVAL;
    }

    if ((rc = init_named(&s, format, PSERDE_LOAD, stream)))
        return rc;

    rc = run(&s, fn, value, false);
    pserde_free(&s);
    return rc;
}

int pserde_load(
    const char *format, pf_stream_t *stream, pserde_fn fn, void *value
) {
    int rc = load_stream(format, stream, fn, value);
    return rc ? PSTRTHROW(rc, last_error) : PSTRING_OK;
}

/* Reports an error that happened outside of a run. */
static int fail_with(int code, const char *msg) {
    set_last_error(msg);
    return code;
}

static int save_buffer(
    const char *format, pstring_t *out, pserde_fn fn, const void *value
) {
    pf_stream_t stream;
    size_t length = pstrlen(out);

    if (!out)
        return fail_with(PSTRING_EINVAL, "invalid argument");
    if (pf_stream_pstring(&stream, out))
        return fail_with(PSTRING_ENOMEM, "out of memory");

    int rc = save_value(format, &stream, fn, value);
    pf_stream_close(&stream);

    if (rc)
        pstr__setlen(out, length);
    return rc;
}

static int load_buffer(
    const char *format, const pstring_t *in, pserde_fn fn, void *value
) {
    pf_stream_t stream;

    if (!in)
        return fail_with(PSTRING_EINVAL, "invalid argument");
    if (pf_stream_memory(&stream, pstrbuf(in), pstrlen(in), false, NULL))
        return fail_with(PSTRING_ENOMEM, "out of memory");

    int rc = load_stream(format, &stream, fn, value);
    pf_stream_close(&stream);
    return rc;
}

int pserde_save_buffer(
    const char *format, pstring_t *out, pserde_fn fn, const void *value
) {
    int rc = save_buffer(format, out, fn, value);
    return rc ? PSTRTHROW(rc, last_error) : PSTRING_OK;
}

int pserde_load_buffer(
    const char *format, const pstring_t *in, pserde_fn fn, void *value
) {
    int rc = load_buffer(format, in, fn, value);
    return rc ? PSTRTHROW(rc, last_error) : PSTRING_OK;
}

int pserde_save_path(
    const char *format, const char *path, pserde_fn fn, const void *value
) {
    pstring_t buffer = { 0 };
    int rc;

    if (!path)
        rc = fail_with(PSTRING_EINVAL, "invalid argument");
    else if (!(rc = save_buffer(format, &buffer, fn, value))) {
        rc = pf_write_file(path, pstrbuf(&buffer), pstrlen(&buffer), 0);
        if (rc)
            set_last_error("can't write the file");
    }

    pstrfree(&buffer);
    return rc ? PSTRTHROW(rc, last_error) : PSTRING_OK;
}

int pserde_load_path(
    const char *format, const char *path, pserde_fn fn, void *value
) {
    void *data;
    size_t size;
    int rc;

    if (!path)
        rc = fail_with(PSTRING_EINVAL, "invalid argument");
    else if ((rc = pf_read_file(path, &data, &size, &standard_allocator)))
        set_last_error("can't read the file");
    else {
        pstring_t text;
        pstrwrapb(&text, data, size, size);
        rc = load_buffer(format, &text, fn, value);
        pf_read_file_free(data, size, &standard_allocator);
    }

    return rc ? PSTRTHROW(rc, last_error) : PSTRING_OK;
}

static int run_obj(pstrobj_t *obj, int mode, pserde_fn fn, void *value) {
    pserde_t s;
    int rc;

    if (!fn || (mode != PSERDE_RELEASE && !obj)) {
        set_last_error("invalid argument");
        return PSTRTHROW_EINVAL;
    }

    if ((rc = init_impl(&s, NULL, mode, NULL))) {
        set_last_error("out of memory");
        return PSTRTHROW(rc, last_error);
    }

    if (mode == PSERDE_SAVE)
        s.impl->target = obj;
    else
        s.impl->source = obj;

    rc = run(&s, fn, value, false);
    pserde_free(&s);
    return rc ? PSTRTHROW(rc, last_error) : PSTRING_OK;
}

int pserde_save_obj(pstrobj_t *out, pserde_fn fn, const void *value) {
    return run_obj(out, PSERDE_SAVE, fn, (void *)value);
}

int pserde_load_obj(const pstrobj_t *in, pserde_fn fn, void *value) {
    return run_obj((pstrobj_t *)in, PSERDE_LOAD, fn, value);
}

int pserde_release(pserde_fn fn, void *value, allocator_t *allocator) {
    pserde_t s;
    int rc;

    if (!fn) {
        set_last_error("invalid argument");
        return PSTRTHROW_EINVAL;
    }

    if ((rc = init_impl(&s, NULL, PSERDE_RELEASE, NULL))) {
        set_last_error("out of memory");
        return PSTRTHROW(rc, last_error);
    }

    s.allocator = allocator;
    rc = run(&s, fn, value, false);
    pserde_free(&s);
    return rc ? PSTRTHROW(rc, last_error) : PSTRING_OK;
}

/* ==================================================================
   bridge to pstrobj
   ================================================================== */

static pstrobj_t *load_tree(
    const pserde_format_t *format,
    pf_stream_t *stream,
    allocator_t *allocator,
    int *rc
) {
    pstrobj_t *tree = NULL;
    struct builder b;
    pserde_t s;

    if ((*rc = init_impl(&s, format, PSERDE_LOAD, stream)))
        return NULL;

    s.allocator = allocator;

    if (format->load) {
        if ((*rc = format->load(&s, &tree)) && !s.failed)
            fail(&s, *rc, "%s", read_message(*rc));
        if (*rc)
            set_last_error(pstrbuf(&s.message));
        pserde_free(&s);
        return *rc ? NULL : tree;
    }

    if (!(tree = pstrobj__new(allocator))) {
        pserde_free(&s);
        *rc = PSTRING_ENOMEM;
        return NULL;
    }

    builder_init(&b, tree, allocator, PSTROBJ_MAX_DEPTH);
    s.impl->ran = true;

    if (prepare(&s) == PSTRING_OK) {
        next(&s);

        if (!s.impl->stop && read_into(&s, &b) == PSTRING_OK) {
            next(&s);
            if (s.impl->tok.token != PSERDE_TOKEN_END && !s.impl->stop)
                stop_with(&s, PSTRING_EOBJECT, "content after the value");
        }
    }

    builder_free(&b);
    *rc = s.failed ? s.error : PSTRING_OK;
    if (*rc)
        set_last_error(pstrbuf(&s.message));
    pserde_free(&s);

    if (*rc) {
        pstrobj_free(tree);
        return NULL;
    }

    return tree;
}

/* The trees are loaded and saved in a guard, as `run`: the callers throw. */
pstrobj_t *pserde__load_tree(
    const pserde_format_t *format,
    pf_stream_t *stream,
    allocator_t *allocator,
    int *rc
) {
    pstr__guard_t guard;
    pstr__guard_begin(&guard);

    pstrobj_t *tree = load_tree(format, stream, allocator, rc);
    pstr__guard_end(&guard);
    return tree;
}

static int save_tree(
    const pstrobj_t *obj,
    const pserde_format_t *format,
    pf_stream_t *stream,
    int indent
) {
    pserde_t s;
    int rc;

    if (format->save)
        return format->save(obj, stream, indent);

    if ((rc = init_impl(&s, format, PSERDE_SAVE, stream)))
        return rc;

    s.indent = indent;
    s.impl->ran = true;

    if (prepare(&s) == PSTRING_OK)
        write_tree(&s, obj);

    rc = s.failed ? s.error : PSTRING_OK;
    pserde_free(&s);
    return rc;
}

int pserde__save_tree(
    const pstrobj_t *obj,
    const pserde_format_t *format,
    pf_stream_t *stream,
    int indent
) {
    pstr__guard_t guard;
    pstr__guard_begin(&guard);

    int rc = save_tree(obj, format, stream, indent);
    pstr__guard_end(&guard);
    return rc;
}

/* ==================================================================
   inside a callback
   ================================================================== */

static int mode_of(const pserde_t *s) {
    return s && s->impl ? s->impl->mode : -1;
}

bool pserde_saving(const pserde_t *s) { return mode_of(s) == PSERDE_SAVE; }
bool pserde_loading(const pserde_t *s) { return mode_of(s) == PSERDE_LOAD; }
bool pserde_releasing(const pserde_t *s) {
    return mode_of(s) == PSERDE_RELEASE;
}

static const struct ctx *load_ctx(const pserde_t *s) {
    if (mode_of(s) != PSERDE_LOAD || s->impl->stop)
        return NULL;
    return s->impl->ctx;
}

bool pserde_end(const pserde_t *s) {
    const struct ctx *c = load_ctx(s);
    return c && c->kind == CTX_OBJECT && c->end;
}

const pstring_t *pserde_key(const pserde_t *s) {
    const struct ctx *c = load_ctx(s);
    return c && c->kind == CTX_OBJECT && c->pending ? c->key : NULL;
}

int pserde_type(const pserde_t *s) {
    const struct ctx *c = load_ctx(s);
    return c && c->pending ? tok_type(s->impl) : -1;
}

bool pserde_seen(const pserde_t *s, const char *name) {
    if (!s || !name || mode_of(s) != PSERDE_LOAD)
        return true;

    const struct ctx *c = s->impl->ctx;

    if (!c || c->kind != CTX_OBJECT)
        return true;

    return c->seen && pstrobj_dict_gets(c->seen, name, strlen(name));
}

bool pserde_require(pserde_t *s, const char *name) {
    if (pserde_seen(s, name))
        return true;

    fail(s, PSTRING_EINVAL, "missing key \"%s\"", name);
    return false;
}

/* ==================================================================
   scalars
   ================================================================== */

enum { INT_PLAIN, INT_RANGE };

/* The pending number, or NULL after reporting anything else. */
static const pstrobj_t *load_integer(pserde_t *s) {
    const pstrobj_t *o = load_scalar(s, "an integer");

    if (o && o->type != PSTROBJ_LONG && o->type != PSTROBJ_ULONG
        && o->type != PSTROBJ_DOUBLE) {
        mismatch(s, "an integer");
        return NULL;
    }

    return o;
}

/* An integer kept as int64_t. Returns whether the field took the value,
   and sets `*set` when `*v` was loaded. */
static bool field_integer(
    pserde_t *s,
    const char *name,
    int64_t min,
    int64_t max,
    int kind,
    int64_t *v,
    bool *set
) {
    struct seg g;
    int status = 0;

    *set = false;

    if (save_begin(s, name, &g)) {
        pstrobj_t o;
        scalar_init(&o, PSTROBJ_LONG);
        o.as.long_ = *v;
        w_scalar(s, &o);
        pop(s, &g);
        return false;
    }

    if (!matches(s, name))
        return false;

    take(s);

    const pstrobj_t *o = load_integer(s);

    if (!o)
        return true;

    int64_t x = pstrobj_expect_int64(o, &status);

    if (status == PSTRING_EINVAL)
        fail(s, PSTRING_EINVAL, "expected an integer, got %g", o->as.double_);
    else if (status || x < min || x > max) {
        if (kind == INT_RANGE)
            fail(
                s,
                PSTRING_EINVAL,
                "expected an integer in %lld..%lld",
                (long long)min,
                (long long)max
            );
        else
            fail(s, PSTRING_EINVAL, "integer out of range");
    } else {
        *v = x;
        *set = true;
    }

    return true;
}

#define INT_FIELD(NAME, TYPE, MIN, MAX)                                     \
    bool pserde_##NAME(pserde_t *s, const char *name, TYPE *value) {        \
        if (!value)                                                         \
            return bad_arg(s, "invalid argument");                          \
                                                                            \
        int64_t v = (int64_t)*value;                                        \
        bool set;                                                           \
        bool taken = field_integer(s, name, MIN, MAX, INT_PLAIN, &v, &set); \
                                                                            \
        if (set)                                                            \
            *value = (TYPE)v;                                               \
        return taken;                                                       \
    }

INT_FIELD(int, int, INT_MIN, INT_MAX)
INT_FIELD(long, long, LONG_MIN, LONG_MAX)
INT_FIELD(int64, int64_t, INT64_MIN, INT64_MAX)
INT_FIELD(int8, int8_t, INT8_MIN, INT8_MAX)
INT_FIELD(int16, int16_t, INT16_MIN, INT16_MAX)
INT_FIELD(int32, int32_t, INT32_MIN, INT32_MAX)

#undef INT_FIELD

bool pserde_int_range(
    pserde_t *s, const char *name, int min, int max, int *value
) {
    if (!value)
        return bad_arg(s, "invalid argument");

    int64_t v = *value;
    bool set;
    bool taken = field_integer(s, name, min, max, INT_RANGE, &v, &set);

    if (set)
        *value = (int)v;
    return taken;
}

bool pserde_int64_range(
    pserde_t *s, const char *name, int64_t min, int64_t max, int64_t *value
) {
    if (!value)
        return bad_arg(s, "invalid argument");

    bool set;
    return field_integer(s, name, min, max, INT_RANGE, value, &set);
}

static bool field_unsigned(
    pserde_t *s, const char *name, uint64_t max, uint64_t *value, bool *set
) {
    struct seg g;
    int status = 0;

    *set = false;

    if (save_begin(s, name, &g)) {
        pstrobj_t o;

        if (*value > (uint64_t)INT64_MAX) {
            scalar_init(&o, PSTROBJ_ULONG);
            o.as.ulong_ = *value;
        } else {
            scalar_init(&o, PSTROBJ_LONG);
            o.as.long_ = (int64_t)*value;
        }

        w_scalar(s, &o);
        pop(s, &g);
        return false;
    }

    if (!matches(s, name))
        return false;

    take(s);

    const pstrobj_t *o = load_integer(s);

    if (!o)
        return true;

    uint64_t x = pstrobj_expect_uint64(o, &status);

    if (status == PSTRING_EINVAL)
        fail(s, PSTRING_EINVAL, "expected an integer, got %g", o->as.double_);
    else if (
        (o->type == PSTROBJ_LONG && o->as.long_ < 0)
        || (o->type == PSTROBJ_DOUBLE && o->as.double_ < 0)
    )
        fail(s, PSTRING_EINVAL, "expected a non-negative integer");
    else if (status || x > max)
        fail(s, PSTRING_EINVAL, "integer out of range");
    else {
        *value = x;
        *set = true;
    }

    return true;
}

#define UINT_FIELD(NAME, TYPE, MAX)                                  \
    bool pserde_##NAME(pserde_t *s, const char *name, TYPE *value) { \
        if (!value)                                                  \
            return bad_arg(s, "invalid argument");                   \
                                                                     \
        uint64_t v = *value;                                         \
        bool set;                                                    \
        bool taken = field_unsigned(s, name, MAX, &v, &set);         \
                                                                     \
        if (set)                                                     \
            *value = (TYPE)v;                                        \
        return taken;                                                \
    }

UINT_FIELD(size, size_t, SIZE_MAX)
UINT_FIELD(uint8, uint8_t, UINT8_MAX)
UINT_FIELD(uint16, uint16_t, UINT16_MAX)
UINT_FIELD(uint32, uint32_t, UINT32_MAX)
UINT_FIELD(uint64, uint64_t, UINT64_MAX)

#undef UINT_FIELD

bool pserde_bool(pserde_t *s, const char *name, bool *value) {
    struct seg g;

    if (!value)
        return bad_arg(s, "invalid argument");

    if (save_begin(s, name, &g)) {
        pstrobj_t o;
        scalar_init(&o, PSTROBJ_BOOL);
        o.as.bool_ = *value ? 1 : 0;
        w_scalar(s, &o);
        pop(s, &g);
        return false;
    }

    if (!matches(s, name))
        return false;

    take(s);

    const pstrobj_t *o = load_scalar(s, "a boolean");

    if (o && o->type == PSTROBJ_BOOL)
        *value = o->as.bool_ != 0;
    else if (o)
        mismatch(s, "a boolean");

    return true;
}

/* A double; `isFloat` checks the range of float and writes the shortest
   text that reads back as the same float. */
static bool field_number(
    pserde_t *s, const char *name, double *v, bool isFloat, bool *set
) {
    struct seg g;

    *set = false;

    if (save_begin(s, name, &g)) {
        pstrobj_t o;
        scalar_init(&o, PSTROBJ_DOUBLE);
        o.as.double_ = *v;
        w_scalar(s, &o);
        pop(s, &g);
        return false;
    }

    if (!matches(s, name))
        return false;

    take(s);

    const pstrobj_t *o = load_scalar(s, "a number");
    double d;

    if (!o)
        return true;

    if (o->type == PSTROBJ_LONG)
        d = (double)o->as.long_;
    else if (o->type == PSTROBJ_ULONG)
        d = (double)o->as.ulong_;
    else if (o->type == PSTROBJ_DOUBLE)
        d = o->as.double_;
    else {
        mismatch(s, "a number");
        return true;
    }

    if (isFloat && isfinite(d) && fabs(d) > FLT_MAX) {
        fail(s, PSTRING_EINVAL, "number out of range for float");
        return true;
    }

    *v = d;
    *set = true;
    return true;
}

/* The double nearest to the shortest decimal text of `f`. */
static double float_text(float f) {
    char buf[32];

    if (!isfinite(f))
        return (double)f;

    for (int precision = 6; precision <= 9; precision++) {
        snprintf(buf, sizeof(buf), "%.*g", precision, (double)f);
        double d = strtod(buf, NULL);

        if ((float)d == f)
            return d;
    }

    return (double)f;
}

bool pserde_float(pserde_t *s, const char *name, float *value) {
    if (!value)
        return bad_arg(s, "invalid argument");

    double v = pserde_saving(s) ? float_text(*value) : (double)*value;
    bool set;
    bool taken = field_number(s, name, &v, true, &set);

    if (set)
        *value = (float)v;
    return taken;
}

bool pserde_double(pserde_t *s, const char *name, double *value) {
    if (!value)
        return bad_arg(s, "invalid argument");

    bool set;
    return field_number(s, name, value, false, &set);
}

/* ==================================================================
   strings and names
   ================================================================== */

bool pserde_pstring(pserde_t *s, const char *name, pstring_t *value) {
    struct seg g;
    pstring_t text;
    char buf[PSTROBJ_TOML_DATETIME_MAX + 1];

    if (!value)
        return bad_arg(s, "invalid argument");

    if (save_begin(s, name, &g)) {
        pstrobj_t o;
        scalar_init(&o, PSTROBJ_STRING);
        o.as.string = value;
        w_scalar(s, &o);
        pop(s, &g);
        return false;
    }

    if (release_begin(s, name, &g)) {
        if (pstrowned(value)) {
            pstrfree(value);
            memset(value, 0, sizeof(*value));
        }
        pop(s, &g);
        return false;
    }

    if (!matches(s, name))
        return false;

    take(s);

    if (!load_text(s, &text, buf, sizeof(buf)))
        return true;

    /* An owned string is reused, unless an allocator was chosen for the run
       and the string isn't already from it (an inline string has none, and
       would grow with the standard one). */
    bool reuse = pstrowned(value)
        && (!s->allocator || pstrallocator(value) == s->allocator);
    int rc;

    if (reuse) {
        pstrclear(value);
        rc = pstrlen(&text) > 0 ? pstrcat(value, &text) : PSTRING_OK;
    } else {
        pstring_t copy = { 0 };

        if (!(rc = pstrdup(&copy, &text, s->allocator))) {
            pstrfree(value); /* does nothing for a slice */
            *value = copy;
        }
    }

    if (rc)
        stop_with(s, PSTRING_ENOMEM, "out of memory");

    return true;
}

bool pserde_buffer(pserde_t *s, const char *name, char *buffer, size_t size) {
    struct seg g;
    pstring_t text;
    char buf[PSTROBJ_TOML_DATETIME_MAX + 1];

    if (!buffer || size == 0)
        return bad_arg(s, "invalid argument");

    if (save_begin(s, name, &g)) {
        size_t len = 0;
        pstring_t str;
        pstrobj_t o;

        while (len < size && buffer[len])
            len++;

        pstrwrapb(&str, buffer, len, len);
        scalar_init(&o, PSTROBJ_STRING);
        o.as.string = &str;
        w_scalar(s, &o);
        pop(s, &g);
        return false;
    }

    if (!matches(s, name))
        return false;

    take(s);

    if (!load_text(s, &text, buf, sizeof(buf)))
        return true;

    if (pstrlen(&text) >= size) {
        fail(s, PSTRING_EINVAL, "string longer than %zu bytes", size - 1);
        return true;
    }

    memcpy(buffer, pstrbuf(&text), pstrlen(&text));
    buffer[pstrlen(&text)] = '\0';
    return true;
}

/* Reports that `text` isn't one of the names in `values`. */
static void unknown_name(
    pserde_t *s, const pstring_t *text, const pstrenum_t *values
) {
    char list[192];
    size_t used = 0;

    list[0] = '\0';

    for (const pstrenum_t *e = values; e->name && used < sizeof(list); e++) {
        int n = snprintf(
            list + used,
            sizeof(list) - used,
            "%s\"%s\"",
            e == values ? "" : ", ",
            e->name
        );
        if (n < 0)
            break;
        used += (size_t)n;
    }

    if (used >= sizeof(list))
        memcpy(list + sizeof(list) - 4, "...", 4);

    fail(
        s,
        PSTRING_EINVAL,
        "unknown name \"%.*s\", expected one of %s",
        (int)(pstrlen(text) > 64 ? 64 : pstrlen(text)),
        pstrbuf(text),
        list
    );
}

static void write_name(pserde_t *s, const char *name) {
    pstring_t str;
    pstrobj_t o;

    wrap_name(&str, name);
    scalar_init(&o, PSTROBJ_STRING);
    o.as.string = &str;
    w_scalar(s, &o);
}

bool pserde_enum(
    pserde_t *s, const char *name, const pstrenum_t *values, int *value
) {
    struct seg g;
    pstring_t text;
    char buf[PSTROBJ_TOML_DATETIME_MAX + 1];

    if (!values || !value)
        return bad_arg(s, "invalid argument");

    if (save_begin(s, name, &g)) {
        const pstrenum_t *e = values;

        while (e->name && e->value != *value)
            e++;

        if (e->name)
            write_name(s, e->name);
        else
            stop_with(s, PSTRING_EINVAL, "the value has no name");

        pop(s, &g);
        return false;
    }

    if (!matches(s, name))
        return false;

    take(s);

    if (!load_text(s, &text, buf, sizeof(buf)))
        return true;

    for (const pstrenum_t *e = values; e->name; e++) {
        if (pstrequalb(&text, e->name, strlen(e->name))) {
            *value = e->value;
            return true;
        }
    }

    unknown_name(s, &text, values);
    return true;
}

struct flags_state {
    const pstrenum_t *values;
    int result;
};

static int flags_item(pserde_t *s, size_t index, void *user) {
    struct flags_state *st = user;
    int bit = 0;

    (void)index;

    if (pserde_enum(s, NULL, st->values, &bit))
        st->result |= bit;
    return 0;
}

bool pserde_flags(
    pserde_t *s, const char *name, const pstrenum_t *values, int *value
) {
    struct seg g;

    if (!values || !value)
        return bad_arg(s, "invalid argument");

    if (save_begin(s, name, &g)) {
        unsigned rest = (unsigned)*value;
        size_t index = 0;

        if (deeper(s)) {
            if (!w_begin(s, PSTROBJ_LIST))
                rest = 0;

            for (const pstrenum_t *e = values; e->name && !s->impl->stop; e++) {
                unsigned bits = (unsigned)e->value;
                struct seg item;

                if (bits == 0 || (rest & bits) != bits)
                    continue;

                push_index(s, &item, index++);
                write_name(s, e->name);
                pop(s, &item);
                rest &= ~bits;
            }

            if (rest)
                stop_with(s, PSTRING_EINVAL, "some bits have no name");

            w_end(s, PSTROBJ_LIST);
            s->impl->depth--;
        }

        pop(s, &g);
        return false;
    }

    if (!matches(s, name))
        return false;

    take(s);

    struct flags_state st = { values, 0 };
    size_t errors = s->impl->errors;

    load_items(s, flags_item, &st);

    if (errors == s->impl->errors)
        *value = st.result;
    return true;
}

/* ==================================================================
   objects, values and lists
   ================================================================== */

bool pserde_object(pserde_t *s, const char *name, pserde_fn fn, void *value) {
    struct seg g;

    if (!fn)
        return bad_arg(s, "invalid argument");

    if (save_begin(s, name, &g)) {
        if (deeper(s)) {
            if (w_begin(s, PSTROBJ_DICT)) {
                run_object(s, fn, value);
                w_end(s, PSTROBJ_DICT);
            }
            s->impl->depth--;
        }
        pop(s, &g);
        return false;
    }

    if (release_begin(s, name, &g)) {
        run_object(s, fn, value);
        pop(s, &g);
        return false;
    }

    if (!matches(s, name))
        return false;

    take(s);
    load_object(s, fn, value);
    return true;
}

bool pserde_value(pserde_t *s, const char *name, pserde_fn fn, void *value) {
    struct call call = { .fn = fn, .value = value };
    struct seg g;

    if (!fn)
        return bad_arg(s, "invalid argument");

    if (save_begin(s, name, &g) || release_begin(s, name, &g)) {
        run_value(s, &call);
        pop(s, &g);
        return false;
    }

    if (!matches(s, name))
        return false;

    take(s);
    run_value(s, &call);
    return true;
}

struct list_state {
    size_t *count;
    pserde_item_fn fn;
    void *user;
};

static int list_item(pserde_t *s, size_t index, void *user) {
    struct list_state *st = user;
    int rc = st->fn(s, index, st->user);

    *st->count = index + 1;
    return rc;
}

bool pserde_list(
    pserde_t *s, const char *name, size_t *count, pserde_item_fn fn, void *user
) {
    struct seg g;

    if (!count || !fn)
        return bad_arg(s, "invalid argument");

    if (save_begin(s, name, &g)) {
        each_item(s, *count, fn, user);
        pop(s, &g);
        return false;
    }

    if (release_begin(s, name, &g)) {
        each_item(s, *count, fn, user);
        *count = 0;
        pop(s, &g);
        return false;
    }

    if (!matches(s, name))
        return false;

    take(s);

    if (!pending_list(s))
        return true;

    struct list_state st = { count, fn, user };

    *count = 0;
    load_items(s, list_item, &st);
    return true;
}

struct array_state {
    char **items;
    size_t *count;
    size_t capacity; /* allocated elements, or the size of a fixed array */
    size_t size;
    pserde_fn fn;
    bool fixed;
};

static int array_item(pserde_t *s, size_t index, void *user) {
    struct array_state *st = user;

    if (index >= st->capacity && st->fixed) {
        take(s);
        if (index == st->capacity)
            fail(s, PSTRING_EINVAL, "more than %zu items", st->capacity);
        skip_value(s);
        return 0;
    }

    if (index >= st->capacity) {
        size_t cap = st->capacity ? st->capacity * 2 : 4;
        char *items;

        if (cap > SIZE_MAX / st->size
            || !(
                items = reallocate(
                    s->allocator ? s->allocator : &standard_allocator,
                    *st->items,
                    st->capacity * st->size,
                    cap * st->size
                )
            )) {
            stop_with(s, PSTRING_ENOMEM, "out of memory");
            return 0;
        }

        *st->items = items;
        st->capacity = cap;
    }

    char *item = *st->items + index * st->size;

    memset(item, 0, st->size);
    *st->count = index + 1;
    return st->fn(s, item);
}

/* Runs the item callback on item `index` of the array. */
static int array_each(pserde_t *s, size_t index, void *user) {
    struct array_state *st = user;
    return st->fn(s, *st->items + index * st->size);
}

/* Releases the items of an array inside a load, before replacing them. */
static void release_items(pserde_t *s, struct array_state *st) {
    struct pserde__impl *I = s->impl;
    struct ctx *prev = I->ctx;

    I->mode = PSERDE_RELEASE;
    each_item(s, *st->count, array_each, st);
    I->mode = PSERDE_LOAD;
    I->ctx = prev;
}

/* Frees a growable array of `capacity` elements, or shrinks it to
   `*count`, so that it always holds exactly `*count` elements. */
static void array_fit(pserde_t *s, struct array_state *st) {
    allocator_t *alloc = s->allocator ? s->allocator : &standard_allocator;
    size_t used = *st->count * st->size;
    size_t cap = st->capacity * st->size;

    if (*st->count == 0) {
        if (*st->items)
            deallocate(alloc, *st->items, cap);
        *st->items = NULL;
    } else if (used != cap) {
        char *items = reallocate(alloc, *st->items, cap, used);

        if (!items) {
            /* Can't keep the size exact: give up the items. */
            release_items(s, st);
            deallocate(alloc, *st->items, cap);
            *st->items = NULL;
            *st->count = 0;
            stop_with(s, PSTRING_ENOMEM, "out of memory");
            return;
        }

        *st->items = items;
    }

    st->capacity = *st->count;
}

static bool field_array(pserde_t *s, const char *name, struct array_state *st) {
    struct seg g;

    if (save_begin(s, name, &g)) {
        each_item(s, *st->count, array_each, st);
        pop(s, &g);
        return false;
    }

    if (release_begin(s, name, &g)) {
        each_item(s, *st->count, array_each, st);
        *st->count = 0;
        if (!st->fixed)
            array_fit(s, st);
        pop(s, &g);
        return false;
    }

    if (!matches(s, name))
        return false;

    take(s);

    if (!pending_list(s))
        return true;

    release_items(s, st);

    if (!st->fixed)
        st->capacity = *st->count;
    *st->count = 0;

    load_items(s, array_item, st);

    if (!st->fixed)
        array_fit(s, st);

    return true;
}

bool pserde_array(
    pserde_t *s,
    const char *name,
    void **items,
    size_t *count,
    size_t size,
    pserde_fn fn
) {
    if (!items || !count || size == 0 || !fn)
        return bad_arg(s, "invalid argument");

    struct array_state st = {
        (char **)items, count, *count, size, fn, false,
    };

    return field_array(s, name, &st);
}

bool pserde_fixed(
    pserde_t *s,
    const char *name,
    void *items,
    size_t *count,
    size_t capacity,
    size_t size,
    pserde_fn fn
) {
    char *base = items;

    if (!items || !count || size == 0 || !fn || *count > capacity)
        return bad_arg(s, "invalid argument");

    struct array_state st = { &base, count, capacity, size, fn, true };
    return field_array(s, name, &st);
}

int pserde_item_bool(pserde_t *s, void *item) {
    pserde_bool(s, NULL, item);
    return 0;
}

int pserde_item_int(pserde_t *s, void *item) {
    pserde_int(s, NULL, item);
    return 0;
}

int pserde_item_int64(pserde_t *s, void *item) {
    pserde_int64(s, NULL, item);
    return 0;
}

int pserde_item_double(pserde_t *s, void *item) {
    pserde_double(s, NULL, item);
    return 0;
}

int pserde_item_pstring(pserde_t *s, void *item) {
    pserde_pstring(s, NULL, item);
    return 0;
}

/* ==================================================================
   dynamic parts
   ================================================================== */

/* Loading: replaces the value of `node` with the pending value. */
static int load_tree_into(pserde_t *s, pstrobj_t *node) {
    struct builder b;

    builder_init(&b, node, s->allocator, s->max_depth - s->impl->depth);
    int rc = read_into(s, &b);
    builder_free(&b);
    return rc;
}

bool pserde_any(pserde_t *s, const char *name, pstrobj_t **value) {
    struct seg g;

    if (!value)
        return bad_arg(s, "invalid argument");

    if (save_begin(s, name, &g)) {
        pstrobj_t o;

        if (*value) {
            write_tree(s, *value);
        } else {
            scalar_init(&o, PSTROBJ_NULL);
            w_scalar(s, &o);
        }
        pop(s, &g);
        return false;
    }

    if (release_begin(s, name, &g)) {
        pstrobj_free(*value);
        *value = NULL;
        pop(s, &g);
        return false;
    }

    if (!matches(s, name))
        return false;

    take(s);

    pstrobj_t *tree = pstrobj__new(s->allocator);

    if (!tree) {
        stop_with(s, PSTRING_ENOMEM, "out of memory");
        return true;
    }

    if (load_tree_into(s, tree)) {
        pstrobj_free(tree);
        return true;
    }

    pstrobj_free(*value);
    *value = tree;
    return true;
}

bool pserde_rest(pserde_t *s, pstrobj_t **rest) {
    struct pserde__impl *I = s ? s->impl : NULL;

    if (!rest)
        return bad_arg(s, "invalid argument");
    if (!I || I->stop || !I->ctx)
        return false;
    if (I->ctx->kind != CTX_OBJECT)
        return bad_arg(s, "pserde_rest is only for objects");

    if (I->mode == PSERDE_SAVE) {
        if (!*rest)
            return false;
        if ((*rest)->type != PSTROBJ_DICT) {
            stop_with(s, PSTRING_EINVAL, "the rest is not a dict");
            return false;
        }

        for (const pstrobj_t *c = (*rest)->child; c && !I->stop; c = c->next) {
            struct seg g;

            push(s, &g, pstrbuf(c->key), pstrlen(c->key));
            if (w_key(s, c->key))
                write_tree(s, c);
            pop(s, &g);
        }
        return false;
    }

    if (I->mode == PSERDE_RELEASE) {
        pstrobj_free(*rest);
        *rest = NULL;
        return false;
    }

    if (!I->ctx->pending || I->ctx->end)
        return false;

    take(s);

    if (!*rest) {
        if (!(*rest = pstrobj__new(s->allocator)) || pstrobj_set_dict(*rest)) {
            stop_with(s, PSTRING_ENOMEM, "out of memory");
            return true;
        }
    }

    pstrobj_t *item = pstrobj_dict_put(*rest, I->ctx->key);

    if (!item)
        stop_with(s, PSTRING_ENOMEM, "out of memory");
    else
        load_tree_into(s, item);

    return true;
}

bool pserde_skip(pserde_t *s, const char *name) {
    if (!matches(s, name))
        return false;

    take(s);
    skip_value(s);
    return true;
}

bool pserde_null(pserde_t *s, const char *name) {
    struct seg g;

    if (save_begin(s, name, &g)) {
        pstrobj_t o;
        scalar_init(&o, PSTROBJ_NULL);
        w_scalar(s, &o);
        pop(s, &g);
        return false;
    }

    if (!matches(s, name) || !tok_null(s->impl))
        return false;

    take(s);
    return true;
}
