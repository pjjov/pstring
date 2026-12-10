/*  pstring - fully-featured string library for C

    Copyright 2025-2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include <cpolyfill/assert.h>
#include <cpolyfill/io.h>
#include <cpolyfill/test.h>

#include <pstring/object.h>
#include <pstring/pstring.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

int test_object_scalars(int seed, int rep) {
    pstrobj_t *obj = pstrobj_new(NULL);
    int status;

    PF_ASSERT_ALWAYS_NOT_NULL(obj);
    PF_ASSERT_ALWAYS(obj->type == PSTROBJ_NULL);

    PF_ASSERT_ALWAYS_EQ(pstrobj_set_bool(obj, 1), 0);
    PF_ASSERT_ALWAYS(obj->type == PSTROBJ_BOOL);
    status = 0;
    PF_ASSERT_ALWAYS(1 == pstrobj_expect_bool(obj, &status));
    PF_ASSERT_ALWAYS(status == 0);

    PF_ASSERT_ALWAYS_EQ(pstrobj_set_int(obj, 42), 0);
    PF_ASSERT_ALWAYS(obj->type == PSTROBJ_LONG);
    status = 0;
    PF_ASSERT_ALWAYS(42 == pstrobj_expect_long(obj, &status));
    PF_ASSERT_ALWAYS(status == 0);
    status = 0;
    PF_ASSERT_ALWAYS(42 == pstrobj_expect_int(obj, &status));

    PF_ASSERT_ALWAYS_EQ(pstrobj_set_double(obj, 3.5), 0);
    PF_ASSERT_ALWAYS(obj->type == PSTROBJ_DOUBLE);
    status = 0;
    PF_ASSERT_ALWAYS(3.5 == pstrobj_expect_double(obj, &status));
    PF_ASSERT_ALWAYS(status == 0);

    /* long can be read back as double, but not vice versa */
    PF_ASSERT_ALWAYS_EQ(pstrobj_set_long(obj, 7), 0);
    status = 0;
    PF_ASSERT_ALWAYS(7.0 == pstrobj_expect_double(obj, &status));
    PF_ASSERT_ALWAYS(status == 0);

    PF_ASSERT_ALWAYS_EQ(pstrobj_set_null(obj), 0);
    PF_ASSERT_ALWAYS(obj->type == PSTROBJ_NULL);
    status = 0;
    pstrobj_expect_null(obj, &status);
    PF_ASSERT_ALWAYS(status == 0);

    /* type mismatch reports an error */
    PF_ASSERT_ALWAYS_EQ(pstrobj_set_int(obj, 1), 0);
    status = 0;
    pstrobj_expect_bool(obj, &status);
    PF_ASSERT_ALWAYS(status != 0);

    pstrobj_free(obj);
    return 0;
}

int test_object_defaults(int seed, int rep) {
    pstrobj_t *obj = pstrobj_new(NULL);

    PF_ASSERT_ALWAYS(9 == pstrobj_get_int(obj, 9));
    PF_ASSERT_ALWAYS(9 == pstrobj_get_long(obj, 9));

    pstrobj_set_int(obj, 5);
    PF_ASSERT_ALWAYS(5 == pstrobj_get_int(obj, 9));

    pstrobj_free(obj);
    return 0;
}

int test_object_string(int seed, int rep) {
    pstrobj_t *obj = pstrobj_new(NULL);
    int status;

    PF_ASSERT_ALWAYS_EQ(pstrobj_copy_string(obj, "hello", 5), 0);
    PF_ASSERT_ALWAYS(obj->type == PSTROBJ_STRING);
    status = 0;
    PF_ASSERT_ALWAYS(0 == strcmp("hello", pstrobj_expect_string(obj, &status)));
    PF_ASSERT_ALWAYS(status == 0);

    PF_ASSERT_ALWAYS_EQ(pstrobj_copy_pstring(obj, PSTR("world")), 0);
    status = 0;
    PF_ASSERT_ALWAYS(0 == strcmp("world", pstrobj_expect_string(obj, &status)));

    pstrobj_free(obj);
    return 0;
}

