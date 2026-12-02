/*  pstring - fully-featured string library for C

    Copyright 2025-2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include <cpolyfill/assert.h>
#include <cpolyfill/test.h>

#include <pstring/object.h>
#include <pstring/pstring.h>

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
    PF_ASSERT_ALWAYS(PSTRTHROW_EOBJECT == pstrobj_list_insert(not_a_dict, item, 0));

    pstrobj_free(item);
    pstrobj_free(not_a_dict);
    return 0;
}

const pf_test_t suite_object[] = {
    { test_object_scalars, "/pstring/object/scalars" },
    { test_object_defaults, "/pstring/object/defaults" },
    { test_object_string, "/pstring/object/string" },
    { test_object_list, "/pstring/object/list" },
    { test_object_dict, "/pstring/object/dict" },
    { test_object_query, "/pstring/object/query" },
    { test_object_json_roundtrip, "/pstring/object/json_roundtrip" },
    { test_object_xml_roundtrip, "/pstring/object/xml_roundtrip" },
    { test_object_errors, "/pstring/object/errors" },
    { 0 },
};
