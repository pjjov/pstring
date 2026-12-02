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

#include <pstring/core.h>
#include <pstring/io.h>
#include <pstring/object.h>
#include <pstring/search.h>
#include <pstring/transform.h>

#include <allocator.h>
#include <allocator_std.h>
#include <cpolyfill/io.h>
#include <cpolyfill/macro.h>

#define PSTROBJ_BUFFER(x, NAME)                            \
    (&PF_CONTAINER_OF((x), struct pstrobj_str, obj)->NAME)

struct pstrobj_str {
    pstrobj_t obj;
    pstring_t key;
    pstring_t str;
};

pstrobj_t *pstrobj_new(allocator_t *alloc) {
    if (!alloc)
        alloc = &standard_allocator;

    pstrobj_t *obj;

    if (!(obj = allocate(alloc, sizeof(struct pstrobj_str))))
        return PSTRTHROW_NULL(PSTRING_ENOMEM);

    obj->next = NULL;
    obj->prev = NULL;
    obj->child = NULL;
    obj->key = NULL;
    obj->allocator = alloc;
    obj->type = PSTROBJ_NULL;
    obj->flags = PSTROBJ_FLAG_ROOT;

    return obj;
}

static void pstrobj__free(pstrobj_t *obj) {
    if (obj->child)
        pstrobj__free(obj->child);

    if (obj->next)
        pstrobj__free(obj->next);

    if (obj->type == PSTROBJ_STRING
        && !PF_FLAG_TEST(obj->flags, PSTROBJ_FLAG_WRAP)) {
        pstrfree(obj->as.string);
    }

    if (obj->key && !PF_FLAG_TEST(obj->flags, PSTROBJ_FLAG_WRAP_KEY))
        pstrfree(obj->key);

    if (!PF_FLAG_TEST(obj->flags, PSTROBJ_FLAG_ARENA))
        deallocate(obj->allocator, obj, sizeof(struct pstrobj_str));
}

void pstrobj_free(pstrobj_t *obj) {
    if (!obj || !PF_FLAG_TEST(obj->flags, PSTROBJ_FLAG_ROOT))
        return;
    pstrobj__free(obj);
}

pstrobj_t *pstrobj_from_buffer(
    const char *format, pstring_t *source, allocator_t *allocator
) {
    if (!format || !source)
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    pf_stream_t stream;
    if (pf_stream_pstring(&stream, source))
        return NULL;

    pf_stream_seek(&stream, 0, PSTR_SEEK_SET);
    pstrobj_t *res = pstrobj_from_stream(format, &stream, allocator);
    pf_stream_close(&stream);

    return res;
}

pstrobj_t *pstrobj_from_path(
    const char *format, const char *path, allocator_t *allocator
) {
    pf_stream_t stream;
    if (pf_stream_fopen(&stream, path, "rb"))
        return NULL;

    pstrobj_t *res = pstrobj_from_stream(format, &stream, allocator);
    pf_stream_close(&stream);
    return res;
}

int pstrobj_to_buffer(pstrobj_t *obj, const char *format, pstring_t *source) {
    if (!obj || !format || !source)
        return PSTRTHROW_EINVAL;

    pf_stream_t stream;
    if (pf_stream_pstring(&stream, source))
        return PSTRING_EINVAL;

    int res = pstrobj_to_stream(obj, format, &stream);
    pf_stream_close(&stream);

    return res;
}

static struct {
    const char *name;
    pstrobj_load_fn *load;
    pstrobj_save_fn *save;
} formats[] = {
    { "json", pstrobj_load_json, pstrobj_save_json },
    { "xml", pstrobj_load_xml, pstrobj_save_xml },
    { 0 },
};

static int find_format(const char *name) {
    for (int i = 0; formats[i].name; i++)
        if (0 == strcmp(name, formats[i].name))
            return i;
    return -1;
}

pstrobj_t *pstrobj_from_stream(
    const char *format, pf_stream_t *stream, allocator_t *allocator
) {
    if (!format || !stream)
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    int i = find_format(format);

    if (i == -1)
        return PSTRTHROW_NULL(PSTRING_ENOSYS);

    pstrobj_t *result = formats[i].load(stream, allocator);
    return result ? result : PSTRTHROW_NULL(PSTRING_EOBJECT);
}

