/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include <cpolyfill/assert.h>
#include <cpolyfill/exception.h>
#include <cpolyfill/io.h>
#include <cpolyfill/test.h>

#include <pstring/object.h>
#include <pstring/pstring.h>
#include <pstring/template.h>

#include <allocator.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Renders `tmpl` with the JSON document `json`. Returns whether the result is
   `expected`. */
static int check_with(
    const char *tmpl,
    const char *json,
    const char *expected,
    const pstrtmpl_options_t *options
) {
    pstring_t src, doc, out = { 0 };
    pstrwrap(&src, (char *)tmpl, 0, 0);
    pstrwrap(&doc, (char *)json, 0, 0);

    pstrobj_t *data = pstrobj_from_buffer("json", &doc, NULL);
    pstrtmpl_t *t = pstrtmpl_compile(&src, NULL);
    PF_ASSERT_ALWAYS_NOT_NULL(data);

    int rc = t ? pstrtmpl_render_buffer(t, data, options, &out) : -1;
    int ok = rc == 0 && pstrequals(&out, expected, 0);
    if (!ok)
        fprintf(
            stderr,
            "%s\n  gives %d (%s): %s\n",
            tmpl,
            rc,
            pstrtmpl_last_error(),
            pstrbuf(&out)
        );

    pstrtmpl_free(t);
    pstrobj_free(data);
    pstrfree(&out);
    return ok;
}

#define CHECK(tmpl, json, expected)                                \
    PF_ASSERT_ALWAYS(check_with((tmpl), (json), (expected), NULL))

int test_template_values(int seed, int rep) {
    CHECK("", "{}", "");
    CHECK("no tags { } }}", "{}", "no tags { } }}");
    CHECK("Hi {{name}}!", "{\"name\":\"Ana\"}", "Hi Ana!");
    CHECK("{{ name }}{{name}}", "{\"name\":\"a\"}", "aa");
    CHECK("[{{no}}{{no.no}}{{nil}}]", "{\"nil\":null}", "[]");

    CHECK("{{a}}", "{\"a\":\"<b> & \\\"\"}", "&lt;b&gt; &amp; &quot;");
    CHECK("{{{a}}} {{& a }} {{{ a }}}", "{\"a\":\"<&\"}", "<& <& <&");

    CHECK("{{a.b.c}}", "{\"a\":{\"b\":{\"c\":1}}}", "1");
    CHECK(
        "{{a}} {{b}} {{c}} {{d}} {{e}}",
        "{\"a\":-5,\"b\":18446744073709551615,\"c\":1.5,\"d\":true,"
        "\"e\":false}",
        "-5 18446744073709551615 1.5 true false"
    );
    CHECK("{{.}}", "\"x\"", "x");
    CHECK("{{&#text}}{{&@id}}{{@id}}", "{\"#text\":\"t\",\"@id\":7}", "t77");
    return 0;
}

int test_template_sections(int seed, int rep) {
    CHECK("{{#a}}x{{/a}}{{^a}}y{{/a}}", "{\"a\":true}", "x");
    CHECK("{{#a}}x{{/a}}{{^a}}y{{/a}}", "{}", "y");

    static const char *const empty[] = { "null", "false", "\"\"", "[]" };
    static const char *const full[] = { "0", "0.0", "\"0\"", "{}", "[0]" };
    char json[32];

    for (size_t i = 0; i < sizeof(empty) / sizeof(empty[0]); i++) {
        snprintf(json, sizeof(json), "{\"a\":%s}", empty[i]);
        CHECK("{{#a}}x{{/a}}{{^a}}y{{/a}}", json, "y");
    }
    for (size_t i = 0; i < sizeof(full) / sizeof(full[0]); i++) {
        snprintf(json, sizeof(json), "{\"a\":%s}", full[i]);
        CHECK("{{#a}}x{{/a}}{{^a}}y{{/a}}", json, "x");
    }

    CHECK("{{#a}}{{.}},{{/a}}", "{\"a\":[1,\"b\",null]}", "1,b,,");
    CHECK("{{#.}}{{#.}}{{.}}{{/.}};{{/.}}", "[[1,2],[3]]", "12;3;");
    CHECK("{{#s}}<{{.}}>{{/s}}", "{\"s\":\"text\"}", "<text>");

    /* names are looked up in the sections around, but only the first part */
    CHECK(
        "{{#a}}{{x}}{{y}}{{#b}}{{x}}{{y}}{{/b}}{{/a}}",
        "{\"x\":1,\"y\":2,\"a\":{\"x\":3,\"b\":{\"y\":4}}}",
        "3234"
    );
    CHECK("{{#a}}[{{b.c}}]{{/a}}", "{\"b\":{\"c\":1},\"a\":{\"b\":{}}}", "[]");
    CHECK("{{#a}}{{#a}}n{{/a}}{{/a}}", "{\"a\":[1,2]}", "nnnn");
    return 0;
}

