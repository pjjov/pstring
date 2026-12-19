/*  pstring - fully-featured string library for C

    Copyright 2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include <cpolyfill/assert.h>
#include <cpolyfill/exception.h>
#include <cpolyfill/io.h>
#include <cpolyfill/test.h>

#include <pstring/object.h>
#include <pstring/pstring.h>
#include <pstring/serde.h>

#include <allocator.h>
#include <allocator_std.h>

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* ==================================================================
   types under test
   ================================================================== */

static const pstrenum_t modes[] = { { "http", 0 }, { "https", 1 }, { 0 } };

static const pstrenum_t perms[] = {
    { "read", 1 },
    { "write", 2 },
    { "exec", 4 },
    { 0 },
};

struct server {
    pstring_t host;
    int port;
    int mode;
};

struct config {
    struct server server;
    int *ports;
    size_t nports;
    int perms;
    bool debug;
    double ratio;
    pstrobj_t *extra;
};

static int server_fields(pserde_t *s, void *user) {
    struct server *v = user;

    if (pserde_end(s)) {
        pserde_require(s, "host");
        return 0;
    }

    return pserde_pstring(s, "host", &v->host)
        || pserde_int_range(s, "port", 1, 65535, &v->port)
        || pserde_enum(s, "mode", modes, &v->mode);
}

static int config_fields(pserde_t *s, void *user) {
    struct config *c = user;

    return pserde_object(s, "server", server_fields, &c->server)
        || pserde_array(
               s,
               "ports",
               (void **)&c->ports,
               &c->nports,
               sizeof(int),
               pserde_item_int
        )
        || pserde_flags(s, "perms", perms, &c->perms)
        || pserde_bool(s, "debug", &c->debug)
        || pserde_double(s, "ratio", &c->ratio) || pserde_skip(s, "legacy");
}

static int open_fields(pserde_t *s, void *user) {
    struct config *c = user;
    return config_fields(s, c) || pserde_rest(s, &c->extra);
}

static void config_defaults(struct config *c) {
    memset(c, 0, sizeof(*c));
    c->server.host = PSTRWRAP("localhost");
    c->server.port = 80;
    c->ratio = 0.5;
}

/* ==================================================================
   helpers
   ================================================================== */

struct errors {
    int count;
    char paths[8][64];
};

static void collect(
    pserde_t *s, int code, const char *path, const char *msg, void *user
) {
    struct errors *e = user;
    (void)s;
    (void)code;
    (void)msg;

    if (e->count < 8)
        snprintf(e->paths[e->count], sizeof(e->paths[0]), "%s", path);
    e->count++;
}

/* Runs `fn` on `text` in `mode` LOAD with the options given. */
static int load_text(
    const char *format,
    const char *text,
    pserde_fn fn,
    void *value,
    bool allowUnknown,
    struct errors *errors,
    pstring_t *message
) {
    pf_stream_t stream;
    pserde_t s;

    PF_ASSERT_ALWAYS_EQ(
        pf_stream_memory(&stream, (void *)text, strlen(text), false, NULL), 0
    );
    int rc = pserde_init(&s, format, PSERDE_LOAD, &stream);

    if (rc) {
        pf_stream_close(&stream);
        return rc;
    }

    s.allow_unknown = allowUnknown;
    if (errors)
        pserde_set_error_fn(&s, collect, errors);

    rc = pserde_run(&s, fn, value);

    if (message)
        pstrcpy(message, &s.message);

    pserde_free(&s);
    pf_stream_close(&stream);
    return rc;
}

static int load(const char *format, const char *text, pserde_fn fn, void *v) {
    return load_text(format, text, fn, v, false, NULL, NULL);
}

static int save(const char *format, pserde_fn fn, void *value, pstring_t *out) {
    pf_stream_t stream;

    pstrclear(out);
    PF_ASSERT_ALWAYS_EQ(pf_stream_pstring(&stream, out), 0);
    int rc = pserde_save(format, &stream, fn, value);
    pf_stream_close(&stream);
    return rc;
}

static void saves_as(pserde_fn fn, void *value, const char *expected) {
    pstring_t out = { 0 };

    PF_ASSERT_ALWAYS_EQ(save("json", fn, value, &out), 0);
    if (!pstrequals(&out, expected, 0))
        fprintf(
            stderr, "got:      %s\nexpected: %s\n", pstrbuf(&out), expected
        );
    PF_ASSERT_ALWAYS(pstrequals(&out, expected, 0));
    pstrfree(&out);
}

/* ==================================================================
   tests
   ================================================================== */

int test_serde_save(int seed, int rep) {
    struct config c;
    int ports[] = { 80, 443 };

    config_defaults(&c);
    saves_as(
        config_fields,
        &c,
        "{\"server\":{\"host\":\"localhost\",\"port\":80,\"mode\":\"http\"},"
        "\"ports\":[],\"perms\":[],\"debug\":false,\"ratio\":0.5}"
    );

    c.ports = ports;
    c.nports = 2;
    c.perms = 5;
    c.server.mode = 1;
    c.debug = true;
    saves_as(
        config_fields,
        &c,
        "{\"server\":{\"host\":\"localhost\",\"port\":80,\"mode\":\"https\"},"
        "\"ports\":[80,443],\"perms\":[\"read\",\"exec\"],\"debug\":true,"
        "\"ratio\":0.5}"
    );

    /* pretty printing */
    pstring_t out = { 0 };
    pf_stream_t stream;
    pserde_t s;

    pf_stream_pstring(&stream, &out);
    PF_ASSERT_ALWAYS_EQ(pserde_init(&s, "json", PSERDE_SAVE, &stream), 0);
    s.indent = 2;
    PF_ASSERT_ALWAYS_EQ(pserde_run(&s, server_fields, &c.server), 0);
    pserde_free(&s);
    pf_stream_close(&stream);
    PF_ASSERT_ALWAYS(pstrequals(
        &out,
        "{\n  \"host\": \"localhost\",\n  \"port\": 80,\n  \"mode\": "
        "\"https\"\n}",
        0
    ));

    pstrfree(&out);
    return 0;
}