int test_object_list(int seed, int rep) {
    pstrobj_t *list = pstrobj_new(NULL);
    PF_ASSERT_ALWAYS_EQ(pstrobj_set_list(list), 0);

    pstrobj_t *a = pstrobj_new(NULL);
    pstrobj_set_int(a, 1);
    pstrobj_t *b = pstrobj_new(NULL);
    pstrobj_set_int(b, 2);
    pstrobj_t *c = pstrobj_new(NULL);
    pstrobj_set_int(c, 3);

    PF_ASSERT_ALWAYS_EQ(pstrobj_list_insert(list, a, 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrobj_list_insert(list, c, 1), 0);
    PF_ASSERT_ALWAYS_EQ(pstrobj_list_insert(list, b, 1), 0);

    int status = 0;
    int i = 0;
    pstrobj_t *child;
    long expected[] = { 1, 2, 3 };
    PSTROBJ_FOREACH(list, child) {
        PF_ASSERT_ALWAYS(expected[i++] == pstrobj_expect_long(child, &status));
    }
    PF_ASSERT_ALWAYS(i == 3);

    pstrobj_t *removed = pstrobj_list_remove(list, 1);
    PF_ASSERT_ALWAYS_NOT_NULL(removed);
    status = 0;
    PF_ASSERT_ALWAYS(2 == pstrobj_expect_long(removed, &status));
    pstrobj_free(removed);

    i = 0;
    long expected2[] = { 1, 3 };
    PSTROBJ_FOREACH(list, child) {
        PF_ASSERT_ALWAYS(expected2[i++] == pstrobj_expect_long(child, &status));
    }
    PF_ASSERT_ALWAYS(i == 2);

    pstrobj_free(list);
    return 0;
}

int test_object_dict(int seed, int rep) {
    pstrobj_t *dict = pstrobj_new(NULL);
    PF_ASSERT_ALWAYS_EQ(pstrobj_set_dict(dict), 0);

    pstrobj_t *x = pstrobj_new(NULL);
    pstrobj_copy_key(x, PSTR("x"));
    pstrobj_set_int(x, 1);

    pstrobj_t *y = pstrobj_new(NULL);
    pstrobj_copy_key(y, PSTR("y"));
    pstrobj_set_int(y, 2);

    PF_ASSERT_ALWAYS_EQ(pstrobj_dict_insert(dict, x), 0);
    PF_ASSERT_ALWAYS_EQ(pstrobj_dict_insert(dict, y), 0);

    PF_ASSERT_ALWAYS(PSTRING_EEXIST == pstrobj_dict_insert(dict, y));

    pstrobj_t *found = pstrobj_dict_gets(dict, "x", 1);
    PF_ASSERT_ALWAYS_NOT_NULL(found);
    int status = 0;
    PF_ASSERT_ALWAYS(1 == pstrobj_expect_long(found, &status));

    PF_ASSERT_ALWAYS_NULL(pstrobj_dict_gets(dict, "z", 1));

    pstrobj_t *removed = pstrobj_dict_remove(dict, "y", 1);
    PF_ASSERT_ALWAYS_NOT_NULL(removed);
    pstrobj_free(removed);
    PF_ASSERT_ALWAYS_NULL(pstrobj_dict_gets(dict, "y", 1));

    pstrobj_free(dict);
    return 0;
}

int test_object_query(int seed, int rep) {
    pstring_t src = PSTRWRAP(
        "{\"a\":1,\"b\":{\"c\":[10,20,30]},\"d\":\"hello\"}"
    );
    pstrobj_t *obj = pstrobj_from_buffer("json", &src, NULL);
    PF_ASSERT_ALWAYS_NOT_NULL(obj);

    int status = 0;
    PF_ASSERT_ALWAYS(1 == pstrobj_query_long(obj, "/a", &status));
    PF_ASSERT_ALWAYS(status == 0);

    status = 0;
    PF_ASSERT_ALWAYS(20 == pstrobj_query_long(obj, "/b/c/1", &status));
    PF_ASSERT_ALWAYS(status == 0);

    status = 0;
    PF_ASSERT_ALWAYS(30 == pstrobj_query_long(obj, "/b/c/-", &status));
    PF_ASSERT_ALWAYS(status == 0);

    status = 0;
    const char *s = pstrobj_query_string(obj, "/d", &status);
    PF_ASSERT_ALWAYS(status == 0);
    PF_ASSERT_ALWAYS(0 == strcmp(s, "hello"));

    PF_ASSERT_ALWAYS_NULL(pstrobj_query(obj, "/nonexistent"));

    pstrobj_free(obj);
    return 0;
}

int test_object_json_roundtrip(int seed, int rep) {
    pstring_t src = PSTRWRAP(
        "{\"i\":13,\"f\":2.5,\"s\":\"hi\",\"b\":true,\"n\":null,"
        "\"l\":[1,2,3]}"
    );
    pstrobj_t *obj = pstrobj_from_buffer("json", &src, NULL);
    PF_ASSERT_ALWAYS_NOT_NULL(obj);

    pstring_t out = { 0 };
    PF_ASSERT_ALWAYS_EQ(pstrobj_to_buffer(obj, "json", &out), 0);
    PF_ASSERT_ALWAYS(pstrlen(&out) > 0);

    pstrobj_t *reparsed = pstrobj_from_buffer("json", &out, NULL);
    PF_ASSERT_ALWAYS_NOT_NULL(reparsed);

    int status = 0;
    PF_ASSERT_ALWAYS(13 == pstrobj_query_long(reparsed, "/i", &status));
    status = 0;
    PF_ASSERT_ALWAYS(1 == pstrobj_query_bool(reparsed, "/b", &status));

    pstrfree(&out);
    pstrobj_free(obj);
    pstrobj_free(reparsed);
    return 0;
}

int test_object_xml_roundtrip(int seed, int rep) {
    pstring_t src = PSTRWRAP("{\"name\":\"Ann\",\"age\":30}");
    pstrobj_t *obj = pstrobj_from_buffer("json", &src, NULL);
    PF_ASSERT_ALWAYS_NOT_NULL(obj);

    pstring_t xml = { 0 };
    PF_ASSERT_ALWAYS_EQ(pstrobj_to_buffer(obj, "xml", &xml), 0);
    PF_ASSERT_ALWAYS(pstrlen(&xml) > 0);
    PF_ASSERT_ALWAYS_NOT_NULL(pstrstr(&xml, &PSTRWRAP("name")));
    PF_ASSERT_ALWAYS_NOT_NULL(pstrstr(&xml, &PSTRWRAP("Ann")));

    pstrobj_t *reparsed = pstrobj_from_buffer("xml", &xml, NULL);
    PF_ASSERT_ALWAYS_NOT_NULL(reparsed);

    int status = 0;
    const char *name = pstrobj_query_string(reparsed, "/name", &status);
    PF_ASSERT_ALWAYS(status == 0);
    PF_ASSERT_ALWAYS(0 == strcmp(name, "Ann"));

    pstrfree(&xml);
    pstrobj_free(obj);
    pstrobj_free(reparsed);
    return 0;
}

int test_object_errors(int seed, int rep) {
    PF_ASSERT_ALWAYS(PSTRTHROW_EINVAL == pstrobj_set_bool(NULL, 1));
    PF_ASSERT_ALWAYS(PSTRTHROW_EINVAL == pstrobj_list_insert(NULL, NULL, 0));
    PF_ASSERT_ALWAYS_NULL(pstrobj_list_remove(NULL, 0));
    PF_ASSERT_ALWAYS(PSTRTHROW_EINVAL == pstrobj_dict_insert(NULL, NULL));
    PF_ASSERT_ALWAYS_NULL(pstrobj_dict_get(NULL, NULL));

    pstrobj_t *not_a_dict = pstrobj_new(NULL);
    pstrobj_set_int(not_a_dict, 1);
    pstrobj_t *item = pstrobj_new(NULL);
    PF_ASSERT_ALWAYS(
        PSTRTHROW_EOBJECT == pstrobj_list_insert(not_a_dict, item, 0)
    );

    pstrobj_free(item);
    pstrobj_free(not_a_dict);
    return 0;
}

static pstrobj_t *new_long(long value) {
    pstrobj_t *obj = pstrobj_new(NULL);
    pstrobj_set_long(obj, value);
    return obj;
}

static pstrobj_t *new_keyed(const char *key, long value) {
    pstrobj_t *obj = new_long(value);
    pstrobj_copy_keys(obj, key, 0);
    return obj;
}

int test_object_order(int seed, int rep) {
    pstring_t src = PSTRWRAP("{\"a\":1,\"b\":2,\"c\":[1,2,3]}");
    pstrobj_t *obj = pstrobj_from_buffer("json", &src, NULL);
    PF_ASSERT_ALWAYS_NOT_NULL(obj);

    pstring_t out = { 0 };
    PF_ASSERT_ALWAYS_EQ(pstrobj_to_buffer(obj, "json", &out), 0);
    PF_ASSERT_ALWAYS(pstrequal(&out, &src));

    pstrfree(&out);
    pstrobj_free(obj);
    return 0;
}

int test_object_ownership(int seed, int rep) {
    pstrobj_t *list = pstrobj_new(NULL);
    pstrobj_set_list(list);

    pstrobj_t *a = new_long(1), *b = new_long(2), *c = new_long(3);
    PF_ASSERT_ALWAYS_EQ(pstrobj_list_insert(list, a, 0), 0);
    PF_ASSERT_ALWAYS_EQ(pstrobj_list_insert(list, b, 1), 0);
    PF_ASSERT_ALWAYS_EQ(pstrobj_list_insert(list, c, 2), 0);
    PF_ASSERT_ALWAYS(b->parent == list);

    /* an attached item can't be inserted twice, nor can an ancestor */
    PF_ASSERT_ALWAYS_EQ(pstrobj_list_insert(list, b, 0), PSTRING_EINVAL);
    pstrobj_t *inner = pstrobj_new(NULL);
    pstrobj_set_list(inner);
    PF_ASSERT_ALWAYS_EQ(pstrobj_list_insert(list, inner, 3), 0);
    PF_ASSERT_ALWAYS_EQ(pstrobj_list_insert(inner, list, 0), PSTRING_EINVAL);
    pstrobj_t *spare = new_long(0);
    PF_ASSERT_ALWAYS_EQ(pstrobj_list_insert(list, spare, 9), PSTRING_ERANGE);
    pstrobj_free(spare);

    /* freeing an attached item detaches only that item */
    pstrobj_free(b);
    PF_ASSERT_ALWAYS(list->child == a && a->next == c && c->prev == a);
    PF_ASSERT_ALWAYS(list->as.container.count == 3);

    /* changing the type releases the items */
    PF_ASSERT_ALWAYS_EQ(pstrobj_set_long(list, 5), 0);
    PF_ASSERT_ALWAYS_NULL(list->child);
    PF_ASSERT_ALWAYS_EQ(pstrobj_set_list(list), 0);
    PF_ASSERT_ALWAYS(list->as.container.count == 0);

    pstrobj_free(list);
    return 0;
}

int test_object_deep(int seed, int rep) {
    /* built from the leaf up, so every insert is into a detached list */
    pstrobj_t *root = pstrobj_new(NULL);

    for (int i = 0; i < 200000; i++) {
        pstrobj_t *parent = pstrobj_new(NULL);
        pstrobj_set_list(parent);
        PF_ASSERT_ALWAYS_EQ(pstrobj_list_insert(parent, root, 0), 0);
        root = parent;
    }

    pstrobj_free(root);
    return 0;
}

int test_object_numbers(int seed, int rep) {
    pstrobj_t *obj = pstrobj_new(NULL);
    int status;

    pstrobj_set_int64(obj, INT64_MAX);
    status = 0;
    PF_ASSERT_ALWAYS(INT64_MAX == pstrobj_expect_int64(obj, &status));
    PF_ASSERT_ALWAYS(status == 0);
    pstrobj_expect_int(obj, &status);
    PF_ASSERT_ALWAYS(status == PSTRING_ERANGE);

    pstrobj_set_double(obj, 4.0);
    status = 0;
    PF_ASSERT_ALWAYS(4 == pstrobj_expect_long(obj, &status));
    PF_ASSERT_ALWAYS(status == 0);

    pstrobj_set_double(obj, 4.5);
    pstrobj_expect_long(obj, &status);
    PF_ASSERT_ALWAYS(status == PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(7 == pstrobj_get_int(obj, 7));

    pstrobj_set_double(obj, 1e300);
    status = 0;
    pstrobj_expect_int64(obj, &status);
    PF_ASSERT_ALWAYS(status == PSTRING_ERANGE);

    pstrobj_free(obj);
    return 0;
}

int test_object_rename(int seed, int rep) {
    pstrobj_t *dict = pstrobj_new(NULL);
    pstrobj_set_dict(dict);

    pstrobj_t *x = new_keyed("x", 1);
    PF_ASSERT_ALWAYS_EQ(pstrobj_dict_insert(dict, x), 0);
    PF_ASSERT_ALWAYS_EQ(pstrobj_dict_insert(dict, new_keyed("y", 2)), 0);

    PF_ASSERT_ALWAYS_EQ(pstrobj_copy_keys(x, "y", 0), PSTRING_EEXIST);
    PF_ASSERT_ALWAYS(pstrequals(x->key, "x", 0));
    PF_ASSERT_ALWAYS_EQ(pstrobj_copy_keys(x, "z", 0), 0);
    PF_ASSERT_ALWAYS(x == pstrobj_dict_gets(dict, "z", 0));
    PF_ASSERT_ALWAYS_NULL(pstrobj_dict_gets(dict, "x", 0));

    pstrobj_free(dict);
    return 0;
}

int test_object_index(int seed, int rep) {
    pstrobj_t *dict = pstrobj_new(NULL);
    pstrobj_set_dict(dict);
    char key[32];

    for (int i = 0; i < 1000; i++) {
        snprintf(key, sizeof(key), "key%d", i);
        PF_ASSERT_ALWAYS_EQ(pstrobj_dict_insert(dict, new_keyed(key, i)), 0);
    }

    pstrobj_t *dup = new_keyed("key500", 0);
    PF_ASSERT_ALWAYS_EQ(pstrobj_dict_insert(dict, dup), PSTRING_EEXIST);
    pstrobj_free(dup);

    for (int i = 0; i < 1000; i += 2) {
        snprintf(key, sizeof(key), "key%d", i);
        PF_ASSERT_ALWAYS_EQ(pstrobj_dict_free(dict, key, 0), 0);
    }

    /* renaming keeps the index in step */
    pstrobj_t *item = pstrobj_dict_gets(dict, "key1", 0);
    PF_ASSERT_ALWAYS_EQ(pstrobj_copy_keys(item, "renamed", 0), 0);
    PF_ASSERT_ALWAYS(item == pstrobj_dict_gets(dict, "renamed", 0));
    PF_ASSERT_ALWAYS_EQ(pstrobj_copy_keys(item, "key3", 0), PSTRING_EEXIST);

    for (int i = 3; i < 1000; i++) {
        snprintf(key, sizeof(key), "key%d", i);
        pstrobj_t *found = pstrobj_dict_gets(dict, key, 0);

        if (i % 2 == 0) {
            PF_ASSERT_ALWAYS_NULL(found);
        } else {
            PF_ASSERT_ALWAYS_NOT_NULL(found);
            PF_ASSERT_ALWAYS(i == pstrobj_get_int(found, -1));
        }
    }

    /* the index survives emptying and refilling */
    while (dict->child)
        pstrobj_free(dict->child);
    for (int i = 0; i < 20; i++) {
        snprintf(key, sizeof(key), "k%d", i);
        PF_ASSERT_ALWAYS_EQ(pstrobj_dict_insert(dict, new_keyed(key, i)), 0);
    }
    PF_ASSERT_ALWAYS(
        19 == pstrobj_get_int(pstrobj_dict_gets(dict, "k19", 0), -1)
    );

    pstrobj_free(dict);
    return 0;
}

static int json_roundtrips(const char *text) {
    pstring_t src, out = { 0 };
    pstrwrap(&src, (char *)text, 0, 0);

    pstrobj_t *obj = pstrobj_from_buffer("json", &src, NULL);
    if (!obj)
        return 0;

    int same = 0 == pstrobj_to_buffer(obj, "json", &out)
        && pstrequal(&out, &src);
    pstrfree(&out);
    pstrobj_free(obj);
    return same;
}

static int json_loads(const char *text) {
    pstring_t src;
    pstrwrap(&src, (char *)text, 0, 0);

    pstrobj_t *obj = pstrobj_from_buffer("json", &src, NULL);
    pstrobj_free(obj);
    return obj != NULL;
}

int test_object_json_syntax(int seed, int rep) {
    PF_ASSERT_ALWAYS(json_roundtrips("123"));
    PF_ASSERT_ALWAYS(json_roundtrips("-0.5"));
    PF_ASSERT_ALWAYS(json_roundtrips("[0.1,1.0,1e+100,-7]"));
    PF_ASSERT_ALWAYS(json_roundtrips("{\"a\":{},\"b\":[],\"c\":\"\"}"));
    PF_ASSERT_ALWAYS(json_roundtrips("\"tab\\tquote\\\"\""));
    PF_ASSERT_ALWAYS(json_loads(" { \"a\" : [ 1 , 2 ] } \n"));

    PF_ASSERT_ALWAYS(!json_loads(""));
    PF_ASSERT_ALWAYS(!json_loads("[1-2]"));
    PF_ASSERT_ALWAYS(!json_loads("[01]"));
    PF_ASSERT_ALWAYS(!json_loads("[1.]"));
    PF_ASSERT_ALWAYS(!json_loads("[1] x"));
    PF_ASSERT_ALWAYS(!json_loads("[1,]"));
    PF_ASSERT_ALWAYS(!json_loads("{\"a\":1,}"));
    PF_ASSERT_ALWAYS(!json_loads("{\"a\":1,\"a\":2}"));
    PF_ASSERT_ALWAYS(!json_loads("\"unterminated"));
    PF_ASSERT_ALWAYS(!json_loads("tru"));
    PF_ASSERT_ALWAYS(!json_loads("\"raw\nnewline\""));
    return 0;
}

int test_object_json_limits(int seed, int rep) {
    pstring_t src = { 0 };
    int status = 0;

    /* strings longer than the read buffer */
    pstrcatc(&src, '"');
    for (int i = 0; i < 10000; i++)
        pstrcatc(&src, 'a' + i % 26);
    pstrcatc(&src, '"');
    pstrobj_t *obj = pstrobj_from_buffer("json", &src, NULL);
    PF_ASSERT_ALWAYS_NOT_NULL(obj);
    PF_ASSERT_ALWAYS(pstrlen(pstrobj_expect_pstring(obj, &status)) == 10000);
    pstrobj_free(obj);

    /* integers up to UINT64_MAX are exact */
    static const char *const large[] = {
        "9223372036854775808",
        "18446744073709551615",
    };
    for (size_t i = 0; i < 2; i++) {
        pstring_t out = { 0 };
        pstrclear(&src);
        pstrcats(&src, large[i], 0);
        obj = pstrobj_from_buffer("json", &src, NULL);
        PF_ASSERT_ALWAYS(obj && obj->type == PSTROBJ_ULONG);
        PF_ASSERT_ALWAYS(
            pstrobj_expect_uint64(obj, &status)
            == (i ? UINT64_MAX : (uint64_t)INT64_MAX + 1)
        );
        PF_ASSERT_ALWAYS_EQ(pstrobj_to_buffer(obj, "json", &out), 0);
        PF_ASSERT_ALWAYS(pstrequal(&out, &src));
        pstrclear(&out);
        PF_ASSERT_ALWAYS_EQ(pstrobj_to_buffer(obj, "xml", &out), 0);
        pstrobj_t *again = pstrobj_from_buffer("xml", &out, NULL);
        PF_ASSERT_ALWAYS(again && pstrobj_equal(obj, again));
        pstrobj_free(again);
        pstrobj_free(obj);
        pstrfree(&out);
    }

    /* and the rest become doubles */
    pstrclear(&src);
    pstrcats(&src, "-9223372036854775809", 0);
    obj = pstrobj_from_buffer("json", &src, NULL);
    PF_ASSERT_ALWAYS(obj && obj->type == PSTROBJ_DOUBLE);
    pstrobj_free(obj);

    pstrclear(&src);
    pstrcats(&src, "99999999999999999999", 0);
    obj = pstrobj_from_buffer("json", &src, NULL);
    PF_ASSERT_ALWAYS(obj && obj->type == PSTROBJ_DOUBLE);
    pstrobj_free(obj);

    /* nesting is limited */
    pstrclear(&src);
    for (int i = 0; i < PSTROBJ_MAX_DEPTH; i++)
        pstrcatc(&src, '[');
    for (int i = 0; i < PSTROBJ_MAX_DEPTH; i++)
        pstrcatc(&src, ']');
    obj = pstrobj_from_buffer("json", &src, NULL);
    PF_ASSERT_ALWAYS_NOT_NULL(obj);
    pstrobj_free(obj);

    pstrinsertc(&src, 0, 1, '[');
    pstrcatc(&src, ']');
    PF_ASSERT_ALWAYS_NULL(pstrobj_from_buffer("json", &src, NULL));

    /* JSON has no NaN */
    obj = pstrobj_new(NULL);
    pstrobj_set_double(obj, 0.0 / 0.0);
    pstrclear(&src);
    PF_ASSERT_ALWAYS_EQ(pstrobj_to_buffer(obj, "json", &src), PSTRING_EDOM);
    pstrobj_free(obj);

    pstrfree(&src);
    return 0;
}

static pstrobj_t *parse(const char *text) {
    pstring_t src;
    pstrwrap(&src, (char *)text, 0, 0);
    return pstrobj_from_buffer("json", &src, NULL);
}

static int saves_as(pstrobj_t *obj, const char *text) {
    pstring_t out = { 0 };
    int same = 0 == pstrobj_to_buffer(obj, "json", &out)
        && pstrequals(&out, text, 0);
    pstrfree(&out);
    return same;
}

int test_object_build(int seed, int rep) {
    pstrobj_t *root = pstrobj_new(NULL);
    pstrobj_set_dict(root);

    PF_ASSERT_ALWAYS_EQ(
        pstrobj_set_int(pstrobj_dict_puts(root, "port", 0), 80), 0
    );
    pstrobj_t *tags = pstrobj_dict_puts(root, "tags", 0);
    PF_ASSERT_ALWAYS_EQ(pstrobj_set_list(tags), 0);
    pstrobj_copy_string(pstrobj_list_add(tags), "a", 0);
    pstrobj_copy_string(pstrobj_list_add(tags), "b", 0);
    PF_ASSERT_ALWAYS_EQ(pstrobj_list_push(tags, new_long(3)), 0);

    /* put returns the existing item */
    PF_ASSERT_ALWAYS(pstrobj_dict_puts(root, "port", 0) == root->child);
    PF_ASSERT_ALWAYS(pstrobj_count(root) == 2);
    PF_ASSERT_ALWAYS(pstrobj_count(tags) == 3);
    PF_ASSERT_ALWAYS(pstrobj_count(root->child) == 0);
    PF_ASSERT_ALWAYS(3 == pstrobj_get_int(pstrobj_list_get(tags, 2), 0));
    PF_ASSERT_ALWAYS_NULL(pstrobj_list_get(tags, 3));
    PF_ASSERT_ALWAYS(saves_as(root, "{\"port\":80,\"tags\":[\"a\",\"b\",3]}"));

    PF_ASSERT_ALWAYS(
        0 == strcmp("b", pstrobj_get_string(pstrobj_list_get(tags, 1), ""))
    );
    PF_ASSERT_ALWAYS(0 == strcmp("-", pstrobj_get_string(root->child, "-")));
    PF_ASSERT_ALWAYS(1 == pstrobj_get_bool(root->child, 1));

    /* detach hands the item to the caller */
    pstrobj_t *port = pstrobj_detach(root->child);
    PF_ASSERT_ALWAYS(port->parent == NULL && pstrobj_count(root) == 1);
    PF_ASSERT_ALWAYS_EQ(pstrobj_dict_insert(root, port), 0);
    PF_ASSERT_ALWAYS(saves_as(root, "{\"tags\":[\"a\",\"b\",3],\"port\":80}"));

    /* pointers are kept but not saved */
    int target = 0;
    pstrobj_set_pointer(port, &target);
    PF_ASSERT_ALWAYS(&target == pstrobj_query_pointer(root, "/port", NULL));
    pstring_t out = { 0 };
    PF_ASSERT_ALWAYS(pstrobj_to_buffer(root, "json", &out) != 0);
    pstrfree(&out);

    pstrobj_free(root);
    return 0;
}

int test_object_query_create(int seed, int rep) {
    pstrobj_t *root = pstrobj_new(NULL);

    PF_ASSERT_ALWAYS_EQ(
        pstrobj_set_int(pstrobj_query_create(root, "/a/b"), 1), 0
    );
    PF_ASSERT_ALWAYS_EQ(pstrobj_set_list(pstrobj_query_create(root, "/l")), 0);
    PF_ASSERT_ALWAYS_EQ(
        pstrobj_set_int(pstrobj_query_create(root, "/l/-"), 2), 0
    );
    PF_ASSERT_ALWAYS_EQ(
        pstrobj_set_int(pstrobj_query_create(root, "/l/1"), 3), 0
    );
    PF_ASSERT_ALWAYS_EQ(
        pstrobj_set_int(pstrobj_query_create(root, "/l/0"), 4), 0
    );
    PF_ASSERT_ALWAYS_EQ(
        pstrobj_set_int(pstrobj_query_create(root, "/~1x~0"), 5), 0
    );
    PF_ASSERT_ALWAYS(
        saves_as(root, "{\"a\":{\"b\":1},\"l\":[4,3],\"\\/x~\":5}")
    );

    PF_ASSERT_ALWAYS_NULL(pstrobj_query_create(root, "/l/5"));
    PF_ASSERT_ALWAYS_NULL(pstrobj_query_create(root, "/a/b/c"));
    PF_ASSERT_ALWAYS_NULL(pstrobj_query_create(root, "no-slash"));
    PF_ASSERT_ALWAYS(root == pstrobj_query_create(root, ""));

    pstrobj_free(root);
    return 0;
}

int test_object_clone_equal(int seed, int rep) {
    pstrobj_t *a = parse("{\"x\":[1,2.5,\"s\",null,true],\"y\":{\"z\":{}}}");
    pstrobj_t *b = parse("{\"y\":{\"z\":{}},\"x\":[1.0,2.5,\"s\",null,true]}");
    PF_ASSERT_ALWAYS(a && b);
    PF_ASSERT_ALWAYS(pstrobj_equal(a, b));

    pstrobj_t *c = pstrobj_clone(a, NULL);
    PF_ASSERT_ALWAYS_NOT_NULL(c);
    PF_ASSERT_ALWAYS(pstrobj_equal(a, c));
    PF_ASSERT_ALWAYS(
        saves_as(c, "{\"x\":[1,2.5,\"s\",null,true],\"y\":{\"z\":{}}}")
    );

    /* the copy is independent */
    pstrobj_set_int(pstrobj_query(c, "/x/0"), 9);
    PF_ASSERT_ALWAYS(!pstrobj_equal(a, c));
    PF_ASSERT_ALWAYS(1 == pstrobj_query_int(a, "/x/0", NULL));

    /* a cloned item keeps its key and can join another dict */
    pstrobj_t *y = pstrobj_clone(pstrobj_query(a, "/y"), NULL);
    PF_ASSERT_ALWAYS(pstrequals(y->key, "y", 0));
    PF_ASSERT_ALWAYS_EQ(pstrobj_dict_insert(c, y), PSTRING_EEXIST);
    pstrobj_copy_keys(y, "w", 0);
    PF_ASSERT_ALWAYS_EQ(pstrobj_dict_insert(c, y), 0);

    pstrobj_t *n1 = new_long(2), *n2 = pstrobj_new(NULL);
    pstrobj_set_double(n2, 2.5);
    PF_ASSERT_ALWAYS(!pstrobj_equal(n1, n2));
    PF_ASSERT_ALWAYS(pstrobj_equal(NULL, NULL));
    PF_ASSERT_ALWAYS(!pstrobj_equal(n1, NULL));

    pstrobj_free(n1);
    pstrobj_free(n2);
    pstrobj_free(a);
    pstrobj_free(b);
    pstrobj_free(c);
    return 0;
}

int test_object_merge(int seed, int rep) {
    /* examples from RFC 7386 */
    pstrobj_t *target = parse(
        "{\"title\":\"Goodbye!\",\"author\":{\"givenName\":\"John\","
        "\"familyName\":\"Doe\"},\"tags\":[\"example\",\"sample\"],"
        "\"content\":\"This will be unchanged\"}"
    );
    pstrobj_t *patch = parse(
        "{\"title\":\"Hello!\",\"phoneNumber\":\"+01-123-456-7890\","
        "\"author\":{\"familyName\":null},\"tags\":[\"example\"]}"
    );
    PF_ASSERT_ALWAYS(target && patch);

    PF_ASSERT_ALWAYS_EQ(pstrobj_merge(target, patch), 0);
    PF_ASSERT_ALWAYS(saves_as(
        target,
        "{\"title\":\"Hello!\",\"author\":{\"givenName\":\"John\"},"
        "\"tags\":[\"example\"],\"content\":\"This will be unchanged\","
        "\"phoneNumber\":\"+01-123-456-7890\"}"
    ));

    /* a non-dict patch replaces the target */
    pstrobj_t *scalar = new_long(7);
    PF_ASSERT_ALWAYS_EQ(pstrobj_merge(target, scalar), 0);
    PF_ASSERT_ALWAYS(saves_as(target, "7"));

    /* a patch from the same tree is refused */
    pstrobj_t *tree = parse("{\"a\":{\"b\":1}}");
    PF_ASSERT_ALWAYS_EQ(
        pstrobj_merge(tree, pstrobj_query(tree, "/a")), PSTRING_EINVAL
    );

    pstrobj_free(tree);
    pstrobj_free(scalar);
    pstrobj_free(target);
    pstrobj_free(patch);
    return 0;
}

static pstrobj_t *parse_xml(const char *text) {
    pstring_t src;
    pstrwrap(&src, (char *)text, 0, 0);
    return pstrobj_from_buffer("xml", &src, NULL);
}

/* Whether the XML `xml` loads as the JSON `json`. */
static int xml_loads_as(const char *xml, const char *json) {
    pstrobj_t *a = parse_xml(xml), *b = parse(json);
    int same = a && b && pstrobj_equal(a, b);
    pstrobj_free(a);
    pstrobj_free(b);
    return same;
}

static int xml_saves_as(pstrobj_t *obj, int indent, const char *text) {
    pstring_t out = { 0 };
    pf_stream_t stream;
    int same = 0;

    if (!pf_stream_pstring(&stream, &out)) {
        same = 0 == pstrobj_save_xml_pretty(obj, &stream, indent)
            && pstrequals(&out, text, 0);
        pf_stream_close(&stream);
    }

    pstrfree(&out);
    return same;
}

int test_object_xml_load(int seed, int rep) {
    PF_ASSERT_ALWAYS(xml_loads_as(
        "<root id=\"7\"><tag>a</tag><tag>b</tag><note "
        "lang='en'>hi</note></root>",
        "{\"@id\":7,\"tag\":[\"a\",\"b\"],\"note\":{\"@lang\":\"en\",\"#text\":"
        "\"hi\"}}"
    ));
    PF_ASSERT_ALWAYS(xml_loads_as(
        "<?xml version=\"1.0\"?>\n<!DOCTYPE r [<!ENTITY x \"y\">]>\n"
        "<!-- c --><r>\n  <a>1</a><!-- inside --><b/>\n</r>\n<!-- end -->",
        "{\"a\":1,\"b\":null}"
    ));
    PF_ASSERT_ALWAYS(
        xml_loads_as("<r><item>1</item><item>x</item></r>", "[1,\"x\"]")
    );
    PF_ASSERT_ALWAYS(xml_loads_as(
        "<r><s>&lt;&#65;&apos;</s><c><![CDATA[a<b&c]]></c><z>007</z><n>-1.5e3</"
        "n></r>",
        "{\"s\":\"<A'\",\"c\":\"a<b&c\",\"z\":\"007\",\"n\":-1500.0}"
    ));
    PF_ASSERT_ALWAYS(xml_loads_as(
        "<r>text <b>1</b> more</r>", "{\"b\":1,\"#text\":\"text  more\"}"
    ));
    PF_ASSERT_ALWAYS(
        xml_loads_as("<r><field key=\"a b\">1</field></r>", "{\"a b\":1}")
    );
    PF_ASSERT_ALWAYS(xml_loads_as("<r>  </r>", "null"));
    PF_ASSERT_ALWAYS(xml_loads_as("<r>true</r>", "true"));

    const char *invalid[] = {
        "<r><!-- x",
        "<r><?x",
        "",
        "text",
        "<r>",
        "<r></s>",
        "<r><a></r></a>",
        "<r a=\"1\" a=\"2\"/>",
        "<r a=1/>",
        "<r/><s/>",
        "<r>&bogus;</r>",
        "<r><![CDATA[x</r>",
        "<r><!-- x</r>",
    };
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
        pstrobj_t *obj = parse_xml(invalid[i]);
        PF_ASSERT_ALWAYS_MSG(obj == NULL, "loaded: %s", invalid[i]);
    }

    pstring_t deep = { 0 };
    for (int i = 0; i <= PSTROBJ_MAX_DEPTH + 1; i++)
        pstrcats(&deep, "<a>", 3);
    PF_ASSERT_ALWAYS_NULL(pstrobj_from_buffer("xml", &deep, NULL));
    pstrfree(&deep);
    return 0;
}

int test_object_xml_save(int seed, int rep) {
    pstrobj_t *obj = parse(
        "{\"@id\":7,\"name\":\"Ann\",\"tags\":[\"a\",2.5],\"none\":null,"
        "\"bad key\":\"it's "
        "<ok>\",\"note\":{\"@lang\":\"en\",\"#text\":\"hi\"}}"
    );
    PF_ASSERT_ALWAYS_NOT_NULL(obj);

    PF_ASSERT_ALWAYS(xml_saves_as(
        obj,
        0,
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?><root "
        "id=\"7\"><name>Ann</name>"
        "<tags><item>a</item><item>2.5</item></tags><none/>"
        "<field key=\"bad key\">it&#39;s &lt;ok&gt;</field>"
        "<note lang=\"en\">hi</note></root>"
    ));

    PF_ASSERT_ALWAYS(xml_saves_as(
        obj,
        2,
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<root id=\"7\">\n"
        "  <name>Ann</name>\n  <tags>\n    <item>a</item>\n    "
        "<item>2.5</item>\n"
        "  </tags>\n  <none/>\n  <field key=\"bad key\">it&#39;s "
        "&lt;ok&gt;</field>\n"
        "  <note lang=\"en\">hi</note>\n</root>\n"
    ));

    /* both forms read back as the same object */
    for (int indent = 0; indent <= 2; indent += 2) {
        pstring_t xml = { 0 };
        pf_stream_t stream;
        PF_ASSERT_ALWAYS_EQ(pf_stream_pstring(&stream, &xml), 0);
        PF_ASSERT_ALWAYS_EQ(pstrobj_save_xml_pretty(obj, &stream, indent), 0);
        pf_stream_close(&stream);

        pstrobj_t *back = pstrobj_from_buffer("xml", &xml, NULL);
        PF_ASSERT_ALWAYS(back && pstrobj_equal(obj, back));
        pstrobj_free(back);
        pstrfree(&xml);
    }

    pstrobj_free(obj);

    /* nested lists and a scalar root */
    obj = parse("[[1,2],[],{\"k\":[true]}]");
    PF_ASSERT_ALWAYS(xml_saves_as(
        obj,
        0,
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?><root><item><item>1</item>"
        "<item>2</item></item><item/><item><k><item>true</item></k></item></"
        "root>"
    ));
    pstrobj_free(obj);

    obj = new_long(5);
    PF_ASSERT_ALWAYS(xml_saves_as(
        obj, 0, "<?xml version=\"1.0\" encoding=\"UTF-8\"?><root>5</root>"
    ));
    pstrobj_free(obj);
    return 0;
}

int test_object_json_pretty(int seed, int rep) {
    pstrobj_t *obj = parse("{\"a\":[1,{}],\"b\":{\"c\":null},\"d\":[]}");
    pstring_t out = { 0 };
    pf_stream_t stream;

    PF_ASSERT_ALWAYS_EQ(pf_stream_pstring(&stream, &out), 0);
    PF_ASSERT_ALWAYS_EQ(pstrobj_save_json_pretty(obj, &stream, 2), 0);
    pf_stream_close(&stream);

    PF_ASSERT_ALWAYS(pstrequals(
        &out,
        "{\n  \"a\": [\n    1,\n    {}\n  ],\n  \"b\": {\n    \"c\": null\n  },"
        "\n  \"d\": []\n}",
        0
    ));

    pstrobj_t *back = pstrobj_from_buffer("json", &out, NULL);
    PF_ASSERT_ALWAYS(back && pstrobj_equal(obj, back));

    pstrobj_free(back);
    pstrobj_free(obj);
    pstrfree(&out);
    return 0;
}

int test_object_uint64(int seed, int rep) {
    pstrobj_t *a = pstrobj_new(NULL), *b = pstrobj_new(NULL);
    int status = 0;

    PF_ASSERT_ALWAYS(a && b);

    /* each number has only one representation */
    PF_ASSERT_ALWAYS_EQ(pstrobj_set_uint64(a, INT64_MAX), 0);
    PF_ASSERT_ALWAYS(a->type == PSTROBJ_LONG);
    PF_ASSERT_ALWAYS(pstrobj_expect_uint64(a, &status) == INT64_MAX);
    PF_ASSERT_ALWAYS_EQ(pstrobj_set_uint64(b, (uint64_t)INT64_MAX + 1), 0);
    PF_ASSERT_ALWAYS(b->type == PSTROBJ_ULONG);
    PF_ASSERT_ALWAYS(!pstrobj_equal(a, b));
    PF_ASSERT_ALWAYS(pstrobj_expect_double(b, &status) == 0x1p63);
    PF_ASSERT_ALWAYS_EQ(status, 0);

    /* equal to the same double, in any order */
    PF_ASSERT_ALWAYS_EQ(pstrobj_set_double(a, 0x1p63), 0);
    PF_ASSERT_ALWAYS(pstrobj_equal(a, b) && pstrobj_equal(b, a));
    PF_ASSERT_ALWAYS(pstrobj_get_uint64(a, 0) == (uint64_t)INT64_MAX + 1);

    PF_ASSERT_ALWAYS_EQ(pstrobj_set_uint64(b, UINT64_MAX), 0);
    PF_ASSERT_ALWAYS(!pstrobj_equal(a, b) && !pstrobj_equal(b, a));
    PF_ASSERT_ALWAYS(*(uint64_t *)pstrobj_query_value(b, "") == UINT64_MAX);
    PF_ASSERT_ALWAYS(pstrobj_query_uint64(b, "", &status) == UINT64_MAX);
    PF_ASSERT_ALWAYS_EQ(status, 0);
    PF_ASSERT_ALWAYS(pstrobj_expect_int64(b, &status) == 0);
    PF_ASSERT_ALWAYS_EQ(status, PSTRING_ERANGE);

    pstrobj_t *copy = pstrobj_clone(b, NULL);
    PF_ASSERT_ALWAYS(copy && pstrobj_equal(copy, b));
    pstrobj_free(copy);

    /* 2^64 rounds up from UINT64_MAX, and is too large */
    PF_ASSERT_ALWAYS_EQ(pstrobj_set_double(a, 0x1p64), 0);
    PF_ASSERT_ALWAYS(!pstrobj_equal(a, b));
    PF_ASSERT_ALWAYS(pstrobj_get_uint64(a, 7) == 7);
    PF_ASSERT_ALWAYS_EQ(pstrobj_set_int(a, -1), 0);
    PF_ASSERT_ALWAYS(pstrobj_get_uint64(a, 7) == 7);
    PF_ASSERT_ALWAYS_EQ(pstrobj_set_double(a, 1.5), 0);
    PF_ASSERT_ALWAYS(pstrobj_get_uint64(a, 7) == 7);
    PF_ASSERT_ALWAYS_EQ(pstrobj_set_null(a), 0);
    PF_ASSERT_ALWAYS(pstrobj_get_uint64(a, 7) == 7);
    PF_ASSERT_ALWAYS_EQ(pstrobj_set_uint64(NULL, UINT64_MAX), PSTRING_EINVAL);

    pstrobj_free(a);
    pstrobj_free(b);
    return 0;
}

int test_object_null(int seed, int rep) {
    pstrobj_t *obj = pstrobj_new(NULL);

    PF_ASSERT_ALWAYS(obj);
    PF_ASSERT_ALWAYS_EQ(pstrobj_copy_string(obj, NULL, 0), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrobj_wrap_string(obj, NULL, 0), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrobj_copy_keys(obj, NULL, 0), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrobj_wrap_keys(obj, NULL, 0), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(obj->type == PSTROBJ_NULL && !obj->key);
    pstrobj_free(obj);
    return 0;
}

static int datetime_roundtrip(const char *in, const char *out) {
    pstrobj_toml_datetime_t v;
    char buf[PSTROBJ_TOML_DATETIME_MAX + 1];
    int len;

    if (pstrobj_toml_datetime_parse(&v, in, 0))
        return 0;
    len = pstrobj_toml_datetime_format(buf, &v);
    return len == (int)strlen(out) && strcmp(buf, out) == 0;
}

int test_object_toml_datetime(int seed, int rep) {
    pstrobj_toml_datetime_t v;
    pstrobj_t *obj = pstrobj_new(NULL);
    int status = 0;

    /* parsing and formatting */
    PF_ASSERT_ALWAYS(
        datetime_roundtrip("1979-05-27T07:32:00Z", "1979-05-27T07:32:00Z")
    );
    PF_ASSERT_ALWAYS(datetime_roundtrip(
        "1979-05-27 00:32:00.999999-07:00", "1979-05-27T00:32:00.999999-07:00"
    ));
    PF_ASSERT_ALWAYS(
        datetime_roundtrip("1979-05-27t07:32:00+00:00", "1979-05-27T07:32:00Z")
    );
    PF_ASSERT_ALWAYS(datetime_roundtrip(
        "1979-05-27T07:32:00.123456789123", "1979-05-27T07:32:00.123456789"
    ));
    PF_ASSERT_ALWAYS(datetime_roundtrip(
        "0000-01-01T00:00:00.5+23:59", "0000-01-01T00:00:00.5+23:59"
    ));
    PF_ASSERT_ALWAYS(datetime_roundtrip("1979-05-27", "1979-05-27"));
    PF_ASSERT_ALWAYS(datetime_roundtrip("07:32", "07:32:00"));
    PF_ASSERT_ALWAYS(datetime_roundtrip("23:59:60.25", "23:59:60.25"));
    PF_ASSERT_ALWAYS(datetime_roundtrip("2024-02-29", "2024-02-29"));
    PF_ASSERT_ALWAYS(datetime_roundtrip(
        "9999-12-31T23:59:59.999999999-23:59",
        "9999-12-31T23:59:59.999999999-23:59"
    ));
    PF_ASSERT_ALWAYS(
        strlen("9999-12-31T23:59:59.999999999-23:59")
        == PSTROBJ_TOML_DATETIME_MAX
    );

    PF_ASSERT_ALWAYS_EQ(
        pstrobj_toml_datetime_parse(&v, "1979-05-27T00:32:00-07:00", 0), 0
    );
    PF_ASSERT_ALWAYS(v.kind == PSTROBJ_TOML_OFFSET_DATETIME);
    PF_ASSERT_ALWAYS(v.year == 1979 && v.month == 5 && v.day == 27);
    PF_ASSERT_ALWAYS(v.hour == 0 && v.minute == 32 && v.offset == -420);
    PF_ASSERT_ALWAYS_EQ(pstrobj_toml_datetime_parse(&v, "07:32:00", 0), 0);
    PF_ASSERT_ALWAYS(v.kind == PSTROBJ_TOML_LOCAL_TIME && v.year == 0);
    PF_ASSERT_ALWAYS_EQ(
        pstrobj_toml_datetime_parse(&v, "1979-05-27T07:32:00", 10), 0
    );
    PF_ASSERT_ALWAYS(v.kind == PSTROBJ_TOML_LOCAL_DATE);

    static const char *const invalid[] = {
        "1979-5-27",
        "1979-05-27T",
        "1979-05-27 ",
        "1979-13-01",
        "2023-02-29",
        "1900-02-29",
        "1979-04-31",
        "1979-05-00",
        "24:00:00",
        "07:60:00",
        "07:32:61",
        "07:32:00.",
        "07:32:00Z",
        "1979-05-27Z",
        "1979-05-27T07:32:00+24:00",
        "1979-05-27T07:32:00+07",
        "1979-05-27T07:32:00 ",
        "+1979-05-27",
        "",
    };
    for (size_t i = 0; i < sizeof(invalid) / sizeof(*invalid); i++)
        PF_ASSERT_ALWAYS_EQ(
            pstrobj_toml_datetime_parse(&v, invalid[i], strlen(invalid[i])),
            PSTRING_EINVAL
        );

    /* setting normalizes the unused fields */
    pstrobj_toml_datetime_t date = { 1979, 5, 27, 7, 32, 0 };
    date.kind = PSTROBJ_TOML_LOCAL_DATE;
    date.offset = 60;
    PF_ASSERT_ALWAYS_EQ(pstrobj_set_toml_datetime(obj, &date), 0);
    PF_ASSERT_ALWAYS(obj->type == PSTROBJ_TOML_DATETIME);
    const pstrobj_toml_datetime_t *got = pstrobj_expect_toml_datetime(
        obj, &status
    );
    PF_ASSERT_ALWAYS(status == 0 && got && got->year == 1979);
    PF_ASSERT_ALWAYS(got->hour == 0 && got->minute == 0 && got->offset == 0);

    date.month = 2;
    date.day = 30;
    PF_ASSERT_ALWAYS_EQ(pstrobj_set_toml_datetime(obj, &date), PSTRING_EINVAL);
    date.kind = 9;
    PF_ASSERT_ALWAYS_EQ(pstrobj_set_toml_datetime(obj, &date), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS_EQ(pstrobj_set_toml_datetime(obj, NULL), PSTRING_EINVAL);
    PF_ASSERT_ALWAYS(obj->type == PSTROBJ_TOML_DATETIME);

    PF_ASSERT_ALWAYS_EQ(pstrobj_set_int(obj, 1), 0);
    PF_ASSERT_ALWAYS(pstrobj_expect_toml_datetime(obj, &status) == NULL);
    PF_ASSERT_ALWAYS(status == PSTRING_EINVAL);
    pstrobj_free(obj);

    /* in a tree: query, clone, equal, JSON and XML */
    pstring_t src = PSTRWRAP("{\"a\":1}"), out = { 0 };
    obj = pstrobj_from_buffer("json", &src, NULL);
    PF_ASSERT_ALWAYS_NOT_NULL(obj);
    PF_ASSERT_ALWAYS_EQ(
        pstrobj_toml_datetime_parse(&v, "1979-05-27T07:32:00.5+01:30", 0), 0
    );
    PF_ASSERT_ALWAYS_EQ(
        pstrobj_set_toml_datetime(pstrobj_dict_puts(obj, "when", 0), &v), 0
    );
    status = 0;
    got = pstrobj_query_toml_datetime(obj, "/when", &status);
    PF_ASSERT_ALWAYS(status == 0 && got && got->offset == 90);
    PF_ASSERT_ALWAYS(pstrobj_query_value(obj, "/when") == got);

    pstrobj_t *copy = pstrobj_clone(obj, NULL);
    PF_ASSERT_ALWAYS(pstrobj_equal(obj, copy));
    v.nanosecond = 0;
    PF_ASSERT_ALWAYS_EQ(
        pstrobj_set_toml_datetime(pstrobj_query(copy, "/when"), &v), 0
    );
    PF_ASSERT_ALWAYS(!pstrobj_equal(obj, copy));
    PF_ASSERT_ALWAYS_EQ(
        pstrobj_copy_string(
            pstrobj_query(copy, "/when"), "1979-05-27T07:32:00.5+01:30", 0
        ),
        0
    );
    PF_ASSERT_ALWAYS(!pstrobj_equal(obj, copy));

    PF_ASSERT_ALWAYS_EQ(pstrobj_to_buffer(obj, "json", &out), 0);
    PF_ASSERT_ALWAYS(pstrequals(
        &out, "{\"a\":1,\"when\":\"1979-05-27T07:32:00.5+01:30\"}", 0
    ));
    pstrclear(&out);
    PF_ASSERT_ALWAYS_EQ(pstrobj_to_buffer(obj, "xml", &out), 0);
    PF_ASSERT_ALWAYS(pstrequals(
        &out,
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?><root><a>1</a>"
        "<when>1979-05-27T07:32:00.5+01:30</when></root>",
        0
    ));

    pstrfree(&out);
    pstrobj_free(copy);
    pstrobj_free(obj);
    return 0;
}

const pf_test_t suite_object[] = {
    { test_object_uint64, "/pstring/object/uint64" },
    { test_object_null, "/pstring/object/null" },
    { test_object_scalars, "/pstring/object/scalars" },
    { test_object_defaults, "/pstring/object/defaults" },
    { test_object_string, "/pstring/object/string" },
    { test_object_list, "/pstring/object/list" },
    { test_object_dict, "/pstring/object/dict" },
    { test_object_query, "/pstring/object/query" },
    { test_object_json_roundtrip, "/pstring/object/json_roundtrip" },
    { test_object_xml_roundtrip, "/pstring/object/xml_roundtrip" },
    { test_object_errors, "/pstring/object/errors" },
    { test_object_order, "/pstring/object/order" },
    { test_object_ownership, "/pstring/object/ownership" },
    { test_object_deep, "/pstring/object/deep" },
    { test_object_numbers, "/pstring/object/numbers" },
    { test_object_rename, "/pstring/object/rename" },
    { test_object_index, "/pstring/object/index" },
    { test_object_json_syntax, "/pstring/object/json_syntax" },
    { test_object_json_limits, "/pstring/object/json_limits" },
    { test_object_build, "/pstring/object/build" },
    { test_object_query_create, "/pstring/object/query_create" },
    { test_object_clone_equal, "/pstring/object/clone_equal" },
    { test_object_merge, "/pstring/object/merge" },
    { test_object_xml_load, "/pstring/object/xml_load" },
    { test_object_xml_save, "/pstring/object/xml_save" },
    { test_object_json_pretty, "/pstring/object/json_pretty" },
    { test_object_toml_datetime, "/pstring/object/toml_datetime" },
    { 0 },
};