int test_template_position(int seed, int rep) {
    CHECK(
        "{{#a}}{{.}}{{^-last}}, {{/-last}}{{/a}}", "{\"a\":[1,2,3]}", "1, 2, 3"
    );
    CHECK(
        "{{#a}}{{#-first}}^{{/-first}}{{-index}}{{#-last}}${{/-last}}{{/a}}",
        "{\"a\":[5,6,7]}",
        "^012$"
    );

    /* the innermost list, also inside of a dict, and `.` is unchanged */
    CHECK(
        "{{#a}}{{#b}}{{-index}}{{#c}}{{-index}}{{/c}}{{/b}}{{-index}};{{/a}}",
        "{\"a\":[{\"b\":[1,{\"c\":{}}]},{}]}",
        "0110;1;"
    );
    CHECK("{{#a}}{{#-first}}{{.}}{{/-first}}{{/a}}", "{\"a\":[5,6]}", "5");
    CHECK(
        "{{#a}}{{#-index}}{{-index}}{{/-index}}{{/a}}", "{\"a\":[5,6]}", "01"
    );
    CHECK("[{{-index}}{{#-last}}x{{/-last}}]", "{}", "[]");
    return 0;
}

int test_template_lines(int seed, int rep) {
    const char *data = "{\"a\":[1,2]}";

    CHECK("<\n{{#a}}\n  {{.}}\n{{/a}}\n>\n", data, "<\n  1\n  2\n>\n");
    CHECK("<\r\n {{#a}} \r\n{{.}}\r\n{{/a}}\r\n>", data, "<\r\n1\r\n2\r\n>");
    CHECK("  {{#a}}\n.\n\t{{/a}}", data, ".\n.\n");
    CHECK("a\n  {{! x\n y }}  \nb", data, "a\nb");
    CHECK("a {{! x }}\nb", data, "a \nb");

    /* values and lines with anything else are kept */
    CHECK("  {{b}}\n.", data, "  \n.");
    CHECK("{{#b}}{{/b}}\n.", data, "\n.");
    CHECK("{{#a}} {{/a}}\n.", data, "  \n.");
    return 0;
}

int test_template_delimiters(int seed, int rep) {
    CHECK("{{=<% %>=}}<%a%> {{a}}", "{\"a\":1}", "1 {{a}}");
    CHECK("{{= | | =}}\n|a||={{ }}=|{{a}}", "{\"a\":1}", "11");
    CHECK("{{=<% %>=}}<%{a}%><%&a%>", "{\"a\":\"<\"}", "<<");
    CHECK("{{#a}}{{=[ ]=}}[.][/a]", "{\"a\":[1,2]}", "12");
    return 0;
}

int test_template_encodings(int seed, int rep) {
    const char *data = "{\"a\":\"x&\\\"\"}";
    pstrtmpl_options_t options = { 0 };

    CHECK("{{a|url}} {{ a | hex }}", data, "x%26%22 782622");
    CHECK("{{a|json}} {{a|json|html}}", data, "x&\\\" x&amp;\\&quot;");
    CHECK("{{a|hex|base64|base32}}", "{\"a\":\"\"}", "");
    CHECK("{{&a|html}}", data, "x&amp;&quot;");

    options.encoding = "";
    PF_ASSERT_ALWAYS(
        check_with("{{a}} {{a|html}}", data, "x&\" x&amp;&quot;", &options)
    );
    options.encoding = "json";
    PF_ASSERT_ALWAYS(
        check_with("\"{{a}}\" {{{a}}}", data, "\"x&\\\"\" x&\"", &options)
    );
    return 0;
}