int pstrobj_to_stream(pstrobj_t *obj, const char *format, pf_stream_t *stream) {
    if (!format || !obj || !stream)
        return PSTRTHROW_EINVAL;

    int i = find_format(format);

    if (i == -1)
        return PSTRTHROW_ENOSYS;

    int rc = formats[i].save(obj, stream);
    return rc ? PSTRTHROW(rc, NULL) : PSTRING_OK;
}

static void free_string(pstrobj_t *obj) {
    if (obj->type == PSTROBJ_STRING
        && !PF_FLAG_TEST(obj->flags, PSTROBJ_FLAG_WRAP)) {
        pstrfree(obj->as.string);
    }
}

int pstrobj_set_null(pstrobj_t *obj) {
    if (!obj)
        return PSTRTHROW_EINVAL;

    free_string(obj);
    obj->type = PSTROBJ_NULL;
    return PSTRING_OK;
}

int pstrobj_set_bool(pstrobj_t *obj, char value) {
    if (!obj)
        return PSTRTHROW_EINVAL;

    free_string(obj);
    obj->type = PSTROBJ_BOOL;
    obj->as.bool_ = value ? 1 : 0;
    return PSTRING_OK;
}

int pstrobj_set_int(pstrobj_t *obj, int value) {
    return pstrobj_set_long(obj, value);
}

int pstrobj_set_long(pstrobj_t *obj, long value) {
    if (!obj)
        return PSTRTHROW_EINVAL;

    free_string(obj);
    obj->type = PSTROBJ_LONG;
    obj->as.long_ = value;
    return PSTRING_OK;
}

int pstrobj_set_float(pstrobj_t *obj, float value) {
    return pstrobj_set_double(obj, value);
}

int pstrobj_set_double(pstrobj_t *obj, double value) {
    if (!obj)
        return PSTRTHROW_EINVAL;

    free_string(obj);
    obj->type = PSTROBJ_DOUBLE;
    obj->as.double_ = value;
    return PSTRING_OK;
}

int pstrobj_set_list(pstrobj_t *obj) {
    if (!obj)
        return PSTRTHROW_EINVAL;

    free_string(obj);
    obj->type = PSTROBJ_LIST;
    return PSTRING_OK;
}

int pstrobj_set_dict(pstrobj_t *obj) {
    if (!obj)
        return PSTRTHROW_EINVAL;

    free_string(obj);
    obj->type = PSTROBJ_DICT;
    return PSTRING_OK;
}

int pstrobj_copy_string(pstrobj_t *obj, const char *str, size_t len) {
    if (!obj || (!str && len > 0))
        return PSTRTHROW_EINVAL;

    pstring_t tmp;
    pstrwrap(&tmp, (char *)str, len, 0);
    return pstrobj_copy_pstring(obj, &tmp);
}

int pstrobj_copy_pstring(pstrobj_t *obj, const pstring_t *str) {
    if (!obj || !str)
        return PSTRTHROW_EINVAL;

    free_string(obj);
    obj->type = PSTROBJ_STRING;
    obj->flags = PF_FLAG_CLEAR(obj->flags, PSTROBJ_FLAG_WRAP);
    obj->as.string = PSTROBJ_BUFFER(obj, str);
    return pstrdup(obj->as.string, str, obj->allocator);
}

int pstrobj_wrap_string(pstrobj_t *obj, const char *str, size_t len) {
    if (!obj || (!str && len > 0))
        return PSTRTHROW_EINVAL;

    pstring_t tmp;
    pstrwrap(&tmp, (char *)str, len, 0);
    return pstrobj_wrap_pstring(obj, &tmp);
}

int pstrobj_wrap_pstring(pstrobj_t *obj, const pstring_t *str) {
    if (!obj || !str)
        return PSTRTHROW_EINVAL;

    free_string(obj);
    obj->type = PSTROBJ_STRING;
    obj->flags = PF_FLAG_SET(obj->flags, PSTROBJ_FLAG_WRAP);
    obj->as.string = PSTROBJ_BUFFER(obj, str);
    return pstrslice(obj->as.string, str, 0, pstrlen(str));
}

