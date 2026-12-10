/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include <cpolyfill/assert.h>
#include <cpolyfill/io.h>
#include <cpolyfill/test.h>

#include <pstring/object.h>
#include <pstring/pstring.h>
#include <pstring/serde.h>

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static pstrobj_t *load(const char *text) {
    pstring_t src;

    pstrwrap(&src, (char *)text, strlen(text), 0);
    return pstrobj_from_buffer("toml", &src, NULL);
}

/* Whether `text` loads into the same tree as the JSON `json`. */
static int loads_as(const char *text, const char *json) {
    pstring_t src;
    pstrobj_t *got = load(text), *want;
    int same;

    pstrwrap(&src, (char *)json, strlen(json), 0);
    want = pstrobj_from_buffer("json", &src, NULL);
    same = got && want && pstrobj_equal(got, want);

    pstrobj_free(got);
    pstrobj_free(want);
    return same;
}

static int saves_as(const pstrobj_t *obj, const char *text) {
    pstring_t out = { 0 };
    int same = 0 == pstrobj_to_buffer(obj, "toml", &out)
        && pstrequals(&out, text, 0);

    if (!same)
        fprintf(stderr, "saved:\n%s\n", pstrbuf(&out));
    pstrfree(&out);
    return same;
}

/* Whether every node of `obj` has no flags left. */
static int no_flags(const pstrobj_t *obj) {
    if (obj->flags != 0)
        return 0;
    for (const pstrobj_t *c = obj->child; c; c = c->next)
        if (!no_flags(c))
            return 0;
    return 1;
}

int test_toml_load(int seed, int rep) {
    PF_ASSERT_ALWAYS(loads_as("", "{}"));
    PF_ASSERT_ALWAYS(loads_as("\xEF\xBB\xBF# comment\r\n\n", "{}"));
    PF_ASSERT_ALWAYS(loads_as(
        "title = \"TOML\" # comment\n"
        "n = -17\nf = 6.5e-1\nyes = true\nno = false\n"
        "list = [ 1, \"two\", [3], { four = 4 }, ]\n",
        "{\"title\":\"TOML\",\"n\":-17,\"f\":0.65,\"yes\":true,\"no\":false,"
        "\"list\":[1,\"two\",[3],{\"four\":4}]}"
    ));

    /* tables, dotted keys and arrays of tables */
    PF_ASSERT_ALWAYS(loads_as(
        "a.b = 1\n"
        "[server]\nhost = \"x\"\n"
        "[server.tls]\non = true\n"
        "[[item]]\nid = 1\n"
        "[item.meta]\nk = \"v\"\n"
        "[[item]]\nid = 2\n"
        "[[item.part]]\nn = 1\n",
        "{\"a\":{\"b\":1},\"server\":{\"host\":\"x\",\"tls\":{\"on\":true}},"
        "\"item\":[{\"id\":1,\"meta\":{\"k\":\"v\"}},"
        "{\"id\":2,\"part\":[{\"n\":1}]}]}"
    ));
    PF_ASSERT_ALWAYS(
        loads_as("[a.b.c]\n[a]\nx = 1\n", "{\"a\":{\"b\":{\"c\":{}},\"x\":1}}")
    );
    PF_ASSERT_ALWAYS(loads_as(
        "[fruit]\napple.color = \"red\"\n[fruit.apple.texture]\nsmooth = "
        "true\n",
        "{\"fruit\":{\"apple\":{\"color\":\"red\",\"texture\":{\"smooth\":true}"
        "}}}"
    ));
    PF_ASSERT_ALWAYS(loads_as(
        "\"quoted key\" = 1\n'lit.eral' = 2\n\"\" = 3\n a . \"b\" . c = 4\n",
        "{\"quoted key\":1,\"lit.eral\":2,\"\":3,\"a\":{\"b\":{\"c\":4}}}"
    ));
    PF_ASSERT_ALWAYS(loads_as(
        "t = {\n  a = 1, # comment\n  b.c = 2,\n}\n",
        "{\"t\":{\"a\":1,\"b\":{\"c\":2}}}"
    ));

    /* strings */
    PF_ASSERT_ALWAYS(loads_as(
        "a = \"tab\\tq\\\"\\u00E9\\U0001F600\\x41\\e\"\n"
        "b = 'C:\\path'\n"
        "c = \"\"\"\nline 1\n  line 2 \\\n    joined\"\"\"\n"
        "d = '''\n''quoted'' '''''\n"
        "e = \"\"\"\"\"\"\n",
        "{\"a\":\"tab\\tq\\\"\\u00e9\\ud83d\\ude00A\\u001b\","
        "\"b\":\"C:\\\\path\",\"c\":\"line 1\\n  line 2 joined\","
        "\"d\":\"''quoted'' ''\",\"e\":\"\"}"
    ));

    /* numbers */
    PF_ASSERT_ALWAYS(loads_as(
        "a = 1_000\nb = +0\nc = 0xDEAD_beef\nd = 0o755\ne = 0b1101\n"
        "f = 9223372036854775807\ng = -9223372036854775808\n"
        "h = 1e06\ni = -0.0\nj = 3_141.592_6\n",
        "{\"a\":1000,\"b\":0,\"c\":3735928559,\"d\":493,\"e\":13,"
        "\"f\":9223372036854775807,\"g\":-9223372036854775808,"
        "\"h\":1000000.0,\"i\":-0.0,\"j\":3141.5926}"
    ));

    pstrobj_t *obj = load(
        "a = inf\nb = -inf\nc = nan\nd = 0x7FFFFFFFFFFFFFFF\n"
    );
    PF_ASSERT_ALWAYS_NOT_NULL(obj);
    PF_ASSERT_ALWAYS(isinf(pstrobj_query_double(obj, "/a", NULL)));
    PF_ASSERT_ALWAYS(pstrobj_query_double(obj, "/b", NULL) < 0);
    PF_ASSERT_ALWAYS(isnan(pstrobj_query_double(obj, "/c", NULL)));
    PF_ASSERT_ALWAYS(pstrobj_query(obj, "/d")->type == PSTROBJ_LONG);
    PF_ASSERT_ALWAYS(pstrobj_query_int64(obj, "/d", NULL) == INT64_MAX);
    pstrobj_free(obj);

    /* the loader's own flags are gone */
    obj = load("a.b = 1\n[c]\n[[d]]\ne = { f = 1 }\n");
    PF_ASSERT_ALWAYS_NOT_NULL(obj);
    PF_ASSERT_ALWAYS(no_flags(obj));
    pstrobj_free(obj);
    return 0;
}