struct partials {
    pstrtmpl_t *items[4];
    const char *names[4];
};

static int find_partial(
    const pstrtmpl_t **out, const pstring_t *name, void *user
) {
    const struct partials *p = user;

    for (int i = 0; i < 4; i++)
        if (p->names[i] && pstrequals(name, p->names[i], 0))
            *out = p->items[i];
    if (pstrequals(name, "fails", 0))
        return PSTRTHROW(PSTRING_EIO, "disk on fire");
    if (pstrequals(name, "broken", 0))
        return pstrtmpl_compile(PSTR("{{#x}}"), NULL) ? 0 : PSTRING_EINVAL;
    return *out ? PSTRING_OK : PSTRING_ENOENT;
}

int test_template_partials(int seed, int rep) {
    struct partials p = {
        .items = {
            pstrtmpl_compile(PSTR("[{{a}}]"), NULL),
            pstrtmpl_compile(
                PSTR("{{v}}{{#c}}({{>tree}}){{/c}}"), NULL
            ),
            pstrtmpl_compile(
                PSTR("1 {{{t}}}\n\n{{#a}}\n{{a}}\n{{/a}}\n  {{>last}}\n"),
                NULL
            ),
            pstrtmpl_compile(PSTR("x\r\n\r\n{{! c }}y{{>item}}\n"), NULL),
        },
        .names = { "item", "tree", "lines", "last" },
    };
    pstrtmpl_options_t options = { .partial = find_partial, .user = &p };

#define PARTIAL(tmpl, json, expected)                                  \
    PF_ASSERT_ALWAYS(check_with((tmpl), (json), (expected), &options))

    PARTIAL("{{>item}}{{> item }}", "{\"a\":1}", "[1][1]");
    PARTIAL("{{>missing}}.", "{}", ".");
    CHECK("{{>item}}.", "{}", ".");
    PARTIAL("{{#l}}{{>item}}{{/l}}", "{\"l\":[{\"a\":1},{\"a\":2}]}", "[1][2]");
    PARTIAL(
        "{{>tree}}",
        "{\"v\":1,\"c\":[{\"v\":2,\"c\":null},{\"v\":3,\"c\":[{\"v\":4,"
        "\"c\":[]}]}]}",
        "1(2)(3(4))"
    );

    /* each line of the partial is indented, but not those of values, and an
       empty line gets no spaces */
    PARTIAL(
        "<\n  {{>lines}}\n>",
        "{\"a\":7,\"t\":\"p\\nq\"}",
        "<\n  1 p\nq\n\n  7\n    x\r\n\r\n    y[7]\n>"
    );
    PARTIAL("- {{>last}}-", "{\"a\":7}", "- x\r\n\r\ny[7]\n-");
#undef PARTIAL

    pstrtmpl_t *t = pstrtmpl_compile(PSTR("a{{>fails}}"), NULL);
    pstring_t out = { 0 };
    PF_ASSERT_ALWAYS_EQ(
        pstrtmpl_render_buffer(t, NULL, &options, &out), PSTRING_EIO
    );
    PF_ASSERT_ALWAYS_EQ(strcmp(pstrtmpl_last_error(), "disk on fire"), 0);
    pstrtmpl_free(t);

    t = pstrtmpl_compile(PSTR("a{{>broken}}"), NULL);
    PF_ASSERT_ALWAYS_EQ(
        pstrtmpl_render_buffer(t, NULL, &options, &out), PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS(strstr(pstrtmpl_last_error(), "'x' is not closed"));
    PF_ASSERT_ALWAYS_EQ(pstrlen(&out), 0);
    pstrtmpl_free(t);
    pstrfree(&out);

    for (int i = 0; i < 4; i++)
        pstrtmpl_free(p.items[i]);
    return 0;
}

int test_template_syntax_errors(int seed, int rep) {
    static const struct {
        const char *src;
        int code;
        const char *message;
    } cases[] = {
        { "a\n{{b", PSTRING_EINVAL, "tag is not closed at line 2" },
        { "{{{b}}", PSTRING_EINVAL, "tag is not closed at line 1" },
        { "{{", PSTRING_EINVAL, "tag is not closed at line 1" },
        { "{{}}", PSTRING_EINVAL, "tag without a name at line 1" },
        { "{{# }}", PSTRING_EINVAL, "tag without a name at line 1" },
        { "\n{{#a}}\n", PSTRING_EINVAL, "section 'a' is not closed at line 2" },
        { "{{/a}}", PSTRING_EINVAL, "'a' closes no section at line 1" },
        { "{{#a}}\n{{/b}}",
          PSTRING_EINVAL,
          "'b' closes the section 'a' at line 2" },
        { "{{#if x}}",
          PSTRING_EINVAL,
          "whitespace in the name 'if x' at line 1" },
        { "{{a..b}}", PSTRING_EINVAL, "invalid name 'a..b' at line 1" },
        { "{{.a}}", PSTRING_EINVAL, "invalid name '.a' at line 1" },
        { "{{#a|url}}",
          PSTRING_EINVAL,
          "encoding of the section 'a' at line 1" },
        { "{{>}}", PSTRING_EINVAL, "invalid name of a partial at line 1" },
        { "{{=x=}}", PSTRING_EINVAL, "invalid delimiters at line 1" },
        { "{{==}}", PSTRING_EINVAL, "invalid delimiters at line 1" },
        { "{{=}}", PSTRING_EINVAL, "tag is not closed at line 1" },
        { "{{a|nope}}", PSTRING_ENOSYS, "unknown encoding 'nope' at line 1" },
        { "{{a|}}", PSTRING_ENOSYS, "unknown encoding '' at line 1" },
        /* the null terminator of an encoding replaces the line feed */
        { "{{a|url\n}}\n{{", PSTRING_EINVAL, "tag is not closed at line 3" },
    };

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        pstring_t src;
        volatile int caught = 0;
        pstrwrap(&src, (char *)cases[i].src, 0, 0);

        PF_ASSERT_ALWAYS_NULL(pstrtmpl_compile(&src, NULL));
        if (strcmp(pstrtmpl_last_error(), cases[i].message) != 0) {
            fprintf(stderr, "%s: %s\n", cases[i].src, pstrtmpl_last_error());
            return 1;
        }

        PF_TRY(pf_exception_thread_stack(), PSTRING_EXCEPTION, 0) {
            pstrtmpl_compile(&src, NULL);
        }
        PF_CATCH(e) {
            caught = e->code == cases[i].code
                && strcmp(e->msg, cases[i].message) == 0;
        }
        PF_TRY_END;
        PF_ASSERT_ALWAYS(caught);
    }

    PF_ASSERT_ALWAYS_NULL(pstrtmpl_compile(NULL, NULL));
    pstrtmpl_free(NULL);
    return 0;
}