int pstrobj_copy_key(pstrobj_t *obj, const pstring_t *str) {
    if (!obj || !str)
        return PSTRTHROW_EINVAL;

    if (obj->key && !PF_FLAG_TEST(obj->flags, PSTROBJ_FLAG_WRAP_KEY))
        pstrfree(obj->key);

    obj->flags = PF_FLAG_CLEAR(obj->flags, PSTROBJ_FLAG_WRAP_KEY);
    obj->key = PSTROBJ_BUFFER(obj, key);
    return pstrdup(obj->key, str, obj->allocator);
}

int pstrobj_copy_keys(pstrobj_t *obj, const char *str, size_t len) {
    if (!obj || (!str && len > 0))
        return PSTRTHROW_EINVAL;

    pstring_t tmp;
    pstrwrap(&tmp, (char *)str, len, 0);
    return pstrobj_copy_key(obj, &tmp);
}

int pstrobj_wrap_key(pstrobj_t *obj, const pstring_t *str) {
    if (!obj || !str)
        return PSTRTHROW_EINVAL;

    if (obj->key && !PF_FLAG_TEST(obj->flags, PSTROBJ_FLAG_WRAP_KEY))
        pstrfree(obj->key);

    obj->flags = PF_FLAG_SET(obj->flags, PSTROBJ_FLAG_WRAP_KEY);
    obj->key = PSTROBJ_BUFFER(obj, key);
    return pstrslice(obj->key, str, 0, pstrlen(str));
}

int pstrobj_wrap_keys(pstrobj_t *obj, const char *str, size_t len) {
    if (!obj || (!str && len > 0))
        return PSTRTHROW_EINVAL;

    pstring_t tmp;
    pstrwrap(&tmp, (char *)str, len, 0);
    return pstrobj_wrap_key(obj, &tmp);
}

void pstrobj__set_string(pstrobj_t *obj, pstring_t *str) {
    if (!obj || !str)
        return;

    obj->type = PSTROBJ_STRING;
    obj->as.string = PSTROBJ_BUFFER(obj, str);
    *obj->as.string = *str;
}

void pstrobj__set_key(pstrobj_t *obj, pstring_t *key) {
    if (!obj || !key)
        return;

    obj->key = PSTROBJ_BUFFER(obj, key);
    *obj->key = *key;
}

void pstrobj_expect_null(pstrobj_t *obj, int *status) {
    if (!status)
        return;

    if (!obj || obj->type != PSTROBJ_NULL)
        *status = PSTRING_EINVAL;
}

#define EXPECT_NULL_CHECK             \
    if (!obj) {                       \
        if (status)                   \
            *status = PSTRING_EINVAL; \
        return 0;                     \
    }

const char *pstrobj_expect_string(pstrobj_t *obj, int *status) {
    EXPECT_NULL_CHECK;

    if (obj->type != PSTROBJ_STRING) {
        if (status)
            *status = PSTRING_EINVAL;
        return NULL;
    }

    return pstrbuf(obj->as.string);
}

pstring_t *pstrobj_expect_pstring(pstrobj_t *obj, int *status) {
    EXPECT_NULL_CHECK;

    if (obj->type != PSTROBJ_STRING) {
        if (status)
            *status = PSTRING_EINVAL;
        return NULL;
    }

    return obj->as.string;
}

pstrobj_t *pstrobj_expect_list(pstrobj_t *obj, int *status) {
    EXPECT_NULL_CHECK;

    if (obj->type != PSTROBJ_LIST) {
        if (status)
            *status = PSTRING_EINVAL;
        return NULL;
    }

    return obj;
}

pstrobj_t *pstrobj_expect_dict(pstrobj_t *obj, int *status) {
    EXPECT_NULL_CHECK;

    if (obj->type != PSTROBJ_DICT) {
        if (status)
            *status = PSTRING_EINVAL;
        return NULL;
    }

    return obj;
}

int pstrobj_expect_bool(pstrobj_t *obj, int *status) {
    EXPECT_NULL_CHECK;
    int res = obj && obj->type == PSTROBJ_BOOL;
    if (status && !res)
        *status = PSTRING_EINVAL;
    return res ? obj->as.bool_ : 0;
}