int test_serde_load(int seed, int rep) {
    struct config c;

    config_defaults(&c);
    PF_ASSERT_ALWAYS_EQ(
        load(
            "json",
            "{\"server\":{\"host\":\"example.org\",\"mode\":\"https\"},"
            "\"ports\":[1,2,3],\"perms\":[\"write\",\"read\"],"
            "\"legacy\":{\"a\":[1,{}]},\"ratio\":2}",
            config_fields,
            &c
        ),
        0
    );

    PF_ASSERT_ALWAYS(pstrequals(&c.server.host, "example.org", 0));
    PF_ASSERT_ALWAYS(pstrowned(&c.server.host));
    PF_ASSERT_ALWAYS_EQ(c.server.port, 80); /* kept the default */
    PF_ASSERT_ALWAYS_EQ(c.server.mode, 1);
    PF_ASSERT_ALWAYS_EQ(c.nports, 3);
    PF_ASSERT_ALWAYS(c.ports[0] == 1 && c.ports[1] == 2 && c.ports[2] == 3);
    PF_ASSERT_ALWAYS_EQ(c.perms, 3);
    PF_ASSERT_ALWAYS(c.ratio == 2.0);

    /* a second load replaces the list and reuses the owned string */
    PF_ASSERT_ALWAYS_EQ(
        load(
            "json",
            "{\"server\":{\"host\":\"b\"},\"ports\":[9]}",
            config_fields,
            &c
        ),
        0
    );
    PF_ASSERT_ALWAYS(pstrequals(&c.server.host, "b", 0));
    PF_ASSERT_ALWAYS(c.nports == 1 && c.ports[0] == 9);

    /* round trip */
    pstring_t first = { 0 }, second = { 0 };
    struct config d;

    config_defaults(&d);
    PF_ASSERT_ALWAYS_EQ(save("json", config_fields, &c, &first), 0);
    PF_ASSERT_ALWAYS_EQ(load("json", pstrbuf(&first), config_fields, &d), 0);
    PF_ASSERT_ALWAYS_EQ(save("json", config_fields, &d, &second), 0);
    PF_ASSERT_ALWAYS(pstrequal(&first, &second));

    PF_ASSERT_ALWAYS_EQ(pserde_release(config_fields, &c, NULL), 0);
    PF_ASSERT_ALWAYS(c.ports == NULL && c.nports == 0);
    PF_ASSERT_ALWAYS_EQ(pstrlen(&c.server.host), 0);
    pserde_release(config_fields, &d, NULL);

    pstrfree(&first);
    pstrfree(&second);
    return 0;
}