int test_toml_datetime(int seed, int rep) {
    pstrobj_t *obj = load(
        "odt = 1979-05-27T07:32:00.5-07:00\n"
        "spaced = 1979-05-27 07:32:00Z\n"
        "ldt = 1979-05-27T07:32\n"
        "ld = 1979-05-27 # a date\n"
        "lt = 07:32:00.999\n"
        "list = [1979-05-27, 00:00:00]\n"
    );
    const pstrobj_toml_datetime_t *v;
    int status = 0;

    PF_ASSERT_ALWAYS_NOT_NULL(obj);

    v = pstrobj_query_toml_datetime(obj, "/odt", &status);
    PF_ASSERT_ALWAYS(v && v->kind == PSTROBJ_TOML_OFFSET_DATETIME);
    PF_ASSERT_ALWAYS(v->offset == -420 && v->nanosecond == 500000000);
    v = pstrobj_query_toml_datetime(obj, "/spaced", &status);
    PF_ASSERT_ALWAYS(v && v->kind == PSTROBJ_TOML_OFFSET_DATETIME);
    PF_ASSERT_ALWAYS(v->hour == 7 && v->offset == 0);
    v = pstrobj_query_toml_datetime(obj, "/ldt", &status);
    PF_ASSERT_ALWAYS(v && v->kind == PSTROBJ_TOML_LOCAL_DATETIME);
    v = pstrobj_query_toml_datetime(obj, "/ld", &status);
    PF_ASSERT_ALWAYS(v && v->kind == PSTROBJ_TOML_LOCAL_DATE);
    v = pstrobj_query_toml_datetime(obj, "/lt", &status);
    PF_ASSERT_ALWAYS(v && v->kind == PSTROBJ_TOML_LOCAL_TIME);
    PF_ASSERT_ALWAYS(v->nanosecond == 999000000);
    v = pstrobj_query_toml_datetime(obj, "/list/1", &status);
    PF_ASSERT_ALWAYS(v && v->kind == PSTROBJ_TOML_LOCAL_TIME);
    PF_ASSERT_ALWAYS(status == 0);

    PF_ASSERT_ALWAYS(saves_as(
        obj,
        "odt = 1979-05-27T07:32:00.5-07:00\n"
        "spaced = 1979-05-27T07:32:00Z\n"
        "ldt = 1979-05-27T07:32:00\n"
        "ld = 1979-05-27\n"
        "lt = 07:32:00.999\n"
        "list = [1979-05-27, 00:00:00]\n"
    ));

    pstrobj_free(obj);
    return 0;
}