int pstrobj_expect_int(pstrobj_t *obj, int *status) {
    return pstrobj_expect_long(obj, status);
}

float pstrobj_expect_float(pstrobj_t *obj, int *status) {
    return pstrobj_expect_double(obj, status);
}

long pstrobj_expect_long(pstrobj_t *obj, int *status) {
    EXPECT_NULL_CHECK;

    if (obj->type == PSTROBJ_DOUBLE)
        return (long)obj->as.double_;

    if (obj->type != PSTROBJ_LONG) {
        if (status)
            *status = PSTRING_EINVAL;
        return 0;
    }

    return obj->as.long_;
}

double pstrobj_expect_double(pstrobj_t *obj, int *status) {
    EXPECT_NULL_CHECK;

    if (obj->type == PSTROBJ_LONG)
        return (double)obj->as.long_;

    if (obj->type != PSTROBJ_DOUBLE) {
        if (status)
            *status = PSTRING_EINVAL;
        return 0;
    }

    return obj->as.double_;
}

#define IMPL_DEFAULT(TYPE)                                \
    TYPE pstrobj_get_##TYPE(pstrobj_t *obj, TYPE def) {   \
        int status = 0;                                   \
        TYPE value = pstrobj_expect_##TYPE(obj, &status); \
        return status ? def : value;                      \
    }

IMPL_DEFAULT(int);
IMPL_DEFAULT(long);
IMPL_DEFAULT(float);
IMPL_DEFAULT(double);

#undef IMPL_DEFAULT

static pstrobj_t *list_get_index(pstrobj_t *head, size_t index) {
    pstrobj_t *curr = head;
    for (size_t i = 0; i < index && curr != NULL; i++)
        curr = curr->next;
    return curr;
}

static void list_remove_item(pstrobj_t *list, pstrobj_t *node) {
    pstrobj_t *prev = node->prev;
    pstrobj_t *next = node->next;

    if (prev)
        prev->next = next;
    if (next)
        next->prev = prev;
    if (node == list->child)
        list->child = next;

    node->next = NULL;
    node->prev = NULL;
}

static void list_insert_item(
    pstrobj_t *list, pstrobj_t *prev, pstrobj_t *item
) {
    pstrobj_t *next = prev->next;
    item->prev = prev;
    item->next = next;
    prev->next = item;
    if (next)
        next->prev = item;
}

int pstrobj_list_insert(pstrobj_t *list, pstrobj_t *item, size_t i) {
    if (!list || !item)
        return PSTRTHROW_EINVAL;
    if (list->type != PSTROBJ_LIST && list->type != PSTROBJ_DICT)
        return PSTRTHROW_EOBJECT;
    if (item->next || item->prev)
        return PSTRTHROW_EOBJECT;

    if (i == 0) {
        if (list->child)
            list->child->prev = item;

        item->next = list->child;
        list->child = item;
        return PSTRING_OK;
    }

    pstrobj_t *prev;

    if (!(prev = list_get_index(list->child, i - 1)))
        return PSTRTHROW_EOBJECT;

    list_insert_item(list, prev, item);
    return PSTRING_OK;
}

pstrobj_t *pstrobj_list_remove(pstrobj_t *list, size_t i) {
    if (!list)
        return PSTRTHROW_NULL(PSTRING_EINVAL);
    if (list->type != PSTROBJ_LIST && list->type != PSTROBJ_DICT)
        return PSTRTHROW_NULL(PSTRING_EOBJECT);

    pstrobj_t *node;

    if (!(node = list_get_index(list->child, i)))
        return PSTRTHROW_NULL(PSTRING_ENOENT);

    list_remove_item(list, node);
    return node;
}

int pstrobj_dict_insert(pstrobj_t *dict, pstrobj_t *item) {
    if (!dict || dict->type != PSTROBJ_DICT)
        return PSTRTHROW_EINVAL;
    if (item->key == NULL)
        return PSTRTHROW_EINVAL;

    pstrobj_t *node;
    for (node = dict->child; node; node = node->next)
        if (pstrequal(node->key, item->key))
            return PSTRING_EEXIST;

    if (dict->child)
        dict->child->prev = item;

    item->next = dict->child;
    dict->child = item;
    return PSTRING_OK;
}