int test_serde_errors(int seed, int rep) {
    struct errors e = { 0 };
    pstring_t msg = { 0 };
    struct config c;

    /* every mistake is reported, the first one is kept */
    config_defaults(&c);
    PF_ASSERT_ALWAYS_EQ(
        load_text(
            "json",
            "{\"server\":{\"port\":70000,\"mode\":\"ftp\",\"hots\":1},"
            "\"ports\":[1,\"x\",2.5],\"debug\":1,\"a/b~\":0}",
            config_fields,
            &c,
            false,
            &e,
            &msg
        ),
        PSTRING_EINVAL
    );

    PF_ASSERT_ALWAYS_EQ(e.count, 8);
    PF_ASSERT_ALWAYS(0 == strcmp(e.paths[0], "/server/port"));
    PF_ASSERT_ALWAYS(0 == strcmp(e.paths[1], "/server/mode"));
    PF_ASSERT_ALWAYS(0 == strcmp(e.paths[2], "/server/hots"));
    PF_ASSERT_ALWAYS(0 == strcmp(e.paths[3], "/server")); /* missing host */
    PF_ASSERT_ALWAYS(0 == strcmp(e.paths[4], "/ports/1"));
    PF_ASSERT_ALWAYS(0 == strcmp(e.paths[5], "/ports/2"));
    PF_ASSERT_ALWAYS(0 == strcmp(e.paths[6], "/debug"));
    PF_ASSERT_ALWAYS(0 == strcmp(e.paths[7], "/a~1b~0"));
    PF_ASSERT_ALWAYS(
        pstrequals(&msg, "/server/port: expected an integer in 1..65535", 0)
    );
    PF_ASSERT_ALWAYS(0 == strcmp(pserde_last_error(), pstrbuf(&msg)));
    PF_ASSERT_ALWAYS_EQ(c.server.port, 80);
    pserde_release(config_fields, &c, NULL);

    /* unknown keys can be allowed */
    config_defaults(&c);
    PF_ASSERT_ALWAYS_EQ(
        load_text(
            "json",
            "{\"server\":{\"host\":\"h\",\"x\":[1]},\"y\":{}}",
            config_fields,
            &c,
            true,
            NULL,
            NULL
        ),
        0
    );
    pserde_release(config_fields, &c, NULL);

    /* syntax errors stop the run and give the line */
    config_defaults(&c);
    PF_ASSERT_ALWAYS_EQ(
        load_text(
            "json",
            "{\n\"server\":\n{\"host\":\"h\",}}",
            config_fields,
            &c,
            false,
            NULL,
            &msg
        ),
        PSTRING_EOBJECT
    );
    PF_ASSERT_ALWAYS(pstrequals(&msg, "/server: syntax error at line 3", 0));
    pserde_release(config_fields, &c, NULL);

    PF_ASSERT_ALWAYS_EQ(
        load("json", "{} []", config_fields, &c), PSTRING_EOBJECT
    );
    PF_ASSERT_ALWAYS_EQ(
        load("json", "{\"debug\":true,\"debug\":true}", config_fields, &c),
        PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS_EQ(load("json", "[]", config_fields, &c), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(load("json", "", config_fields, &c), PSTRING_EOBJECT);
    PF_ASSERT_ALWAYS_EQ(load("nope", "{}", config_fields, &c), PSTRING_ENOSYS);
    PF_ASSERT_ALWAYS(
        0 == strcmp(pserde_last_error(), "unknown format \"nope\"")
    );

    /* saving infinity fails */
    config_defaults(&c);
    c.ratio = 1.0 / 0.0;
    PF_ASSERT_ALWAYS_EQ(save("json", config_fields, &c, &msg), PSTRING_EDOM);
    PF_ASSERT_ALWAYS(
        0
        == strcmp(
            pserde_last_error(), "/ratio: the format can't represent the value"
        )
    );

    /* and so does a value without a name */
    config_defaults(&c);
    c.server.mode = 7;
    PF_ASSERT_ALWAYS_EQ(save("json", config_fields, &c, &msg), PSTRING_EINVAL);
    c.server.mode = 0;
    c.perms = 8;
    PF_ASSERT_ALWAYS_EQ(save("json", config_fields, &c, &msg), PSTRING_EINVAL);

    /* errors are thrown to a try block */
    volatile int caught = 0;

    static const char doc[] = "{\"debug\":2}";
    pf_stream_t stream;

    pf_stream_memory(&stream, (void *)doc, sizeof(doc) - 1, false, NULL);

    const char *expected = "/debug: expected a boolean, got an integer";

    /* clang-format off */
    PF_TRY(pf_exception_thread_stack(), PSTRING_EXCEPTION, 0) {
        pserde_load("json", &stream, config_fields, &c);
    } PF_CATCH(ex) {
        caught = ex->code == PSTRING_EINVAL && 0 == strcmp(ex->msg, expected);
    } PF_TRY_END;
    /* clang-format on */

    pf_stream_close(&stream);
    PF_ASSERT_ALWAYS(caught);

    pstrfree(&msg);
    return 0;
}

struct item {
    pstring_t name;
    int64_t size;
};

static int item_fields(pserde_t *s, void *user) {
    struct item *it = user;
    return pserde_pstring(s, "name", &it->name)
        || pserde_int64(s, "size", &it->size);
}

static int item_value(pserde_t *s, void *user) {
    return pserde_object(s, NULL, item_fields, user);
}

struct inventory {
    struct item *items;
    size_t count;
    int fixed[2];
    size_t nfixed;
};

static int inventory_fields(pserde_t *s, void *user) {
    struct inventory *v = user;

    return pserde_array(
               s,
               "items",
               (void **)&v->items,
               &v->count,
               sizeof(struct item),
               item_value
           )
        || pserde_fixed(
               s, "fixed", v->fixed, &v->nfixed, 2, sizeof(int), pserde_item_int
        );
}

int test_serde_arrays(int seed, int rep) {
    struct inventory v = { 0 };

    PF_ASSERT_ALWAYS_EQ(
        load(
            "json",
            "{\"items\":[{\"name\":\"a\",\"size\":1},{\"name\":\"bb\"},"
            "{\"name\":\"a long name that does not fit in a small string\"}],"
            "\"fixed\":[7,8]}",
            inventory_fields,
            &v
        ),
        0
    );

    PF_ASSERT_ALWAYS_EQ(v.count, 3);
    PF_ASSERT_ALWAYS(pstrequals(&v.items[1].name, "bb", 0));
    PF_ASSERT_ALWAYS_EQ(v.items[1].size, 0); /* items start zeroed */
    PF_ASSERT_ALWAYS(v.nfixed == 2 && v.fixed[0] == 7 && v.fixed[1] == 8);

    saves_as(
        inventory_fields,
        &v,
        "{\"items\":[{\"name\":\"a\",\"size\":1},{\"name\":\"bb\",\"size\":0},"
        "{\"name\":\"a long name that does not fit in a small string\","
        "\"size\":0}],\"fixed\":[7,8]}"
    );

    /* a failed load can be released */
    PF_ASSERT_ALWAYS_EQ(
        load(
            "json",
            "{\"items\":[{\"name\":\"one more long name to allocate\"},"
            "{\"name\":5}],\"fixed\":[1,2,3]}",
            inventory_fields,
            &v
        ),
        PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS_EQ(v.count, 2);
    PF_ASSERT_ALWAYS_EQ(v.nfixed, 2);

    /* a value that isn't a list leaves the array alone */
    PF_ASSERT_ALWAYS_EQ(
        load("json", "{\"items\":{},\"fixed\":5}", inventory_fields, &v),
        PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS(v.count == 2 && v.nfixed == 2 && v.fixed[0] == 1);

    PF_ASSERT_ALWAYS_EQ(pserde_release(inventory_fields, &v, NULL), 0);
    PF_ASSERT_ALWAYS(v.items == NULL && v.count == 0 && v.nfixed == 0);

    /* an empty list frees the array */
    PF_ASSERT_ALWAYS_EQ(
        load("json", "{\"items\":[{}]}", inventory_fields, &v), 0
    );
    PF_ASSERT_ALWAYS_EQ(
        load("json", "{\"items\":[]}", inventory_fields, &v), 0
    );
    PF_ASSERT_ALWAYS(v.items == NULL && v.count == 0);
    return 0;
}

/* A map of names to strings, with keys known only at load time. */
struct env {
    pstring_t names[4];
    pstring_t values[4];
    size_t count;
};

static pstring_t *env_add(struct env *e, const pstring_t *key) {
    if (e->count == 4)
        return NULL;
    pstrcpy(&e->names[e->count], key);
    return &e->values[e->count++];
}

static int env_fields(pserde_t *s, void *user) {
    struct env *e = user;

    if (!pserde_loading(s)) {
        for (size_t i = 0; i < e->count; i++)
            pserde_pstring(s, pstrbuf(&e->names[i]), &e->values[i]);
        return 0;
    }

    const pstring_t *key = pserde_key(s);
    return key && pserde_pstring(s, pstrbuf(key), env_add(e, key));
}

/* A point saved as a list [x, y]. */
struct point {
    int x, y;
};

static int point_coord(pserde_t *s, size_t index, void *user) {
    struct point *p = user;

    if (index > 1) {
        pserde_error(s, "a point has two coordinates");
        return pserde_skip(s, NULL);
    }
    return pserde_int(s, NULL, index == 0 ? &p->x : &p->y);
}

static int point_value(pserde_t *s, void *user) {
    size_t count = 2;
    pserde_list(s, NULL, &count, point_coord, user);
    return 0;
}

/* An optional int: null when absent. */
struct optional {
    bool has;
    int value;
    struct point at;
};

static int optional_fields(pserde_t *s, void *user) {
    struct optional *o = user;

    if (pserde_saving(s)) {
        if (o->has)
            pserde_int(s, "value", &o->value);
        else
            pserde_null(s, "value");
    } else if (pserde_null(s, "value")) {
        o->has = false;
        return 1;
    } else if (pserde_int(s, "value", &o->value)) {
        o->has = true;
        return 1;
    }

    return pserde_value(s, "at", point_value, &o->at);
}

int test_serde_custom(int seed, int rep) {
    struct env e = { 0 };

    PF_ASSERT_ALWAYS_EQ(
        load("json", "{\"PATH\":\"/bin\",\"HOME\":\"/root\"}", env_fields, &e),
        0
    );
    PF_ASSERT_ALWAYS_EQ(e.count, 2);
    PF_ASSERT_ALWAYS(pstrequals(&e.names[1], "HOME", 0));
    PF_ASSERT_ALWAYS(pstrequals(&e.values[1], "/root", 0));
    saves_as(env_fields, &e, "{\"PATH\":\"/bin\",\"HOME\":\"/root\"}");

    for (size_t i = 0; i < e.count; i++) {
        pstrfree(&e.names[i]);
        pstrfree(&e.values[i]);
    }

    struct optional o = { 0 };

    PF_ASSERT_ALWAYS_EQ(
        load("json", "{\"value\":null,\"at\":[3,4]}", optional_fields, &o), 0
    );
    PF_ASSERT_ALWAYS(!o.has && o.at.x == 3 && o.at.y == 4);
    saves_as(optional_fields, &o, "{\"value\":null,\"at\":[3,4]}");

    PF_ASSERT_ALWAYS_EQ(load("json", "{\"value\":5}", optional_fields, &o), 0);
    PF_ASSERT_ALWAYS(o.has && o.value == 5);
    saves_as(optional_fields, &o, "{\"value\":5,\"at\":[3,4]}");

    PF_ASSERT_ALWAYS_EQ(
        load("json", "{\"at\":[1,2,3]}", optional_fields, &o), PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS(
        0 == strcmp(pserde_last_error(), "/at/2: a point has two coordinates")
    );

    /* a root that is not an object */
    pf_stream_t stream;
    pstring_t out = { 0 };
    pserde_t s;
    struct point p = { 1, 2 };

    pf_stream_pstring(&stream, &out);
    PF_ASSERT_ALWAYS_EQ(pserde_init(&s, "json", PSERDE_SAVE, &stream), 0);
    PF_ASSERT_ALWAYS_EQ(pserde_run_value(&s, point_value, &p), 0);
    pserde_free(&s);
    pf_stream_close(&stream);
    PF_ASSERT_ALWAYS(pstrequals(&out, "[1,2]", 0));

    /* %J saves compact JSON; the failed load above kept [1,2] */
    pstrclear(&out);
    PF_ASSERT_ALWAYS_EQ(pstrfmt(&out, "o=%J;", optional_fields, &o), 0);
    PF_ASSERT_ALWAYS(pstrequals(&out, "o={\"value\":5,\"at\":[1,2]};", 0));

    pstrfree(&out);
    return 0;
}

int test_serde_dynamic(int seed, int rep) {
    struct config c;
    pstring_t out = { 0 };

    config_defaults(&c);
    PF_ASSERT_ALWAYS_EQ(
        load(
            "json",
            "{\"zeta\":[1,{\"q\":null}],\"debug\":true,\"alpha\":\"é\"}",
            open_fields,
            &c
        ),
        0
    );

    PF_ASSERT_ALWAYS_NOT_NULL(c.extra);
    PF_ASSERT_ALWAYS_EQ(pstrobj_count(c.extra), 2);
    PF_ASSERT_ALWAYS(c.debug);

    /* unknown keys survive, after the known ones; UTF-8 is kept as is */
    PF_ASSERT_ALWAYS_EQ(save("json", open_fields, &c, &out), 0);
    PF_ASSERT_ALWAYS(pstrequals(
        &out,
        "{\"server\":{\"host\":\"localhost\",\"port\":80,\"mode\":\"http\"},"
        "\"ports\":[],\"perms\":[],\"debug\":true,\"ratio\":0.5,"
        "\"zeta\":[1,{\"q\":null}],\"alpha\":\"é\"}",
        0
    ));

    PF_ASSERT_ALWAYS_EQ(pserde_release(open_fields, &c, NULL), 0);
    PF_ASSERT_ALWAYS_NULL(c.extra);

    pstrfree(&out);
    return 0;
}

int test_serde_obj(int seed, int rep) {
    struct config c, d;
    int ports[] = { 1, 2 };

    config_defaults(&c);
    c.ports = ports;
    c.nports = 2;

    pstrobj_t *tree = pstrobj_new(NULL);
    PF_ASSERT_ALWAYS_EQ(pserde_save_obj(tree, config_fields, &c), 0);
    PF_ASSERT_ALWAYS_EQ(pstrobj_query_int(tree, "/server/port", NULL), 80);
    PF_ASSERT_ALWAYS_EQ(pstrobj_query_int(tree, "/ports/1", NULL), 2);

    /* an overlay: defaults, then a patch */
    pstring_t text = { 0 };
    pstrcats(&text, "{\"server\":{\"port\":8080},\"debug\":true}", 0);
    pstrobj_t *patch = pstrobj_from_buffer("json", &text, NULL);
    PF_ASSERT_ALWAYS_EQ(pstrobj_merge(tree, patch), 0);

    config_defaults(&d);
    PF_ASSERT_ALWAYS_EQ(pserde_load_obj(tree, config_fields, &d), 0);
    PF_ASSERT_ALWAYS_EQ(d.server.port, 8080);
    PF_ASSERT_ALWAYS(d.debug && d.nports == 2 && d.ports[1] == 2);

    pserde_release(config_fields, &d, NULL);
    pstrobj_free(patch);
    pstrobj_free(tree);
    pstrfree(&text);
    return 0;
}

int test_serde_xml(int seed, int rep) {
    struct config c, d;
    int ports[] = { 80 };
    pstring_t out = { 0 };

    config_defaults(&c);
    c.ports = ports;
    c.nports = 1;
    c.server.host = PSTRWRAP("12");
    c.perms = 2;

    PF_ASSERT_ALWAYS_EQ(save("xml", config_fields, &c, &out), 0);
    PF_ASSERT_ALWAYS(pstrequals(
        &out,
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?><root><server>"
        "<host>12</host><port>80</port><mode>http</mode></server>"
        "<ports><item>80</item></ports><perms><item>write</item></perms>"
        "<debug>false</debug><ratio>0.5</ratio></root>",
        0
    ));

    /* "12" reads back as a number, which a string field takes as text */
    config_defaults(&d);
    PF_ASSERT_ALWAYS_EQ(load("xml", pstrbuf(&out), config_fields, &d), 0);
    PF_ASSERT_ALWAYS(pstrequals(&d.server.host, "12", 0));
    PF_ASSERT_ALWAYS(d.nports == 1 && d.ports[0] == 80 && d.perms == 2);
    pserde_release(config_fields, &d, NULL);

    /* empty elements are empty strings, lists and objects */
    config_defaults(&d);
    PF_ASSERT_ALWAYS_EQ(
        load(
            "xml",
            "<root><server><host/></server><ports/><perms/></root>",
            config_fields,
            &d
        ),
        0
    );
    PF_ASSERT_ALWAYS(pstrlen(&d.server.host) == 0 && d.nports == 0);

    PF_ASSERT_ALWAYS_EQ(
        load("xml", "<root><server/></root>", config_fields, &d),
        PSTRING_EINVAL /* missing host */
    );
    PF_ASSERT_ALWAYS_EQ(
        load("xml", "<root>", config_fields, &d), PSTRING_EOBJECT
    );
    pserde_release(config_fields, &d, NULL);

    pstrfree(&out);
    return 0;
}

/* A format that writes events as text, to test the registry. */
static int ev_begin(pserde_t *s, int kind) {
    return pf_stream_puts(s->stream, kind == PSTROBJ_DICT ? "D(" : "L(");
}

static int ev_end(pserde_t *s, int kind) {
    (void)kind;
    return pf_stream_puts(s->stream, ")");
}

static int ev_key(pserde_t *s, const pstring_t *key) {
    return pf_stream_putp(s->stream, key) || pf_stream_puts(s->stream, "=");
}

static int ev_scalar(pserde_t *s, const pstrobj_t *value) {
    return pf_stream_puts(s->stream, value->type == PSTROBJ_NULL ? "n " : "v ");
}

static const pserde_format_t events = {
    .name = "events",
    .begin = ev_begin,
    .end = ev_end,
    .key = ev_key,
    .scalar = ev_scalar,
};

int test_serde_formats(int seed, int rep) {
    pstring_t out = { 0 }, text = { 0 };
    struct optional o = { 0 };

    PF_ASSERT_ALWAYS_EQ(pserde_register(&events), 0);
    PF_ASSERT_ALWAYS(pserde_find_format("events") == &events);
    PF_ASSERT_ALWAYS_NULL(pserde_find_format("nope"));

    PF_ASSERT_ALWAYS_EQ(save("events", optional_fields, &o, &out), 0);
    PF_ASSERT_ALWAYS(pstrequals(&out, "D(value=n at=L(v v ))", 0));

    /* the same format works for pstrobj */
    pstrcats(&text, "{\"a\":[1,null],\"b\":{}}", 0);
    pstrobj_t *tree = pstrobj_from_buffer("json", &text, NULL);
    pstrclear(&out);
    PF_ASSERT_ALWAYS_EQ(pstrobj_to_buffer(tree, "events", &out), 0);
    PF_ASSERT_ALWAYS(pstrequals(&out, "D(a=L(v n )b=D())", 0));

    /* it can't load */
    PF_ASSERT_ALWAYS_NULL(pstrobj_from_buffer("events", &text, NULL));
    PF_ASSERT_ALWAYS_EQ(
        load("events", "", optional_fields, &o), PSTRING_ENOSYS
    );

    pstrobj_free(tree);
    pstrfree(&out);
    pstrfree(&text);
    return 0;
}

static int any_fields(pserde_t *s, void *user) {
    return pserde_any(s, "x", user);
}

static int run_depth(int mode, int maxDepth, pstring_t *text, pstrobj_t **any) {
    pf_stream_t stream;
    pserde_t s;

    if (mode == PSERDE_LOAD)
        pf_stream_memory(&stream, pstrbuf(text), pstrlen(text), false, NULL);
    else
        pf_stream_pstring(&stream, text);

    PF_ASSERT_ALWAYS_EQ(pserde_init(&s, "json", mode, &stream), 0);
    s.max_depth = maxDepth;

    int rc = pserde_run(&s, any_fields, any);
    pserde_free(&s);
    pf_stream_close(&stream);
    return rc;
}

int test_serde_depth(int seed, int rep) {
    pstring_t text = { 0 };
    pstrobj_t *any = NULL;

    pstrcats(&text, "{\"x\":", 0);
    for (int i = 0; i < 10; i++)
        pstrcatc(&text, '[');
    for (int i = 0; i < 10; i++)
        pstrcatc(&text, ']');
    pstrcatc(&text, '}');

    /* the root object and 10 lists */
    PF_ASSERT_ALWAYS_EQ(
        run_depth(PSERDE_LOAD, 10, &text, &any), PSTRING_EOBJECT
    );
    PF_ASSERT_ALWAYS_NULL(any);
    PF_ASSERT_ALWAYS_EQ(run_depth(PSERDE_LOAD, 11, &text, &any), 0);
    PF_ASSERT_ALWAYS_NOT_NULL(any);

    pstrclear(&text);
    PF_ASSERT_ALWAYS_EQ(
        run_depth(PSERDE_SAVE, 10, &text, &any), PSTRING_ERANGE
    );
    pstrclear(&text);
    PF_ASSERT_ALWAYS_EQ(run_depth(PSERDE_SAVE, 11, &text, &any), 0);
    PF_ASSERT_ALWAYS(pstrequals(&text, "{\"x\":[[[[[[[[[[]]]]]]]]]]}", 0));

    pserde_release(any_fields, &any, NULL);
    PF_ASSERT_ALWAYS_NULL(any);
    pstrfree(&text);
    return 0;
}

struct integers {
    int8_t i8;
    int16_t i16;
    int32_t i32;
    uint8_t u8;
    uint16_t u16;
    uint32_t u32;
    uint64_t u64;
};

static int integer_fields(pserde_t *s, void *user) {
    struct integers *v = user;
    return pserde_int8(s, "i8", &v->i8) || pserde_int16(s, "i16", &v->i16)
        || pserde_int32(s, "i32", &v->i32) || pserde_uint8(s, "u8", &v->u8)
        || pserde_uint16(s, "u16", &v->u16) || pserde_uint32(s, "u32", &v->u32)
        || pserde_uint64(s, "u64", &v->u64);
}

int test_serde_integers(int seed, int rep) {
    const char *text = "{\"i8\":-128,\"i16\":-32768,\"i32\":-2147483648,"
                       "\"u8\":255,\"u16\":65535,\"u32\":4294967295,"
                       "\"u64\":18446744073709551615}";
    static const char *const invalid[] = {
        "{\"i8\":128}",
        "{\"i8\":-129}",
        "{\"i16\":32768}",
        "{\"i32\":2147483648}",
        "{\"u8\":256}",
        "{\"u8\":-1}",
        "{\"u16\":65536}",
        "{\"u32\":4294967296}",
        "{\"u64\":-1}",
        "{\"u64\":18446744073709551616}",
        "{\"u64\":1.5}",
        "{\"u32\":18446744073709551615}",
        "{\"i32\":18446744073709551615}",
    };
    struct integers v = { 0 };
    pstring_t out = { 0 };

    PF_ASSERT_ALWAYS_EQ(load("json", text, integer_fields, &v), 0);
    PF_ASSERT_ALWAYS(v.i8 == INT8_MIN && v.i16 == INT16_MIN);
    PF_ASSERT_ALWAYS(v.i32 == INT32_MIN && v.u8 == UINT8_MAX);
    PF_ASSERT_ALWAYS(v.u16 == UINT16_MAX && v.u32 == UINT32_MAX);
    PF_ASSERT_ALWAYS(v.u64 == UINT64_MAX);
    PF_ASSERT_ALWAYS_EQ(save("json", integer_fields, &v, &out), 0);
    PF_ASSERT_ALWAYS_STR_EQ(pstrbuf(&out), text);

    struct integers before = v;
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
        PF_ASSERT_ALWAYS_EQ(
            load("json", invalid[i], integer_fields, &v), PSTRING_EINVAL
        );
        PF_ASSERT_ALWAYS_MEM_EQ(&v, &before, sizeof(v));
    }

    /* also through XML and an object */
    struct integers w = { 0 };
    PF_ASSERT_ALWAYS_EQ(save("xml", integer_fields, &v, &out), 0);
    PF_ASSERT_ALWAYS_EQ(load("xml", pstrbuf(&out), integer_fields, &w), 0);
    PF_ASSERT_ALWAYS(w.u64 == UINT64_MAX && w.i8 == INT8_MIN);

    pstrobj_t *obj = pstrobj_new(NULL);
    w = (struct integers) { 0 };
    PF_ASSERT_ALWAYS_EQ(pserde_save_obj(obj, integer_fields, &v), 0);
    PF_ASSERT_ALWAYS_EQ(pserde_load_obj(obj, integer_fields, &w), 0);
    PF_ASSERT_ALWAYS(w.u64 == UINT64_MAX && w.i8 == INT8_MIN);
    pstrobj_free(obj);

    pstrfree(&out);
    return 0;
}

static int double_fields(pserde_t *s, void *user) {
    return pserde_double(s, "value", user);
}

int test_serde_shortcuts(int seed, int rep) {
    const char *path = "pstring-test-serde.tmp";
    struct integers v = { .i8 = 1, .u64 = 2 }, w = { 0 };
    pstring_t out = { 0 }, file = { 0 };
    remove(path);

    PF_ASSERT_ALWAYS_EQ(pstrcats(&out, "> ", 0), 0);
    PF_ASSERT_ALWAYS_EQ(
        pserde_save_buffer("json", &out, integer_fields, &v), 0
    );
    PF_ASSERT_ALWAYS(pstrprefix(&out, "> {\"i8\":1,", 0));

    pstring_t doc;
    PF_ASSERT_ALWAYS_EQ(pstrslice(&doc, &out, 2, pstrlen(&out)), 0);
    PF_ASSERT_ALWAYS_EQ(
        pserde_load_buffer("json", &doc, integer_fields, &w), 0
    );
    PF_ASSERT_ALWAYS(w.i8 == 1 && w.u64 == 2);

    PF_ASSERT_ALWAYS_EQ(
        pserde_load_path("json", path, integer_fields, &w), PSTRING_ENOENT
    );
    PF_ASSERT_ALWAYS_EQ(pserde_save_path("json", path, integer_fields, &v), 0);
    PF_ASSERT_ALWAYS_EQ(pstrreadall(&file, path), 0);
    PF_ASSERT_ALWAYS(pstrequal(&file, &doc));

    w = (struct integers) { 0 };
    PF_ASSERT_ALWAYS_EQ(pserde_load_path("json", path, integer_fields, &w), 0);
    PF_ASSERT_ALWAYS(w.i8 == 1 && w.u64 == 2);

    /* a value that can't be saved changes neither the string nor the file */
    size_t length = pstrlen(&out);
    double invalid = NAN;
    PF_ASSERT_ALWAYS_EQ(
        pserde_save_buffer("json", &out, double_fields, &invalid), PSTRING_EDOM
    );
    PF_ASSERT_ALWAYS(pstrlen(&out) == length);
    PF_ASSERT_ALWAYS_EQ(
        pserde_save_path("json", path, double_fields, &invalid), PSTRING_EDOM
    );
    pstrclear(&file);
    PF_ASSERT_ALWAYS_EQ(pstrreadall(&file, path), 0);
    PF_ASSERT_ALWAYS(pstrlen(&file) == length - 2);

    PF_ASSERT_ALWAYS_EQ(
        pserde_save_buffer("bogus", &out, integer_fields, &v), PSTRING_ENOSYS
    );
    PF_ASSERT_ALWAYS_EQ(
        pserde_load_buffer("json", NULL, integer_fields, &v), PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS_EQ(
        pserde_load_path("json", NULL, integer_fields, &v), PSTRING_EINVAL
    );

    PF_ASSERT_ALWAYS_EQ(remove(path), 0);
    pstrfree(&out);
    pstrfree(&file);
    return 0;
}

static int int_when_fields(pserde_t *s, void *user) {
    return pserde_int(s, "when", user);
}

static int datetime_fields(pserde_t *s, void *user) {
    return pserde_pstring(s, "when", user);
}

int test_serde_toml_datetime(int seed, int rep) {
    pstrobj_t *obj = pstrobj_new(NULL);
    pstrobj_toml_datetime_t v;
    pstring_t when = { 0 };

    PF_ASSERT_ALWAYS_EQ(pstrobj_set_dict(obj), 0);
    PF_ASSERT_ALWAYS_EQ(
        pstrobj_toml_datetime_parse(
            &v, "9999-12-31T23:59:59.999999999-23:59", 0
        ),
        0
    );
    PF_ASSERT_ALWAYS_EQ(
        pstrobj_set_toml_datetime(pstrobj_dict_puts(obj, "when", 0), &v), 0
    );

    /* a string field takes the text */
    PF_ASSERT_ALWAYS_EQ(pserde_load_obj(obj, datetime_fields, &when), 0);
    PF_ASSERT_ALWAYS(
        pstrequals(&when, "9999-12-31T23:59:59.999999999-23:59", 0)
    );

    /* a number field doesn't */
    int n = 0;
    PF_ASSERT_ALWAYS_EQ(
        pserde_load_obj(obj, int_when_fields, &n), PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS(strstr(pserde_last_error(), "date-time") != NULL);

    pserde_release(datetime_fields, &when, NULL);
    pstrobj_free(obj);
    return 0;
}

/* Counts the live blocks. */
struct counting {
    allocator_t base;
    long live;
};

static void *counting_fn(
    allocator_t *self, void *ptr, size_t old, size_t size, size_t align
) {
    struct counting *c = (struct counting *)self;
    void *out = standard_allocator_fn(self, ptr, old, size, align);

    if (!ptr && out)
        c->live++;
    else if (ptr && size == 0)
        c->live--;
    return out;
}

/* Loads `text` into `str` with `alloc`. */
static void load_string(const char *text, pstring_t *str, allocator_t *alloc) {
    pf_stream_t stream;
    pserde_t s;

    PF_ASSERT_ALWAYS_EQ(
        pf_stream_memory(&stream, (void *)text, strlen(text), false, NULL), 0
    );
    PF_ASSERT_ALWAYS_EQ(pserde_init(&s, "json", PSERDE_LOAD, &stream), 0);
    s.allocator = alloc;
    PF_ASSERT_ALWAYS_EQ(pserde_run(&s, datetime_fields, str), 0);
    pserde_free(&s);
    pf_stream_close(&stream);
}

int test_serde_allocator(int seed, int rep) {
    static const char first
        [] = "a string that is far too long to be stored inline in a pstring_t";
    static const char second
        [] = "another string that is too long to be stored inline in pstring_t";
    char doc1[128], doc2[128];
    struct counting a = { { counting_fn }, 0 };
    struct counting b = { { counting_fn }, 0 };
    pstring_t str = { 0 };

    snprintf(doc1, sizeof(doc1), "{\"when\":\"%s\"}", first);
    snprintf(doc2, sizeof(doc2), "{\"when\":\"%s\"}", second);

    /* an empty string takes the allocator of the run */
    load_string(doc1, &str, &a.base);
    PF_ASSERT_ALWAYS(pstrequals(&str, first, 0));
    PF_ASSERT_ALWAYS(pstrallocator(&str) == &a.base);
    PF_ASSERT_ALWAYS_EQ(a.live, 1);

    /* a string from the same allocator is reused */
    const char *buffer = pstrbuf(&str);
    load_string(doc2, &str, &a.base);
    PF_ASSERT_ALWAYS(pstrequals(&str, second, 0));
    PF_ASSERT_ALWAYS(pstrbuf(&str) == buffer);

    /* also without an allocator for the run */
    load_string(doc1, &str, NULL);
    PF_ASSERT_ALWAYS(pstrequals(&str, first, 0));
    PF_ASSERT_ALWAYS(pstrallocator(&str) == &a.base);

    /* a string from another one is replaced and freed */
    load_string(doc2, &str, &b.base);
    PF_ASSERT_ALWAYS(pstrequals(&str, second, 0));
    PF_ASSERT_ALWAYS(pstrallocator(&str) == &b.base);
    PF_ASSERT_ALWAYS_EQ(a.live, 0);
    PF_ASSERT_ALWAYS_EQ(b.live, 1);

    load_string("{\"when\":\"\"}", &str, &b.base);
    PF_ASSERT_ALWAYS_EQ(pstrlen(&str), 0);

    pserde_release(datetime_fields, &str, NULL);
    PF_ASSERT_ALWAYS_EQ(b.live, 0);
    return 0;
}

/* Takes "a" and throws at the key "b". */
static int fields_throw(pserde_t *s, void *value) {
    pserde_int(s, "a", value);

    const pstring_t *key = pserde_key(s);
    if (key && pstrequals(key, "b", 0))
        return PSTRTHROW(PSTRING_EDOM, "thrown by the callback");
    return 0;
}

int test_serde_throw(int seed, int rep) {
    pstring_t doc = PSTRWRAP("{\"a\":1,\"b\":2}");
    volatile int caught = 0;
    int a = 0;

    /* the run cleans up before it throws; leaks show with sanitizers */
    /* clang-format off */
    PF_TRY(pf_exception_thread_stack(), PSTRING_EXCEPTION, 0) {
        pserde_load_buffer("json", &doc, fields_throw, &a);
    } PF_CATCH(e) {
        caught = e->code == PSTRING_EDOM;
    } PF_TRY_END;
    /* clang-format on */

    PF_ASSERT_ALWAYS(caught);
    PF_ASSERT_ALWAYS_EQ(a, 1);

    PF_ASSERT_ALWAYS_EQ(
        pserde_load_buffer("json", &doc, fields_throw, &a), PSTRING_EDOM
    );
    return 0;
}

const pf_test_t suite_serde[] = {
    { test_serde_save, "/pstring/serde/save" },
    { test_serde_load, "/pstring/serde/load" },
    { test_serde_errors, "/pstring/serde/errors" },
    { test_serde_throw, "/pstring/serde/throw" },
    { test_serde_arrays, "/pstring/serde/arrays" },
    { test_serde_custom, "/pstring/serde/custom" },
    { test_serde_dynamic, "/pstring/serde/dynamic" },
    { test_serde_obj, "/pstring/serde/obj" },
    { test_serde_xml, "/pstring/serde/xml" },
    { test_serde_formats, "/pstring/serde/formats" },
    { test_serde_depth, "/pstring/serde/depth" },
    { test_serde_integers, "/pstring/serde/integers" },
    { test_serde_shortcuts, "/pstring/serde/shortcuts" },
    { test_serde_allocator, "/pstring/serde/allocator" },
    { test_serde_toml_datetime, "/pstring/serde/toml_datetime" },
    { 0 },
};