int test_toml_invalid(int seed, int rep) {
    static const char *const invalid[] = {
        /* syntax */
        "a",
        "a =",
        "a = 1 b = 2",
        "= 1",
        "a = 1\na = 2",
        "a = \"unclosed",
        "a = 'line\nbreak'",
        "a = \"\\q\"",
        "a = \"\\uD800\"",
        "a = \"\\U00110000\"",
        "a = \"\"\"x\\ y\"\"\"",
        "a = \"\"\"x\"\"\"\"\"\"",
        "a = \"bell\x07\"",
        "a = 1 # bell\x07",
        "a = \"\xC3\x28\"",
        "a = 1\rb = 2",
        "a = [1 2]",
        "a = [,]",
        "a = { b = 1,, }",
        "a = { , }",
        "\"\"\"key\"\"\" = 1",
        /* numbers */
        "a = 01",
        "a = 1__0",
        "a = _1",
        "a = 1_",
        "a = 0X1F",
        "a = +0x1",
        "a = 0x_1",
        "a = 1.",
        "a = .1",
        "a = 1e",
        "a = 1.e5",
        "a = 9223372036854775808",
        "a = -9223372036854775809",
        "a = 0x8000000000000000",
        "a = infinity",
        "a = True",
        /* dates */
        "a = 1979-13-27",
        "a = 1979-02-30",
        "a = 1979-05-27T25:00:00",
        "a = 1979-05-27Z",
        "a = 07:32:00Z",
        "a = 1979-05-27T07:32:00+7:00",
        /* tables */
        "[a]\n[a]",
        "[a]\nb = 1\n[a.b]",
        "a.b = 1\n[a]",
        "[a]\nb.c = 1\n[a.b]",
        "[a.b]\n[a]\nb = 1",
        "a = {}\n[a]",
        "a = { b = 1 }\na.c = 2",
        "a = { b = { c = 1 } }\n[a.b.d]",
        "a = [1]\n[[a]]",
        "[[a]]\n[a]",
        "[a]\n[[a]]",
        "[a.b.c]\nz = 1\n[a]\nb.c.t = 2",
        "[a]\nb = 1\n[a]\nc = 2",
        "[ [a] ]",
        "[[a]\n",
        "[a]]",
        "[a.]",
        "[]",
        "[a] b = 1",
    };

    for (size_t i = 0; i < sizeof(invalid) / sizeof(*invalid); i++) {
        pstring_t src;
        pf_stream_t stream;

        pstrwrap(&src, (char *)invalid[i], strlen(invalid[i]), 0);
        PF_ASSERT_ALWAYS_EQ(pf_stream_pstring(&stream, &src), 0);
        pf_stream_seek(&stream, 0, PSTR_SEEK_SET);

        pstrobj_t *obj = pstrobj_load_toml(&stream, NULL);

        if (obj)
            fprintf(stderr, "accepted: %s\n", invalid[i]);
        PF_ASSERT_ALWAYS(obj == NULL);
        pf_stream_close(&stream);
    }

    PF_ASSERT_ALWAYS(pstrobj_load_toml(NULL, NULL) == NULL);
    return 0;
}