pstrobj_t *pstrobj_dict_remove(
    pstrobj_t *dict, const char *key, size_t length
) {
    if (!dict || !key || dict->type != PSTROBJ_DICT)
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    pstrobj_t *node;
    for (node = dict->child; node; node = node->next) {
        if (pstrequals(node->key, key, length)) {
            list_remove_item(dict, node);
            break;
        }
    }

    return node;
}

pstrobj_t *pstrobj_dict_get(pstrobj_t *dict, const pstring_t *key) {
    if (!dict || !key)
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    pstrobj_t *node;
    for (node = dict->child; node; node = node->next)
        if (pstrequal(node->key, key))
            return node;

    return NULL;
}

pstrobj_t *pstrobj_dict_gets(pstrobj_t *dict, const char *key, size_t length) {
    pstring_t tmp;
    pstrwrap(&tmp, (char *)key, length, 0);
    return pstrobj_dict_get(dict, &tmp);
}

static const pstring_t *query_escape(pstring_t *dst, pstring_t *src) {
    char *esc;

    if (!(esc = pstrchr(src, '~')))
        return src;

    pstrclear(dst);

    do {
        if (esc + 1 == pstrend(src))
            return NULL;

        pstrcats(dst, pstrbuf(src), esc - pstrbuf(src));

        switch (esc[1]) {
        case '0':
            pstrcatc(dst, '~');
            break;
        case '1':
            pstrcatc(dst, '/');
            break;
        default:
            return NULL;
        }

        pstrrshift(src, esc - pstrbuf(src) + 2);
    } while ((esc = pstrchr(src, '~')));

    pstrcat(dst, src);
    return dst;
}

static pstrobj_t *query_next(pstrobj_t *curr, const pstring_t *chunk) {
    if (curr->type == PSTROBJ_DICT)
        return pstrobj_dict_get(curr, chunk);

    if (curr->type != PSTROBJ_LIST || !curr->child)
        return NULL;

    pstrobj_t *node = curr->child;

    if (pstrequals(chunk, "-", 1)) {
        while (node->next)
            node = node->next;
        return node;
    }

    char *end;
    size_t index = strtol(pstrbuf(chunk), &end, 10);

    if (end != pstrend(chunk))
        return NULL;

    for (size_t i = 0; node && i != index; i++)
        node = node->next;

    return node;
}

pstrobj_t *pstrobj_query(pstrobj_t *obj, const char *query) {
    pstring_t search;
    pstrwrap(&search, (char *)query, 0, 0);

    if (pstrlen(&search) == 0)
        return obj;

    if (pstrget(&search, 0) != '/')
        return PSTRTHROW_NULL(PSTRING_EINVAL);
    pstrrshift(&search, 1);

    pstring_t unescaped, escaped = { 0 };
    char *sep, *end = pstrend(&search);

    const pstring_t *chunk;
    pstrobj_t *curr = obj;

    do {
        sep = pstrchr(&search, '/');
        pstrrange(&unescaped, NULL, pstrbuf(&search), sep ? sep : end);
        if (!(chunk = query_escape(&escaped, &unescaped)))
            break;

        curr = query_next(curr, chunk);
        pstrrshift(&search, (sep ? sep + 1 : end) - pstrbuf(&search));
    } while (sep && curr);

    pstrfree(&escaped);
    return curr;
}

void *pstrobj_query_value(pstrobj_t *obj, const char *query) {
    pstrobj_t *res;

    if (!(res = pstrobj_query(obj, query)))
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    switch (res->type) {
    case PSTROBJ_NULL:
        return res;
    case PSTROBJ_BOOL:
        return &res->as.bool_;
    case PSTROBJ_LONG:
        return &res->as.long_;
    case PSTROBJ_DOUBLE:
        return &res->as.double_;
    case PSTROBJ_STRING:
        return &res->as.string;
    case PSTROBJ_LIST:
        return res->child;
    case PSTROBJ_DICT:
        return res->child;
    default:
        return PSTRTHROW_NULL(PSTRING_EOBJECT);
    }
}