static int render_error(const char *tmpl, const pstrobj_t *data, int strict) {
    pstrtmpl_options_t options = { .strict = strict };
    pstring_t src, out = { 0 };
    pstrwrap(&src, (char *)tmpl, 0, 0);
    pstrcats(&out, "kept", 0);

    pstrtmpl_t *t = pstrtmpl_compile(&src, NULL);
    PF_ASSERT_ALWAYS_NOT_NULL(t);
    int rc = pstrtmpl_render_buffer(t, data, &options, &out);
    PF_ASSERT_ALWAYS(rc == 0 || pstrequals(&out, "kept", 0));

    pstrtmpl_free(t);
    pstrfree(&out);
    return rc;
}

int test_template_render_errors(int seed, int rep) {
    pstrobj_t *data = pstrobj_from_buffer(
        "json", PSTR("{\"l\":[1],\"n\":null}"), NULL
    );
    PF_ASSERT_ALWAYS_NOT_NULL(data);

    PF_ASSERT_ALWAYS_EQ(render_error("a\n{{x}}", data, 0), 0);
    PF_ASSERT_ALWAYS_EQ(render_error("a\n{{x}}", data, 1), PSTRING_ENOENT);
    PF_ASSERT_ALWAYS_EQ(
        strcmp(pstrtmpl_last_error(), "no value for 'x' at line 2"), 0
    );
    PF_ASSERT_ALWAYS_EQ(render_error("{{>x}}", data, 1), PSTRING_ENOENT);
    PF_ASSERT_ALWAYS_EQ(render_error("{{#x}}{{/x}}{{n}}", data, 1), 0);
    PF_ASSERT_ALWAYS_EQ(render_error("a{{l}}", data, 0), PSTRING_EOBJECT);
    PF_ASSERT_ALWAYS_EQ(render_error("a{{.}}", data, 0), PSTRING_EOBJECT);
    PF_ASSERT_ALWAYS_EQ(render_error("{{.}}{{x}}{{#x}}{{/x}}", NULL, 0), 0);

    pstrtmpl_t *t = pstrtmpl_compile(PSTR("{{l.x}}{{#l}}{{.}}{{/l}}"), NULL);
    pstrtmpl_options_t options = { .encoding = "nope" };
    pstring_t out = { 0 }, constant = PSTRWRAP("x");
    PF_ASSERT_ALWAYS_EQ(
        pstrtmpl_render_buffer(t, data, &options, &out), PSTRING_ENOSYS
    );
    PF_ASSERT_ALWAYS_EQ(
        pstrtmpl_render_buffer(t, data, NULL, &constant), PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS_EQ(
        pstrtmpl_render_buffer(NULL, data, NULL, &out), PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS_EQ(pstrtmpl_render(t, data, NULL, NULL), PSTRING_EINVAL);

    pstrtmpl_free(t);
    pstrfree(&out);
    pstrobj_free(data);
    return 0;
}

static int self_partial(
    const pstrtmpl_t **out, const pstring_t *name, void *user
) {
    *out = *(pstrtmpl_t **)user;
    return PSTRING_OK;
}

static int positive_partial(
    const pstrtmpl_t **out, const pstring_t *name, void *user
) {
    return 1;
}

static int positive_encoding(pstring_t *dst, const pstring_t *src) { return 1; }

/* The result of `a || b` is 1 on failure, which isn't an error code. */
int test_template_positive(int seed, int rep) {
    pstrtmpl_t *t = pstrtmpl_compile(PSTR("a{{>x}}b"), NULL);
    pstrtmpl_options_t options = { .partial = positive_partial };
    pstring_t out = { 0 };

    PF_ASSERT_ALWAYS_EQ(
        pstrtmpl_render_buffer(t, NULL, &options, &out), PSTRING_EINVAL
    );
    PF_ASSERT_ALWAYS_EQ(pstrlen(&out), 0);

    PF_ASSERT_ALWAYS_EQ(
        pstrenc_register("positive", positive_encoding, NULL), 0
    );
    PF_ASSERT_ALWAYS_NULL(pstrtmpl_compile(PSTR("{{a|positive}}"), NULL));

    pstrtmpl_free(t);
    pstrfree(&out);
    return 0;
}

int test_template_depth(int seed, int rep) {
    pstrtmpl_t *t = pstrtmpl_compile(PSTR("a{{>self}}"), NULL);
    pstrtmpl_options_t options = { .partial = self_partial, .user = &t };
    pstring_t src = { 0 }, out = { 0 };

    PF_ASSERT_ALWAYS_EQ(
        pstrtmpl_render_buffer(t, NULL, &options, &out), PSTRING_ERANGE
    );
    pstrtmpl_free(t);

    for (int i = 0; i < 100000; i++)
        PF_ASSERT_ALWAYS_EQ(pstrcats(&src, "{{^a}}", 0), 0);
    for (int i = 0; i < 100000; i++)
        PF_ASSERT_ALWAYS_EQ(pstrcats(&src, "{{/a}}", 0), 0);
    t = pstrtmpl_compile(&src, NULL);
    PF_ASSERT_ALWAYS_NOT_NULL(t);
    PF_ASSERT_ALWAYS_EQ(
        pstrtmpl_render_buffer(t, NULL, NULL, &out), PSTRING_ERANGE
    );

    pstrtmpl_free(t);
    pstrfree(&src);
    pstrfree(&out);
    return 0;
}

int test_template_types(int seed, int rep) {
    pstrobj_t *data = pstrobj_from_buffer(
        "toml", PSTR("d = 1979-05-27\nf = [inf, -inf, nan, 2.0, 0.1]\n"), NULL
    );
    pstrtmpl_t *t = pstrtmpl_compile(PSTR("{{d}}{{#f}} {{.}}{{/f}}"), NULL);
    pstring_t out = { 0 };

    PF_ASSERT_ALWAYS_NOT_NULL(data);
    PF_ASSERT_ALWAYS_EQ(pstrtmpl_render_buffer(t, data, NULL, &out), 0);
    PF_ASSERT_ALWAYS(pstrequals(&out, "1979-05-27 inf -inf nan 2.0 0.1", 0));

    PF_ASSERT_ALWAYS_EQ(
        pstrobj_set_pointer(pstrobj_dict_puts(data, "d", 0), &out), 0
    );
    PF_ASSERT_ALWAYS_EQ(
        pstrtmpl_render_buffer(t, data, NULL, &out), PSTRING_EOBJECT
    );

    pstrtmpl_free(t);
    pstrobj_free(data);
    pstrfree(&out);
    return 0;
}

struct counting {
    allocator_t base;
    long live;
    int left; /* allocations before they fail */
};

static void *count_alloc(
    allocator_t *self, void *ptr, size_t old, size_t size, size_t zalign
) {
    struct counting *c = (struct counting *)self;

    if (size == 0) {
        c->live -= (long)old;
        free(ptr);
        return NULL;
    }
    if (c->left-- <= 0)
        return NULL;

    void *res = ptr ? realloc(ptr, size) : calloc(1, size);
    if (res)
        c->live += (long)size - (ptr ? (long)old : 0);
    return res;
}

int test_template_memory(int seed, int rep) {
    struct counting c = { .base = { count_alloc } };
    pstring_t src = { 0 };
    int fails = 0;

    for (int i = 0; i < 40; i++)
        PF_ASSERT_ALWAYS_EQ(pstrcats(&src, "{{a.b|url}}x", 0), 0);

    for (;; fails++) {
        c.left = fails;
        pstrtmpl_t *t = pstrtmpl_compile(&src, &c.base);
        if (t) {
            pstrtmpl_free(t);
            break;
        }
        PF_ASSERT_ALWAYS_EQ(strcmp(pstrtmpl_last_error(), "out of memory"), 0);
        PF_ASSERT_ALWAYS_EQ(c.live, 0);
    }

    PF_ASSERT_ALWAYS(fails >= 4);
    PF_ASSERT_ALWAYS_EQ(c.live, 0);
    pstrfree(&src);
    return 0;
}

const pf_test_t suite_template[] = {
    { test_template_values, "/pstring/template/values" },
    { test_template_sections, "/pstring/template/sections" },
    { test_template_position, "/pstring/template/position" },
    { test_template_lines, "/pstring/template/lines" },
    { test_template_delimiters, "/pstring/template/delimiters" },
    { test_template_encodings, "/pstring/template/encodings" },
    { test_template_partials, "/pstring/template/partials" },
    { test_template_syntax_errors, "/pstring/template/syntax_errors" },
    { test_template_render_errors, "/pstring/template/render_errors" },
    { test_template_depth, "/pstring/template/depth" },
    { test_template_positive, "/pstring/template/positive" },
    { test_template_types, "/pstring/template/types" },
    { test_template_memory, "/pstring/template/memory" },
    { 0 },
};