int test_toml_depth(int seed, int rep) {
    pstring_t text = { 0 };

    /* PSTROBJ_MAX_DEPTH containers, the root included, load */
    for (int i = 1; i < PSTROBJ_MAX_DEPTH; i++)
        PF_ASSERT_ALWAYS_EQ(pstrcats(&text, i > 1 ? ".a" : "[a", 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrcats(&text, "]\n", 0), 0);

    pstrobj_t *obj = pstrobj_from_buffer("toml", &text, NULL);
    PF_ASSERT_ALWAYS_NOT_NULL(obj);

    pstring_t out = { 0 };
    PF_ASSERT_ALWAYS_EQ(pstrobj_to_buffer(obj, "toml", &out), 0);
    PF_ASSERT_ALWAYS(pstrequal(&out, &text));
    pstrobj_free(obj);
    pstrfree(&out);

    /* one more does not */
    pstrclear(&text);
    for (int i = 0; i < PSTROBJ_MAX_DEPTH; i++)
        PF_ASSERT_ALWAYS_EQ(pstrcats(&text, i > 0 ? ".a" : "[a", 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrcats(&text, "]\n", 0), 0);
    PF_ASSERT_ALWAYS(pstrobj_from_buffer("toml", &text, NULL) == NULL);

    /* nor do as many nested arrays */
    pstrclear(&text);
    PF_ASSERT_ALWAYS_EQ(pstrcats(&text, "a = ", 0), 0);
    for (int i = 0; i < PSTROBJ_MAX_DEPTH; i++)
        PF_ASSERT_ALWAYS_EQ(pstrcatc(&text, '['), 0);
    for (int i = 0; i < PSTROBJ_MAX_DEPTH; i++)
        PF_ASSERT_ALWAYS_EQ(pstrcatc(&text, ']'), 0);
    PF_ASSERT_ALWAYS(pstrobj_from_buffer("toml", &text, NULL) == NULL);

    pstrfree(&text);
    return 0;
}

int test_toml_save(int seed, int rep) {
    pstrobj_t *obj = pstrobj_new(NULL);
    pstrobj_t *list, *item, *t;

    PF_ASSERT_ALWAYS_EQ(pstrobj_set_dict(obj), 0);

    /* an empty dict is an empty document */
    PF_ASSERT_ALWAYS(saves_as(obj, ""));

    /* scalars first, whatever the order of the keys */
    t = pstrobj_dict_puts(obj, "server", 0);
    PF_ASSERT_ALWAYS_EQ(pstrobj_set_dict(t), 0);
    pstrobj_copy_string(pstrobj_dict_puts(t, "host", 0), "a \"b\"\n", 0);
    pstrobj_set_dict(pstrobj_dict_puts(t, "empty", 0));
    pstrobj_set_int(pstrobj_dict_puts(obj, "port", 0), 80);
    pstrobj_set_null(pstrobj_dict_puts(obj, "unset", 0));
    pstrobj_set_double(pstrobj_dict_puts(obj, "ratio", 0), 0.5);
    pstrobj_set_double(pstrobj_dict_puts(obj, "big", 0), -INFINITY);
    pstrobj_set_bool(pstrobj_dict_puts(obj, "on", 0), 1);
    pstrobj_set_list(pstrobj_dict_puts(obj, "none", 0));

    list = pstrobj_dict_puts(obj, "mixed", 0);
    pstrobj_set_list(list);
    pstrobj_set_int(pstrobj_list_add(list), 1);
    item = pstrobj_list_add(list);
    pstrobj_set_dict(item);
    pstrobj_copy_string(pstrobj_dict_puts(item, "k-1", 0), "v", 0);
    pstrobj_set_null(pstrobj_dict_puts(item, "skipped", 0));
    pstrobj_set_dict(pstrobj_list_add(list));
    pstrobj_set_list(pstrobj_list_add(list));

    /* only tables: an array of tables */
    list = pstrobj_dict_puts(obj, "a b", 0);
    pstrobj_set_list(list);
    item = pstrobj_list_add(list);
    pstrobj_set_dict(item);
    pstrobj_set_int(pstrobj_dict_puts(item, "n", 0), 1);
    t = pstrobj_dict_puts(item, "sub", 0);
    pstrobj_set_dict(t);
    pstrobj_set_int(pstrobj_dict_puts(t, "x", 0), 2);
    pstrobj_set_dict(pstrobj_list_add(list));

    /* a table with only tables needs no header of its own */
    t = pstrobj_dict_puts(obj, "outer", 0);
    pstrobj_set_dict(t);
    t = pstrobj_dict_puts(t, "inner", 0);
    pstrobj_set_dict(t);
    pstrobj_set_int(pstrobj_dict_puts(t, "y", 0), 3);

    const char *expected = "port = 80\n"
                           "ratio = 0.5\n"
                           "big = -inf\n"
                           "on = true\n"
                           "none = []\n"
                           "mixed = [1, { k-1 = \"v\" }, {}, []]\n"
                           "\n[server]\n"
                           "host = \"a \\\"b\\\"\\n\"\n"
                           "\n[server.empty]\n"
                           "\n[[\"a b\"]]\n"
                           "n = 1\n"
                           "\n[\"a b\".sub]\n"
                           "x = 2\n"
                           "\n[[\"a b\"]]\n"
                           "\n[outer.inner]\n"
                           "y = 3\n";
    PF_ASSERT_ALWAYS(saves_as(obj, expected));

    /* and it loads back, without the null */
    pstring_t src;
    pstrwrap(&src, (char *)expected, strlen(expected), 0);
    pstrobj_t *back = pstrobj_from_buffer("toml", &src, NULL);
    PF_ASSERT_ALWAYS_NOT_NULL(back);
    pstrobj_free(pstrobj_dict_remove(obj, "unset", 0));
    pstrobj_free(pstrobj_query(obj, "/mixed/1/skipped"));
    PF_ASSERT_ALWAYS(pstrobj_equal(obj, back));
    pstrobj_free(back);

    /* a subtree saves on its own */
    PF_ASSERT_ALWAYS(saves_as(
        pstrobj_query(obj, "/server"), "host = \"a \\\"b\\\"\\n\"\n\n[empty]\n"
    ));

    pstrobj_free(obj);
    return 0;
}

int test_toml_save_errors(int seed, int rep) {
    pstrobj_t *obj = pstrobj_new(NULL);
    pstring_t out = { 0 };

    /* not a table */
    PF_ASSERT_ALWAYS_EQ(pstrobj_to_buffer(obj, "toml", &out), PSTRING_EDOM);
    pstrobj_set_int(obj, 1);
    PF_ASSERT_ALWAYS_EQ(pstrobj_to_buffer(obj, "toml", &out), PSTRING_EDOM);

    /* a null in a list */
    pstrobj_set_dict(obj);
    pstrobj_t *list = pstrobj_dict_puts(obj, "a", 0);
    pstrobj_set_list(list);
    pstrobj_list_add(list);
    PF_ASSERT_ALWAYS_EQ(pstrobj_to_buffer(obj, "toml", &out), PSTRING_EDOM);

    /* an integer TOML can't hold */
    pstrobj_set_uint64(list, UINT64_MAX);
    PF_ASSERT_ALWAYS_EQ(pstrobj_to_buffer(obj, "toml", &out), PSTRING_EDOM);

    /* text that isn't UTF-8, as a value or a key */
    pstrobj_copy_string(list, "\xFF", 1);
    PF_ASSERT_ALWAYS_EQ(pstrobj_to_buffer(obj, "toml", &out), PSTRING_EDOM);
    pstrobj_set_int(list, 1);
    PF_ASSERT_ALWAYS_EQ(pstrobj_copy_keys(list, "\xFF", 1), 0);
    PF_ASSERT_ALWAYS_EQ(pstrobj_to_buffer(obj, "toml", &out), PSTRING_EDOM);

    /* a pointer */
    pstrobj_copy_keys(list, "a", 1);
    pstrobj_set_pointer(list, obj);
    PF_ASSERT_ALWAYS_EQ(pstrobj_to_buffer(obj, "toml", &out), PSTRING_EINVAL);

    /* too deep */
    pstrobj_t *t = list;
    pstrobj_set_dict(t);
    for (int i = 0; i < PSTROBJ_MAX_DEPTH; i++) {
        t = pstrobj_dict_puts(t, "a", 0);
        pstrobj_set_dict(t);
    }
    PF_ASSERT_ALWAYS_EQ(pstrobj_to_buffer(obj, "toml", &out), PSTRING_ERANGE);

    PF_ASSERT_ALWAYS_EQ(pstrobj_save_toml(NULL, NULL), PSTRING_EINVAL);

    pstrfree(&out);
    pstrobj_free(obj);
    return 0;
}

struct config {
    pstring_t name;
    int port;
    double ratio;
    pstring_t since;
    pstrobj_t *extra;
};

static int config_fields(pserde_t *s, void *value) {
    struct config *c = value;

    return pserde_pstring(s, "name", &c->name)
        || pserde_int(s, "port", &c->port)
        || pserde_double(s, "ratio", &c->ratio)
        || pserde_pstring(s, "since", &c->since)
        || pserde_any(s, "extra", &c->extra);
}

int test_toml_serde(int seed, int rep) {
    struct config c = { 0 };
    pstring_t text = PSTRWRAP(
        "name = \"svc\"\nport = 8080\nratio = 1\nsince = 2024-02-29\n"
    );
    pstring_t out = { 0 };

    PF_ASSERT_ALWAYS_EQ(
        pserde_load_buffer("toml", &text, config_fields, &c), 0
    );
    PF_ASSERT_ALWAYS(pstrequals(&c.name, "svc", 0));
    PF_ASSERT_ALWAYS(c.port == 8080 && c.ratio == 1.0);
    PF_ASSERT_ALWAYS(pstrequals(&c.since, "2024-02-29", 0));
    PF_ASSERT_ALWAYS(c.extra == NULL);

    /* an unset `pserde_any` is left out */
    PF_ASSERT_ALWAYS_EQ(pserde_save_buffer("toml", &out, config_fields, &c), 0);
    PF_ASSERT_ALWAYS(pstrequals(
        &out,
        "name = \"svc\"\nport = 8080\nratio = 1.0\nsince = \"2024-02-29\"\n",
        0
    ));

    pstrfree(&out);
    pserde_release(config_fields, &c, NULL);
    return 0;
}

/* Whether loading `text` in `format` fails with `message`. */
static int fails_with(const char *format, const char *text, const char *msg) {
    pstring_t src;
    pstrobj_t *obj;

    pstrwrap(&src, (char *)text, strlen(text), 0);
    obj = pstrobj_from_buffer(format, &src, NULL);
    pstrobj_free(obj);

    if (obj || strcmp(pserde_last_error(), msg) != 0) {
        fprintf(
            stderr, "%s: got \"%s\"\n", text, obj ? "" : pserde_last_error()
        );
        return 0;
    }
    return 1;
}

int test_toml_errors(int seed, int rep) {
    static const struct {
        const char *text, *message;
    } cases[] = {
        { "a", "expected '=' at line 1" },
        { "a = 1\n\nb = 2 c", "expected the end of the line at line 3" },
        { "a = 1\nb = \"x\n", "unterminated string at line 2" },
        { "a = 1\nb = \"\"\"x\n\n\n", "unterminated string at line 2" },
        { "a = '''\n\n'''\nb = \"\\q\"", "invalid escape at line 4" },
        { "a = \"\\uD800\"", "escape of an invalid code point at line 1" },
        { "a = 1\na = 2", "duplicate key at line 2" },
        { "[a]\n\n[a]", "table already defined at line 3" },
        { "a = 1\n[a.b]", "key already defined at line 2" },
        { "a = 9223372036854775808", "integer out of range at line 1" },
        { "\n\na = 01", "invalid number at line 3" },
        { "a = 1979-02-30", "invalid date or time at line 1" },
        { "a = [\n1,\n2\n3]", "expected ',' or ']' at line 4" },
        { "a = [\n1,\n", "unterminated array at line 1" },
        { "a = { b = 1 c = 2 }", "expected ',' or '}' at line 1" },
        { "a = tru", "invalid value at line 1" },
        { "a = 1\n\n= 2", "expected a key at line 3" },
        { "[[a]\n", "expected ']]' at line 1" },
        { "# \x01", "control character in a comment at line 1" },
        { "a = 1\nb = \"\xC3\x28\"", "invalid UTF-8 at line 2" },
        { "\"\"\"a\"\"\" = 1", "a key can't be a multi-line string at line 1" },
    };

    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); i++)
        PF_ASSERT_ALWAYS(fails_with("toml", cases[i].text, cases[i].message));

    /* the other formats, and serde */
    PF_ASSERT_ALWAYS(
        fails_with("json", "{\n\"a\": 1,\n}", "syntax error at line 3")
    );
    PF_ASSERT_ALWAYS(
        fails_with("xml", "<a>\n<b>\n</a>", "syntax error at line 3")
    );

    struct config c = { 0 };
    pstring_t text = PSTRWRAP("name = \"svc\"\nport = 80 80\n");
    PF_ASSERT_ALWAYS_EQ(
        pserde_load_buffer("toml", &text, config_fields, &c), PSTRING_EOBJECT
    );
    PF_ASSERT_ALWAYS(
        strcmp(pserde_last_error(), "expected the end of the line at line 2")
        == 0
    );
    pserde_release(config_fields, &c, NULL);
    return 0;
}

const pf_test_t suite_toml[] = {
    { test_toml_load, "/pstring/toml/load" },
    { test_toml_datetime, "/pstring/toml/datetime" },
    { test_toml_invalid, "/pstring/toml/invalid" },
    { test_toml_depth, "/pstring/toml/depth" },
    { test_toml_save, "/pstring/toml/save" },
    { test_toml_save_errors, "/pstring/toml/save_errors" },
    { test_toml_serde, "/pstring/toml/serde" },
    { test_toml_errors, "/pstring/toml/errors" },
    { 0 },
};
