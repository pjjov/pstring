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
#include <pstring/serde.h>
#include <pstring/transform.h>

#include <allocator.h>
#include <allocator_std.h>
#include <cpolyfill/io.h>
#include <cpolyfill/macro.h>
#include <cpolyfill/random.h>
#include <cpolyfill/threads.h>

#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../guard.h"
#include "format/backend.h"

#define PSTROBJ_BUFFER(x, NAME)                            \
    (&PF_CONTAINER_OF((x), struct pstrobj_str, obj)->NAME)

/* Every node carries storage for its own key and string value. */
struct pstrobj_str {
    pstrobj_t obj;
    pstring_t key;
    pstring_t str;
};

/* ==================================================================
   node lifetime
   ================================================================== */

static int is_container(const pstrobj_t *obj) {
    return obj->type == PSTROBJ_LIST || obj->type == PSTROBJ_DICT;
}

pstrobj_t *pstrobj__new(allocator_t *alloc) {
    if (!alloc)
        alloc = &standard_allocator;

    pstrobj_t *obj;

    if (!(obj = allocate(alloc, sizeof(struct pstrobj_str))))
        return NULL;

    memset(obj, 0, sizeof(*obj));
    obj->allocator = alloc;
    obj->type = PSTROBJ_NULL;
    return obj;
}

pstrobj_t *pstrobj_new(allocator_t *alloc) {
    pstrobj_t *obj = pstrobj__new(alloc);
    return obj ? obj : PSTRTHROW_NULL(PSTRING_ENOMEM);
}

/* ==================================================================
   dict index

   A dict with at least TABLE_MIN_COUNT items gets an open addressing
   table of its items, probed linearly. The table only speeds up
   lookups: when it can't be allocated the dict has none, and lookups
   scan the items instead.
   ================================================================== */

#define TABLE_MIN_COUNT 8

struct pstrobj__table {
    size_t cap;  /* a power of two */
    size_t used; /* items and tombstones */
    pstrobj_t *slots[];
};

static char tombstone_mark;
#define TOMBSTONE ((pstrobj_t *)&tombstone_mark)

/* Keys often come from an untrusted document, which could otherwise be made to
   put all of them in the same slot. They are hashed with SipHash-1-3 and a
   random secret, chosen before the first table is built. */
static uint64_t hash_secret[2];
static pf_once_flag hash_once = PF_ONCE_FLAG_INIT;

static void hash_init(void) {
    if (pf_getrandom(hash_secret, sizeof(hash_secret))) {
        /* better than nothing */
        hash_secret[0] = (uint64_t)time(NULL);
        hash_secret[1] = (uint64_t)(uintptr_t)&hash_secret;
    }
}

#define SIP_ROTL(x, b) (((x) << (b)) | ((x) >> (64 - (b))))

static void sip_round(uint64_t v[4]) {
    v[0] += v[1];
    v[2] += v[3];
    v[1] = SIP_ROTL(v[1], 13) ^ v[0];
    v[3] = SIP_ROTL(v[3], 16) ^ v[2];
    v[0] = SIP_ROTL(v[0], 32);
    v[2] += v[1];
    v[0] += v[3];
    v[1] = SIP_ROTL(v[1], 17) ^ v[2];
    v[3] = SIP_ROTL(v[3], 21) ^ v[0];
    v[2] = SIP_ROTL(v[2], 32);
}

static size_t hash_key(const char *key, size_t len) {
    uint64_t v[4] = {
        hash_secret[0] ^ 0x736f6d6570736575ULL,
        hash_secret[1] ^ 0x646f72616e646f6dULL,
        hash_secret[0] ^ 0x6c7967656e657261ULL,
        hash_secret[1] ^ 0x7465646279746573ULL,
    };
    uint64_t last = (uint64_t)len << 56;
    uint64_t word;

    for (; len >= 8; key += 8, len -= 8) {
        memcpy(&word, key, 8);
        v[3] ^= word;
        sip_round(v);
        v[0] ^= word;
    }

    while (len-- > 0)
        last |= (uint64_t)(unsigned char)key[len] << (8 * len);

    v[3] ^= last;
    sip_round(v);
    v[0] ^= last;

    v[2] ^= 0xFF;
    sip_round(v);
    sip_round(v);
    sip_round(v);
    return (size_t)(v[0] ^ v[1] ^ v[2] ^ v[3]);
}

static int key_equals(const pstrobj_t *node, const char *key, size_t len) {
    return pstrlen(node->key) == len
        && (len == 0 || 0 == memcmp(pstrbuf(node->key), key, len));
}

static void table_free(pstrobj_t *dict) {
    struct pstrobj__table *t = dict->as.container.table;

    if (t) {
        deallocate(
            dict->allocator, t, sizeof(*t) + t->cap * sizeof(pstrobj_t *)
        );
        dict->as.container.table = NULL;
    }
}

static void table_put(struct pstrobj__table *t, pstrobj_t *item) {
    size_t mask = t->cap - 1;
    size_t i = hash_key(pstrbuf(item->key), pstrlen(item->key)) & mask;

    while (t->slots[i] && t->slots[i] != TOMBSTONE)
        i = (i + 1) & mask;

    if (!t->slots[i])
        t->used++;

    t->slots[i] = item;
}

/* Builds the table for the current items, dropping tombstones. */
static void table_rebuild(pstrobj_t *dict) {
    size_t count = dict->as.container.count;
    size_t cap = 16;

    table_free(dict);

    if (count < TABLE_MIN_COUNT)
        return;

    pf_call_once(&hash_once, hash_init);

    while (cap < count * 2)
        cap <<= 1;

    size_t size = sizeof(struct pstrobj__table) + cap * sizeof(pstrobj_t *);
    struct pstrobj__table *t = allocate(dict->allocator, size);

    if (!t)
        return;

    memset(t, 0, size);
    t->cap = cap;

    for (pstrobj_t *node = dict->child; node; node = node->next)
        table_put(t, node);

    dict->as.container.table = t;
}

/* Adds `item`, already linked into `dict`, to the table. */
static void table_add(pstrobj_t *dict, pstrobj_t *item) {
    struct pstrobj__table *t = dict->as.container.table;

    if (!t || (t->used + 1) * 4 > t->cap * 3)
        table_rebuild(dict);
    else
        table_put(t, item);
}

static void table_remove(pstrobj_t *dict, const pstrobj_t *item) {
    struct pstrobj__table *t = dict->as.container.table;

    if (!t)
        return;

    size_t mask = t->cap - 1;
    size_t i = hash_key(pstrbuf(item->key), pstrlen(item->key)) & mask;

    for (; t->slots[i]; i = (i + 1) & mask) {
        if (t->slots[i] == item) {
            t->slots[i] = TOMBSTONE;
            return;
        }
    }
}

static pstrobj_t *table_find(
    const struct pstrobj__table *t, const char *key, size_t len
) {
    size_t mask = t->cap - 1;
    size_t i = hash_key(key, len) & mask;

    for (; t->slots[i]; i = (i + 1) & mask) {
        pstrobj_t *node = t->slots[i];

        if (node != TOMBSTONE && key_equals(node, key, len))
            return node;
    }

    return NULL;
}

/* Releases what one node owns, except its children, and the node itself. */
static void release_node(pstrobj_t *obj) {
    if (obj->type == PSTROBJ_STRING
        && !PF_FLAG_TEST(obj->flags, PSTROBJ_FLAG_WRAP)) {
        pstrfree(obj->as.string);
    } else if (obj->type == PSTROBJ_DICT) {
        table_free(obj);
    }

    if (obj->key && !PF_FLAG_TEST(obj->flags, PSTROBJ_FLAG_WRAP_KEY))
        pstrfree(obj->key);

    deallocate(obj->allocator, obj, sizeof(struct pstrobj_str));
}

/* Frees a detached tree without recursion, so depth is not limited by the
   stack: descend to a leaf, free it, continue with its next sibling or, when
   there is none, with its parent which has just become a leaf. */
static void free_tree(pstrobj_t *root) {
    pstrobj_t *node = root;

    while (node) {
        if (node->child) {
            node = node->child;
            continue;
        }

        if (node == root) {
            release_node(node);
            break;
        }

        pstrobj_t *up = node->parent;
        pstrobj_t *next = node->next;

        up->child = next;
        release_node(node);
        node = next ? next : up;
    }
}

static void clear_children(pstrobj_t *obj) {
    pstrobj_t *child = obj->child;
    pstrobj_t *next;

    obj->child = NULL;

    for (; child; child = next) {
        next = child->next;
        child->parent = child->next = child->prev = NULL;
        free_tree(child);
    }
}

/* Drops the current value of `obj`: its string, items and index. */
static void reset_value(pstrobj_t *obj) {
    if (obj->type == PSTROBJ_STRING
        && !PF_FLAG_TEST(obj->flags, PSTROBJ_FLAG_WRAP)) {
        pstrfree(obj->as.string);
    } else if (is_container(obj)) {
        clear_children(obj);
        table_free(obj);
    }

    obj->flags = PF_FLAG_CLEAR(obj->flags, PSTROBJ_FLAG_WRAP);
    memset(&obj->as, 0, sizeof(obj->as));
    obj->type = PSTROBJ_NULL;
}

/* ==================================================================
   container links
   ================================================================== */

/* Inserts `item` into `parent` before `next`, or at the end for NULL. */
static void link_node(pstrobj_t *parent, pstrobj_t *next, pstrobj_t *item) {
    pstrobj_t *prev = next ? next->prev : parent->as.container.tail;

    item->parent = parent;
    item->prev = prev;
    item->next = next;

    if (prev)
        prev->next = item;
    else
        parent->child = item;

    if (next)
        next->prev = item;
    else
        parent->as.container.tail = item;

    parent->as.container.count++;
}

static void unlink_node(pstrobj_t *item) {
    pstrobj_t *parent = item->parent;

    if (!parent)
        return;

    if (parent->type == PSTROBJ_DICT)
        table_remove(parent, item);

    if (item->prev)
        item->prev->next = item->next;
    else
        parent->child = item->next;

    if (item->next)
        item->next->prev = item->prev;
    else
        parent->as.container.tail = item->prev;

    parent->as.container.count--;
    item->parent = item->next = item->prev = NULL;
}

/* Whether `item` can be inserted into `container`: it must be detached and
   must not be the root of the tree that holds `container`. */
static int can_adopt(const pstrobj_t *container, const pstrobj_t *item) {
    if (item->parent)
        return PSTRING_FALSE;

    for (const pstrobj_t *p = container; p; p = p->parent)
        if (p == item)
            return PSTRING_FALSE;

    return PSTRING_TRUE;
}

static pstrobj_t *list_at(const pstrobj_t *list, size_t index) {
    size_t count = list->as.container.count;
    pstrobj_t *node;

    if (index >= count)
        return NULL;

    if (index < count / 2) {
        for (node = list->child; index--;)
            node = node->next;
    } else {
        for (node = list->as.container.tail; ++index < count;)
            node = node->prev;
    }

    return node;
}

static pstrobj_t *dict_find(
    const pstrobj_t *dict, const char *key, size_t len
) {
    if (dict->as.container.table)
        return table_find(dict->as.container.table, key, len);

    for (pstrobj_t *node = dict->child; node; node = node->next)
        if (key_equals(node, key, len))
            return node;

    return NULL;
}

void pstrobj_free(pstrobj_t *obj) {
    if (!obj)
        return;

    unlink_node(obj);
    free_tree(obj);
}

pstrobj_t *pstrobj_detach(pstrobj_t *obj) {
    if (!obj)
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    unlink_node(obj);
    return obj;
}

size_t pstrobj_count(const pstrobj_t *obj) {
    return obj && is_container(obj) ? obj->as.container.count : 0;
}

/* ==================================================================
   loading and saving
   ================================================================== */

pstrobj_t *pstrobj_from_buffer(
    const char *format, const pstring_t *source, allocator_t *allocator
) {
    if (!format || !source)
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    /* the stream is only read */
    pf_stream_t stream;
    if (pf_stream_pstring(&stream, (pstring_t *)source))
        return NULL;

    /* the stream is closed before the exception goes on */
    pstr__guard_t guard;
    pstr__guard_begin(&guard);

    pf_stream_seek(&stream, 0, PSTR_SEEK_SET);
    pstrobj_t *res = pstrobj_from_stream(format, &stream, allocator);
    pf_stream_close(&stream);

    return pstr__guard_return_ptr(&guard, res);
}

pstrobj_t *pstrobj_from_path(
    const char *format, const char *path, allocator_t *allocator
) {
    if (!format || !path)
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    pf_stream_t stream;
    if (pf_stream_fopen(&stream, path, "rb"))
        return PSTRTHROW_NULL(PSTRING_EIO);

    pstr__guard_t guard;
    pstr__guard_begin(&guard);

    pstrobj_t *res = pstrobj_from_stream(format, &stream, allocator);
    pf_stream_close(&stream);
    return pstr__guard_return_ptr(&guard, res);
}

int pstrobj_to_buffer(
    const pstrobj_t *obj, const char *format, pstring_t *source
) {
    if (!obj || !format || !source)
        return PSTRTHROW_EINVAL;

    pf_stream_t stream;
    if (pf_stream_pstring(&stream, source))
        return PSTRING_EINVAL;

    pstr__guard_t guard;
    pstr__guard_begin(&guard);

    int res = pstrobj_to_stream(obj, format, &stream);
    pf_stream_close(&stream);

    return pstr__guard_return(&guard, res);
}

pstrobj_t *pstrobj_from_stream(
    const char *format, pf_stream_t *stream, allocator_t *allocator
) {
    if (!format || !stream)
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    const pserde_format_t *f = pserde_find_format(format);

    if (!f)
        return PSTRTHROW_NULL(PSTRING_ENOSYS);

    int rc = PSTRING_OK;
    pstrobj_t *result = pserde__load_tree(f, stream, allocator, &rc);

    if (!result)
        PSTRTHROW(rc, pserde_last_error());
    return result;
}

int pstrobj_to_stream(
    const pstrobj_t *obj, const char *format, pf_stream_t *stream
) {
    if (!format || !obj || !stream)
        return PSTRTHROW_EINVAL;

    const pserde_format_t *f = pserde_find_format(format);

    if (!f)
        return PSTRTHROW_ENOSYS;

    int rc = pserde__save_tree(obj, f, stream, 0);
    return rc ? PSTRTHROW(rc, NULL) : PSTRING_OK;
}

/* ==================================================================
   values
   ================================================================== */

int pstrobj_set_null(pstrobj_t *obj) {
    if (!obj)
        return PSTRTHROW_EINVAL;

    reset_value(obj);
    return PSTRING_OK;
}

int pstrobj_set_bool(pstrobj_t *obj, char value) {
    if (!obj)
        return PSTRTHROW_EINVAL;

    reset_value(obj);
    obj->type = PSTROBJ_BOOL;
    obj->as.bool_ = value ? 1 : 0;
    return PSTRING_OK;
}

int pstrobj_set_int(pstrobj_t *obj, int value) {
    return pstrobj_set_int64(obj, value);
}

int pstrobj_set_long(pstrobj_t *obj, long value) {
    return pstrobj_set_int64(obj, value);
}

int pstrobj_set_int64(pstrobj_t *obj, int64_t value) {
    if (!obj)
        return PSTRTHROW_EINVAL;

    reset_value(obj);
    obj->type = PSTROBJ_LONG;
    obj->as.long_ = value;
    return PSTRING_OK;
}

int pstrobj_set_uint64(pstrobj_t *obj, uint64_t value) {
    if (value <= (uint64_t)INT64_MAX)
        return pstrobj_set_int64(obj, (int64_t)value);
    if (!obj)
        return PSTRTHROW_EINVAL;

    reset_value(obj);
    obj->type = PSTROBJ_ULONG;
    obj->as.ulong_ = value;
    return PSTRING_OK;
}

int pstrobj_set_float(pstrobj_t *obj, float value) {
    return pstrobj_set_double(obj, value);
}

int pstrobj_set_double(pstrobj_t *obj, double value) {
    if (!obj)
        return PSTRTHROW_EINVAL;

    reset_value(obj);
    obj->type = PSTROBJ_DOUBLE;
    obj->as.double_ = value;
    return PSTRING_OK;
}

int pstrobj_set_list(pstrobj_t *obj) {
    if (!obj)
        return PSTRTHROW_EINVAL;

    reset_value(obj);
    obj->type = PSTROBJ_LIST;
    return PSTRING_OK;
}

int pstrobj_set_dict(pstrobj_t *obj) {
    if (!obj)
        return PSTRTHROW_EINVAL;

    reset_value(obj);
    obj->type = PSTROBJ_DICT;
    return PSTRING_OK;
}

int pstrobj_set_pointer(pstrobj_t *obj, void *value) {
    if (!obj)
        return PSTRTHROW_EINVAL;

    reset_value(obj);
    obj->type = PSTROBJ_POINTER;
    obj->as.pointer = value;
    return PSTRING_OK;
}

/* ==================================================================
   TOML date-times
   ================================================================== */

static int is_leap_year(int year) {
    return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

static int days_in_month(int year, int month) {
    static const unsigned char days[12] = { 31, 28, 31, 30, 31, 30,
                                            31, 31, 30, 31, 30, 31 };

    return month == 2 && is_leap_year(year) ? 29 : days[month - 1];
}

static int has_date(int kind) { return kind != PSTROBJ_TOML_LOCAL_TIME; }

static int has_time(int kind) { return kind != PSTROBJ_TOML_LOCAL_DATE; }

/* Copies the fields of `src` that its kind uses into `dst`, zeroing the
   others, and checks their ranges. Errors: EINVAL. */
static int datetime_normalize(
    pstrobj_toml_datetime_t *dst, const pstrobj_toml_datetime_t *src
) {
    pstrobj_toml_datetime_t v = { 0 };
    int kind = src->kind;

    if (kind > PSTROBJ_TOML_LOCAL_TIME)
        return PSTRING_EINVAL;
    v.kind = src->kind;

    if (has_date(kind)) {
        if (src->year < 0 || src->year > 9999 || src->month < 1
            || src->month > 12 || src->day < 1
            || src->day > days_in_month(src->year, src->month))
            return PSTRING_EINVAL;
        v.year = src->year;
        v.month = src->month;
        v.day = src->day;
    }

    if (has_time(kind)) {
        if (src->hour > 23 || src->minute > 59 || src->second > 60
            || src->nanosecond > 999999999u)
            return PSTRING_EINVAL;
        v.hour = src->hour;
        v.minute = src->minute;
        v.second = src->second;
        v.nanosecond = src->nanosecond;
    }

    if (kind == PSTROBJ_TOML_OFFSET_DATETIME) {
        if (src->offset < -1439 || src->offset > 1439)
            return PSTRING_EINVAL;
        v.offset = src->offset;
    }

    *dst = v;
    return PSTRING_OK;
}

int pstrobj_set_toml_datetime(
    pstrobj_t *obj, const pstrobj_toml_datetime_t *value
) {
    pstrobj_toml_datetime_t v;

    if (!obj || !value || datetime_normalize(&v, value))
        return PSTRTHROW_EINVAL;

    reset_value(obj);
    obj->type = PSTROBJ_TOML_DATETIME;
    obj->as.toml_datetime = v;
    return PSTRING_OK;
}

/* Reads exactly `n` digits at `*p`. Returns -1 if there aren't. */
static int read_digits(const char **p, const char *end, int n) {
    int value = 0;

    if (end - *p < n)
        return -1;

    for (int i = 0; i < n; i++) {
        char c = (*p)[i];

        if (c < '0' || c > '9')
            return -1;
        value = value * 10 + (c - '0');
    }

    *p += n;
    return value;
}

static int read_char(const char **p, const char *end, char c) {
    if (*p >= end || **p != c)
        return PSTRING_FALSE;
    (*p)++;
    return PSTRING_TRUE;
}

/* HH:MM[:SS[.fraction]] */
static int parse_time(
    pstrobj_toml_datetime_t *v, const char **p, const char *end
) {
    int hour = read_digits(p, end, 2), minute;

    if (hour < 0 || !read_char(p, end, ':')
        || (minute = read_digits(p, end, 2)) < 0)
        return PSTRING_EINVAL;

    v->hour = (uint8_t)hour;
    v->minute = (uint8_t)minute;

    if (!read_char(p, end, ':'))
        return PSTRING_OK;

    int second = read_digits(p, end, 2);

    if (second < 0)
        return PSTRING_EINVAL;
    v->second = (uint8_t)second;

    if (!read_char(p, end, '.'))
        return PSTRING_OK;

    uint32_t scale = 100000000u;
    const char *start = *p;

    for (; *p < end && **p >= '0' && **p <= '9'; (*p)++) {
        v->nanosecond += (uint32_t)(**p - '0') * scale;
        scale /= 10;
    }

    return *p > start ? PSTRING_OK : PSTRING_EINVAL;
}

int pstrobj__toml_datetime_parse(
    pstrobj_toml_datetime_t *out, const char *text, size_t length
) {
    pstrobj_toml_datetime_t v = { 0 };
    const char *p = text, *end = text + length;

    if (length >= 3 && text[2] == ':') {
        v.kind = PSTROBJ_TOML_LOCAL_TIME;
        if (parse_time(&v, &p, end))
            return PSTRING_EINVAL;
    } else {
        int year = read_digits(&p, end, 4), month = -1, day = -1;

        if (year < 0 || !read_char(&p, end, '-')
            || (month = read_digits(&p, end, 2)) < 0 || !read_char(&p, end, '-')
            || (day = read_digits(&p, end, 2)) < 0)
            return PSTRING_EINVAL;

        v.year = (int16_t)year;
        v.month = (uint8_t)month;
        v.day = (uint8_t)day;
        v.kind = PSTROBJ_TOML_LOCAL_DATE;

        if (p < end) {
            if (*p != 'T' && *p != 't' && *p != ' ')
                return PSTRING_EINVAL;
            p++;
            v.kind = PSTROBJ_TOML_LOCAL_DATETIME;
            if (parse_time(&v, &p, end))
                return PSTRING_EINVAL;
        }

        if (p < end && (*p == 'Z' || *p == 'z')) {
            p++;
            v.kind = PSTROBJ_TOML_OFFSET_DATETIME;
        } else if (p < end && (*p == '+' || *p == '-')) {
            int sign = *p++ == '-' ? -1 : 1;
            int hours = read_digits(&p, end, 2), minutes = -1;

            if (hours < 0 || hours > 23 || !read_char(&p, end, ':')
                || (minutes = read_digits(&p, end, 2)) < 0 || minutes > 59)
                return PSTRING_EINVAL;

            v.offset = (int16_t)(sign * (hours * 60 + minutes));
            v.kind = PSTROBJ_TOML_OFFSET_DATETIME;
        }
    }

    if (p != end || datetime_normalize(out, &v))
        return PSTRING_EINVAL;

    return PSTRING_OK;
}

int pstrobj_toml_datetime_parse(
    pstrobj_toml_datetime_t *out, const char *text, size_t length
) {
    if (!out || !text)
        return PSTRTHROW_EINVAL;

    int rc = pstrobj__toml_datetime_parse(
        out, text, length ? length : strlen(text)
    );
    return rc ? PSTRTHROW(rc, NULL) : PSTRING_OK;
}

int pstrobj__toml_datetime_format(
    char *buf, const pstrobj_toml_datetime_t *value
) {
    pstrobj_toml_datetime_t v;
    int len = 0;

    if (datetime_normalize(&v, value))
        return PSTRING_EINVAL;

    if (has_date(v.kind))
        len += snprintf(
            buf,
            PSTROBJ_TOML_DATETIME_MAX + 1,
            "%04d-%02d-%02d",
            v.year,
            v.month,
            v.day
        );

    if (has_time(v.kind)) {
        if (has_date(v.kind))
            buf[len++] = 'T';
        len += snprintf(
            buf + len,
            (size_t)(PSTROBJ_TOML_DATETIME_MAX + 1 - len),
            "%02d:%02d:%02d",
            v.hour,
            v.minute,
            v.second
        );

        if (v.nanosecond) {
            uint32_t ns = v.nanosecond;
            int digits = 9;

            while (ns % 10 == 0) {
                ns /= 10;
                digits--;
            }
            len += snprintf(
                buf + len,
                (size_t)(PSTROBJ_TOML_DATETIME_MAX + 1 - len),
                ".%0*lu",
                digits,
                (unsigned long)ns
            );
        }
    }

    if (v.kind == PSTROBJ_TOML_OFFSET_DATETIME) {
        int offset = v.offset < 0 ? -v.offset : v.offset;

        if (v.offset == 0)
            buf[len++] = 'Z';
        else
            len += snprintf(
                buf + len,
                (size_t)(PSTROBJ_TOML_DATETIME_MAX + 1 - len),
                "%c%02d:%02d",
                v.offset < 0 ? '-' : '+',
                offset / 60,
                offset % 60
            );
    }

    buf[len] = '\0';
    return len;
}

int pstrobj_toml_datetime_format(
    char *buf, const pstrobj_toml_datetime_t *value
) {
    int len;

    if (!buf || !value || (len = pstrobj__toml_datetime_format(buf, value)) < 0)
        return PSTRTHROW_EINVAL;
    return len;
}

/* Makes `str`, already owned or sliced by the caller, the value of `obj`. */
static void assign_string(pstrobj_t *obj, const pstring_t *str, int wrap) {
    reset_value(obj);
    obj->type = PSTROBJ_STRING;
    obj->as.string = PSTROBJ_BUFFER(obj, str);
    *obj->as.string = *str;

    if (wrap)
        obj->flags = PF_FLAG_SET(obj->flags, PSTROBJ_FLAG_WRAP);
}

int pstrobj_copy_string(pstrobj_t *obj, const char *str, size_t len) {
    if (!obj || (!str && len > 0))
        return PSTRTHROW_EINVAL;

    pstring_t tmp;
    if (pstrwrap(&tmp, (char *)str, len, 0))
        return PSTRING_EINVAL;
    return pstrobj_copy_pstring(obj, &tmp);
}

int pstrobj_copy_pstring(pstrobj_t *obj, const pstring_t *str) {
    if (!obj || !str)
        return PSTRTHROW_EINVAL;

    pstring_t tmp = { 0 };
    if (pstrdup(&tmp, str, obj->allocator))
        return PSTRTHROW_ENOMEM;

    assign_string(obj, &tmp, PSTRING_FALSE);
    return PSTRING_OK;
}

int pstrobj_wrap_string(pstrobj_t *obj, const char *str, size_t len) {
    if (!obj || (!str && len > 0))
        return PSTRTHROW_EINVAL;

    pstring_t tmp;
    if (pstrwrap(&tmp, (char *)str, len, 0))
        return PSTRING_EINVAL;
    return pstrobj_wrap_pstring(obj, &tmp);
}

int pstrobj_wrap_pstring(pstrobj_t *obj, const pstring_t *str) {
    if (!obj || !str)
        return PSTRTHROW_EINVAL;

    pstring_t tmp;
    if (pstrslice(&tmp, str, 0, pstrlen(str)))
        return PSTRTHROW_EINVAL;

    assign_string(obj, &tmp, PSTRING_TRUE);
    return PSTRING_OK;
}

/* Replaces the key of `obj` with `key`, which the caller owned or sliced.
   Inside a dict, a key held by another item is refused. */
static int replace_key(pstrobj_t *obj, pstring_t *key, int wrap) {
    pstrobj_t *parent = obj->parent;

    if (parent && parent->type == PSTROBJ_DICT) {
        pstrobj_t *other = dict_find(parent, pstrbuf(key), pstrlen(key));

        if (other && other != obj) {
            if (!wrap)
                pstrfree(key);
            return PSTRING_EEXIST;
        }

        table_remove(parent, obj);
    }

    if (obj->key && !PF_FLAG_TEST(obj->flags, PSTROBJ_FLAG_WRAP_KEY))
        pstrfree(obj->key);

    obj->key = PSTROBJ_BUFFER(obj, key);
    *obj->key = *key;

    if (wrap)
        obj->flags = PF_FLAG_SET(obj->flags, PSTROBJ_FLAG_WRAP_KEY);
    else
        obj->flags = PF_FLAG_CLEAR(obj->flags, PSTROBJ_FLAG_WRAP_KEY);

    if (parent && parent->type == PSTROBJ_DICT)
        table_add(parent, obj);

    return PSTRING_OK;
}

int pstrobj_copy_key(pstrobj_t *obj, const pstring_t *str) {
    if (!obj || !str)
        return PSTRTHROW_EINVAL;

    pstring_t tmp = { 0 };
    if (pstrdup(&tmp, str, obj->allocator))
        return PSTRTHROW_ENOMEM;

    int rc = replace_key(obj, &tmp, PSTRING_FALSE);
    return rc ? PSTRTHROW(rc, NULL) : PSTRING_OK;
}

int pstrobj_copy_keys(pstrobj_t *obj, const char *str, size_t len) {
    if (!obj || (!str && len > 0))
        return PSTRTHROW_EINVAL;

    pstring_t tmp;
    if (pstrwrap(&tmp, (char *)str, len, 0))
        return PSTRING_EINVAL;
    return pstrobj_copy_key(obj, &tmp);
}

int pstrobj_wrap_key(pstrobj_t *obj, const pstring_t *str) {
    if (!obj || !str)
        return PSTRTHROW_EINVAL;

    pstring_t tmp;
    if (pstrslice(&tmp, str, 0, pstrlen(str)))
        return PSTRTHROW_EINVAL;

    int rc = replace_key(obj, &tmp, PSTRING_TRUE);
    return rc ? PSTRTHROW(rc, NULL) : PSTRING_OK;
}

int pstrobj_wrap_keys(pstrobj_t *obj, const char *str, size_t len) {
    if (!obj || (!str && len > 0))
        return PSTRTHROW_EINVAL;

    pstring_t tmp;
    if (pstrwrap(&tmp, (char *)str, len, 0))
        return PSTRING_EINVAL;
    return pstrobj_wrap_key(obj, &tmp);
}

void pstrobj__set_string(pstrobj_t *obj, pstring_t *str) {
    if (!obj || !str)
        return;

    assign_string(obj, str, PSTRING_FALSE);
}

void pstrobj__clear_key(pstrobj_t *obj) {
    if (!obj || !obj->key || obj->parent)
        return;

    if (!PF_FLAG_TEST(obj->flags, PSTROBJ_FLAG_WRAP_KEY))
        pstrfree(obj->key);

    obj->key = NULL;
    obj->flags = PF_FLAG_CLEAR(obj->flags, PSTROBJ_FLAG_WRAP_KEY);
}

void pstrobj__set_key(pstrobj_t *obj, pstring_t *key) {
    if (!obj || !key)
        return;

    if (obj->key && !PF_FLAG_TEST(obj->flags, PSTROBJ_FLAG_WRAP_KEY))
        pstrfree(obj->key);

    obj->flags = PF_FLAG_CLEAR(obj->flags, PSTROBJ_FLAG_WRAP_KEY);
    obj->key = PSTROBJ_BUFFER(obj, key);
    *obj->key = *key;
}

/* ==================================================================
   reading values
   ================================================================== */

static void set_status(int *status, int code) {
    if (status)
        *status = code;
}

/* Reads an integer, accepting a double without a fractional part. */
static int read_int64(const pstrobj_t *obj, int64_t *out) {
    if (!obj)
        return PSTRING_EINVAL;

    if (obj->type == PSTROBJ_LONG) {
        *out = obj->as.long_;
        return PSTRING_OK;
    }

    if (obj->type == PSTROBJ_ULONG)
        return PSTRING_ERANGE;

    if (obj->type == PSTROBJ_DOUBLE) {
        double d = obj->as.double_;

        /* Also false for NaN. */
        if (!(d >= -0x1p63 && d < 0x1p63))
            return PSTRING_ERANGE;
        if ((double)(int64_t)d != d)
            return PSTRING_EINVAL;

        *out = (int64_t)d;
        return PSTRING_OK;
    }

    return PSTRING_EINVAL;
}

static int read_uint64(const pstrobj_t *obj, uint64_t *out) {
    int64_t value;
    int rc = read_int64(obj, &value);

    if (rc == PSTRING_OK) {
        *out = (uint64_t)value;
        return value >= 0 ? PSTRING_OK : PSTRING_ERANGE;
    }

    if (rc != PSTRING_ERANGE)
        return rc;

    if (obj->type == PSTROBJ_ULONG) {
        *out = obj->as.ulong_;
        return PSTRING_OK;
    }

    /* Doubles this large have no fraction. */
    if (obj->as.double_ >= 0x1p63 && obj->as.double_ < 0x1p64) {
        *out = (uint64_t)obj->as.double_;
        return PSTRING_OK;
    }

    return PSTRING_ERANGE;
}

static int read_ranged(
    const pstrobj_t *obj, int64_t min, int64_t max, int64_t *out
) {
    int rc = read_int64(obj, out);

    if (!rc && (*out < min || *out > max))
        rc = PSTRING_ERANGE;

    return rc;
}

/* Like `strchr`, the getters return a non-const node of a const tree. */
static pstrobj_t *expect_type(const pstrobj_t *obj, int type, int *status) {
    if (!obj || obj->type != type) {
        set_status(status, PSTRING_EINVAL);
        return NULL;
    }

    return (pstrobj_t *)obj;
}

void pstrobj_expect_null(const pstrobj_t *obj, int *status) {
    expect_type(obj, PSTROBJ_NULL, status);
}

int pstrobj_expect_bool(const pstrobj_t *obj, int *status) {
    return expect_type(obj, PSTROBJ_BOOL, status) ? obj->as.bool_ : 0;
}

const char *pstrobj_expect_string(const pstrobj_t *obj, int *status) {
    return expect_type(obj, PSTROBJ_STRING, status) ? pstrbuf(obj->as.string)
                                                    : NULL;
}

pstring_t *pstrobj_expect_pstring(const pstrobj_t *obj, int *status) {
    return expect_type(obj, PSTROBJ_STRING, status) ? obj->as.string : NULL;
}

pstrobj_t *pstrobj_expect_list(const pstrobj_t *obj, int *status) {
    return expect_type(obj, PSTROBJ_LIST, status);
}

pstrobj_t *pstrobj_expect_dict(const pstrobj_t *obj, int *status) {
    return expect_type(obj, PSTROBJ_DICT, status);
}

void *pstrobj_expect_pointer(const pstrobj_t *obj, int *status) {
    return expect_type(obj, PSTROBJ_POINTER, status) ? obj->as.pointer : NULL;
}

const pstrobj_toml_datetime_t *pstrobj_expect_toml_datetime(
    const pstrobj_t *obj, int *status
) {
    return expect_type(obj, PSTROBJ_TOML_DATETIME, status)
        ? &obj->as.toml_datetime
        : NULL;
}

int64_t pstrobj_expect_int64(const pstrobj_t *obj, int *status) {
    int64_t value;
    int rc = read_int64(obj, &value);

    if (rc) {
        set_status(status, rc);
        return 0;
    }

    return value;
}

uint64_t pstrobj_expect_uint64(const pstrobj_t *obj, int *status) {
    uint64_t value;
    int rc = read_uint64(obj, &value);

    if (rc) {
        set_status(status, rc);
        return 0;
    }

    return value;
}

long pstrobj_expect_long(const pstrobj_t *obj, int *status) {
    int64_t value;
    int rc = read_ranged(obj, LONG_MIN, LONG_MAX, &value);

    if (rc) {
        set_status(status, rc);
        return 0;
    }

    return (long)value;
}

int pstrobj_expect_int(const pstrobj_t *obj, int *status) {
    int64_t value;
    int rc = read_ranged(obj, INT_MIN, INT_MAX, &value);

    if (rc) {
        set_status(status, rc);
        return 0;
    }

    return (int)value;
}

double pstrobj_expect_double(const pstrobj_t *obj, int *status) {
    if (obj && obj->type == PSTROBJ_LONG)
        return (double)obj->as.long_;
    if (obj && obj->type == PSTROBJ_ULONG)
        return (double)obj->as.ulong_;
    if (obj && obj->type == PSTROBJ_DOUBLE)
        return obj->as.double_;

    set_status(status, PSTRING_EINVAL);
    return 0;
}

float pstrobj_expect_float(const pstrobj_t *obj, int *status) {
    return (float)pstrobj_expect_double(obj, status);
}

#define IMPL_DEFAULT(NAME, TYPE)                              \
    TYPE pstrobj_get_##NAME(const pstrobj_t *obj, TYPE def) { \
        int status = 0;                                       \
        TYPE value = pstrobj_expect_##NAME(obj, &status);     \
        return status ? def : value;                          \
    }

IMPL_DEFAULT(int, int)
IMPL_DEFAULT(long, long)
IMPL_DEFAULT(int64, int64_t)
IMPL_DEFAULT(uint64, uint64_t)
IMPL_DEFAULT(float, float)
IMPL_DEFAULT(double, double)

IMPL_DEFAULT(bool, int)

#undef IMPL_DEFAULT

const char *pstrobj_get_string(const pstrobj_t *obj, const char *def) {
    return obj && obj->type == PSTROBJ_STRING ? pstrbuf(obj->as.string) : def;
}

/* ==================================================================
   lists and dicts
   ================================================================== */

int pstrobj_list_insert(pstrobj_t *list, pstrobj_t *item, size_t i) {
    if (!list || !item)
        return PSTRTHROW_EINVAL;
    if (list->type != PSTROBJ_LIST)
        return PSTRTHROW_EOBJECT;
    if (!can_adopt(list, item))
        return PSTRTHROW_EINVAL;
    if (i > list->as.container.count)
        return PSTRTHROW_ERANGE;

    link_node(list, list_at(list, i), item);
    return PSTRING_OK;
}

int pstrobj_list_push(pstrobj_t *list, pstrobj_t *item) {
    if (!list)
        return PSTRTHROW_EINVAL;
    if (list->type != PSTROBJ_LIST)
        return PSTRTHROW_EOBJECT;

    return pstrobj_list_insert(list, item, list->as.container.count);
}

pstrobj_t *pstrobj_list_add(pstrobj_t *list) {
    if (!list)
        return PSTRTHROW_NULL(PSTRING_EINVAL);
    if (list->type != PSTROBJ_LIST)
        return PSTRTHROW_NULL(PSTRING_EOBJECT);

    pstrobj_t *item = pstrobj__new(list->allocator);
    if (!item)
        return PSTRTHROW_NULL(PSTRING_ENOMEM);

    link_node(list, NULL, item);
    return item;
}

pstrobj_t *pstrobj_list_get(const pstrobj_t *list, size_t i) {
    if (!list)
        return PSTRTHROW_NULL(PSTRING_EINVAL);
    if (!is_container(list))
        return PSTRTHROW_NULL(PSTRING_EOBJECT);

    return list_at(list, i);
}

pstrobj_t *pstrobj_list_remove(pstrobj_t *list, size_t i) {
    if (!list)
        return PSTRTHROW_NULL(PSTRING_EINVAL);
    if (!is_container(list))
        return PSTRTHROW_NULL(PSTRING_EOBJECT);

    pstrobj_t *node;

    if (!(node = list_at(list, i)))
        return PSTRTHROW_NULL(PSTRING_ENOENT);

    unlink_node(node);
    return node;
}

int pstrobj_dict_insert(pstrobj_t *dict, pstrobj_t *item) {
    if (!dict || !item || !item->key)
        return PSTRTHROW_EINVAL;
    if (dict->type != PSTROBJ_DICT)
        return PSTRTHROW_EOBJECT;
    if (dict_find(dict, pstrbuf(item->key), pstrlen(item->key)))
        return PSTRTHROW_EEXIST;
    if (!can_adopt(dict, item))
        return PSTRTHROW_EINVAL;

    link_node(dict, NULL, item);
    table_add(dict, item);
    return PSTRING_OK;
}

/* Appends a new null item with a copy of `key` to `dict`. */
static pstrobj_t *dict_add(pstrobj_t *dict, const char *key, size_t len) {
    pstring_t copy = { 0 }, src;
    pstrobj_t *item = pstrobj__new(dict->allocator);

    pstrwrap(&src, (char *)key, len, 0);

    /* `item` is released if `pstrdup` throws; the callers report it */
    pstr__guard_t guard;
    pstr__guard_begin(&guard);
    int rc = item ? pstrdup(&copy, &src, dict->allocator) : PSTRING_ENOMEM;
    pstr__guard_end(&guard);

    if (rc) {
        if (item)
            release_node(item);
        return NULL;
    }

    pstrobj__set_key(item, &copy);
    link_node(dict, NULL, item);
    table_add(dict, item);
    return item;
}

pstrobj_t *pstrobj_dict_put(pstrobj_t *dict, const pstring_t *key) {
    if (!dict || !key)
        return PSTRTHROW_NULL(PSTRING_EINVAL);
    if (dict->type != PSTROBJ_DICT)
        return PSTRTHROW_NULL(PSTRING_EOBJECT);

    pstrobj_t *item = dict_find(dict, pstrbuf(key), pstrlen(key));

    if (!item && !(item = dict_add(dict, pstrbuf(key), pstrlen(key))))
        return PSTRTHROW_NULL(PSTRING_ENOMEM);

    return item;
}

pstrobj_t *pstrobj_dict_puts(pstrobj_t *dict, const char *key, size_t length) {
    if (!key)
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    pstring_t tmp;
    pstrwrap(&tmp, (char *)key, length, 0);
    return pstrobj_dict_put(dict, &tmp);
}

int pstrobj__append(pstrobj_t *container, pstrobj_t *item) {
    if (container->type == PSTROBJ_DICT) {
        if (!item->key)
            return PSTRING_EINVAL;
        if (dict_find(container, pstrbuf(item->key), pstrlen(item->key)))
            return PSTRING_EEXIST;

        link_node(container, NULL, item);
        table_add(container, item);
        return PSTRING_OK;
    }

    if (container->type == PSTROBJ_LIST) {
        link_node(container, NULL, item);
        return PSTRING_OK;
    }

    return PSTRING_EOBJECT;
}

pstrobj_t *pstrobj_dict_remove(
    pstrobj_t *dict, const char *key, size_t length
) {
    if (!dict || !key)
        return PSTRTHROW_NULL(PSTRING_EINVAL);
    if (dict->type != PSTROBJ_DICT)
        return PSTRTHROW_NULL(PSTRING_EOBJECT);

    pstrobj_t *node = dict_find(dict, key, length ? length : strlen(key));

    if (node)
        unlink_node(node);

    return node;
}

pstrobj_t *pstrobj_dict_get(const pstrobj_t *dict, const pstring_t *key) {
    if (!dict || !key)
        return PSTRTHROW_NULL(PSTRING_EINVAL);
    if (dict->type != PSTROBJ_DICT)
        return PSTRTHROW_NULL(PSTRING_EOBJECT);

    return dict_find(dict, pstrbuf(key), pstrlen(key));
}

pstrobj_t *pstrobj_dict_gets(
    const pstrobj_t *dict, const char *key, size_t length
) {
    if (!key)
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    pstring_t tmp;
    pstrwrap(&tmp, (char *)key, length, 0);
    return pstrobj_dict_get(dict, &tmp);
}

/* ==================================================================
   JSON Pointer queries
   ================================================================== */

static const pstring_t *query_escape(pstring_t *dst, pstring_t *src) {
    char *esc;

    if (!(esc = pstrchr(src, '~')))
        return src;

    pstrclear(dst);

    do {
        if (esc + 1 == pstrend(src))
            return NULL;

        /* a length of 0 would mean strlen */
        if (esc > pstrbuf(src))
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

        pstrldrop(src, esc - pstrbuf(src) + 2);
    } while ((esc = pstrchr(src, '~')));

    pstrcat(dst, src);
    return dst;
}

/* Parses a list index token: digits only, no sign or leading zero. */
static int query_index(const pstring_t *chunk, size_t *out) {
    size_t len = pstrlen(chunk);
    size_t value = 0;

    if (len == 0 || (len > 1 && pstrget(chunk, 0) == '0'))
        return PSTRING_EINVAL;

    for (size_t i = 0; i < len; i++) {
        char c = pstrget(chunk, i);

        if (c < '0' || c > '9' || value > (SIZE_MAX - 9) / 10)
            return PSTRING_EINVAL;

        value = value * 10 + (size_t)(c - '0');
    }

    *out = value;
    return PSTRING_OK;
}

static pstrobj_t *query_next(pstrobj_t *curr, const pstring_t *chunk) {
    if (curr->type == PSTROBJ_DICT)
        return dict_find(curr, pstrbuf(chunk), pstrlen(chunk));

    if (curr->type != PSTROBJ_LIST)
        return NULL;

    if (pstrequals(chunk, "-", 1))
        return curr->as.container.tail;

    size_t index;
    if (query_index(chunk, &index))
        return NULL;

    return list_at(curr, index);
}

/* The step of `pstrobj_query_create`: finds or makes `chunk` in `curr`. */
static pstrobj_t *query_make(pstrobj_t *curr, const pstring_t *chunk, int *rc) {
    pstrobj_t *next;
    size_t index;

    if (curr->type == PSTROBJ_NULL)
        curr->type = PSTROBJ_DICT;

    if (curr->type == PSTROBJ_DICT) {
        next = dict_find(curr, pstrbuf(chunk), pstrlen(chunk));
        if (!next && !(next = dict_add(curr, pstrbuf(chunk), pstrlen(chunk))))
            *rc = PSTRING_ENOMEM;
        return next;
    }

    if (curr->type != PSTROBJ_LIST) {
        *rc = PSTRING_ENOENT;
        return NULL;
    }

    if (pstrequals(chunk, "-", 1)) {
        index = curr->as.container.count;
    } else if (query_index(chunk, &index) || index > curr->as.container.count) {
        *rc = PSTRING_ENOENT;
        return NULL;
    }

    if (index < curr->as.container.count)
        return list_at(curr, index);

    if (!(next = pstrobj__new(curr->allocator))) {
        *rc = PSTRING_ENOMEM;
        return NULL;
    }

    link_node(curr, NULL, next);
    return next;
}

/* Follows `query` from `obj`, creating what is missing when `create`. */
static pstrobj_t *query_walk(
    pstrobj_t *obj, const char *query, int create, int *rc
) {
    pstring_t search;
    pstrwrap(&search, (char *)query, 0, 0);

    if (pstrlen(&search) == 0)
        return obj;

    if (pstrget(&search, 0) != '/') {
        *rc = PSTRING_EINVAL;
        return NULL;
    }
    pstrldrop(&search, 1);

    pstring_t unescaped, escaped = { 0 };
    char *sep, *end = pstrend(&search);

    const pstring_t *chunk;
    pstrobj_t *curr = obj;

    /* `escaped` is freed if unescaping throws; the callers report it */
    pstr__guard_t guard;
    pstr__guard_begin(&guard);

    do {
        sep = pstrchr(&search, '/');
        pstrrange(&unescaped, NULL, pstrbuf(&search), sep ? sep : end);
        if (!(chunk = query_escape(&escaped, &unescaped))) {
            *rc = PSTRING_EINVAL;
            curr = NULL;
            break;
        }

        curr = create ? query_make(curr, chunk, rc) : query_next(curr, chunk);
        pstrldrop(&search, (sep ? sep + 1 : end) - pstrbuf(&search));
    } while (sep && curr);

    pstrfree(&escaped);
    pstr__guard_end(&guard);
    return curr;
}

pstrobj_t *pstrobj_query(const pstrobj_t *obj, const char *query) {
    if (!obj || !query)
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    int rc = PSTRING_OK;
    pstrobj_t *res = query_walk((pstrobj_t *)obj, query, PSTRING_FALSE, &rc);
    return rc ? PSTRTHROW_NULL(rc) : res;
}

pstrobj_t *pstrobj_query_create(pstrobj_t *obj, const char *query) {
    if (!obj || !query)
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    int rc = PSTRING_OK;
    pstrobj_t *res = query_walk(obj, query, PSTRING_TRUE, &rc);
    return res ? res : PSTRTHROW_NULL(rc ? rc : PSTRING_ENOENT);
}

void *pstrobj_query_value(const pstrobj_t *obj, const char *query) {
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
    case PSTROBJ_ULONG:
        return &res->as.ulong_;
    case PSTROBJ_DOUBLE:
        return &res->as.double_;
    case PSTROBJ_STRING:
        return &res->as.string;
    case PSTROBJ_POINTER:
        return &res->as.pointer;
    case PSTROBJ_TOML_DATETIME:
        return &res->as.toml_datetime;
    case PSTROBJ_LIST:
        return res->child;
    case PSTROBJ_DICT:
        return res->child;
    default:
        return PSTRTHROW_NULL(PSTRING_EOBJECT);
    }
}

/* ==================================================================
   copying, comparing and merging
   ================================================================== */

/* Makes the value of `dst`, a null object, a deep copy of `src`. */
static int copy_value(pstrobj_t *dst, const pstrobj_t *src, int depth) {
    pstring_t str = { 0 };
    int rc;

    switch (src->type) {
    case PSTROBJ_NULL:
        return PSTRING_OK;
    case PSTROBJ_BOOL:
        dst->as.bool_ = src->as.bool_;
        break;
    case PSTROBJ_LONG:
        dst->as.long_ = src->as.long_;
        break;
    case PSTROBJ_ULONG:
        dst->as.ulong_ = src->as.ulong_;
        break;
    case PSTROBJ_DOUBLE:
        dst->as.double_ = src->as.double_;
        break;
    case PSTROBJ_POINTER:
        dst->as.pointer = src->as.pointer;
        break;
    case PSTROBJ_TOML_DATETIME:
        dst->as.toml_datetime = src->as.toml_datetime;
        break;
    case PSTROBJ_STRING:
        if (pstrdup(&str, src->as.string, dst->allocator))
            return PSTRING_ENOMEM;
        assign_string(dst, &str, PSTRING_FALSE);
        return PSTRING_OK;
    case PSTROBJ_LIST:
    case PSTROBJ_DICT:
        if (depth >= PSTROBJ_MAX_DEPTH)
            return PSTRING_ERANGE;

        dst->type = src->type;

        for (const pstrobj_t *c = src->child; c; c = c->next) {
            pstrobj_t *item = pstrobj__new(dst->allocator);

            if (!item)
                return PSTRING_ENOMEM;

            if (c->key) {
                pstring_t key = { 0 };

                if (pstrdup(&key, c->key, dst->allocator)) {
                    release_node(item);
                    return PSTRING_ENOMEM;
                }
                pstrobj__set_key(item, &key);
            }

            if ((rc = copy_value(item, c, depth + 1))
                || (rc = pstrobj__append(dst, item))) {
                pstrobj_free(item);
                return rc;
            }
        }

        return PSTRING_OK;
    default:
        return PSTRING_EINVAL;
    }

    dst->type = src->type;
    return PSTRING_OK;
}

int pstrobj__assign(pstrobj_t *dst, const pstrobj_t *src) {
    reset_value(dst);
    return copy_value(dst, src, 0);
}

pstrobj_t *pstrobj_clone(const pstrobj_t *obj, allocator_t *allocator) {
    if (!obj)
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    /* `copy` is freed if copying throws */
    pstr__guard_t guard;
    pstr__guard_begin(&guard);

    pstrobj_t *copy = pstrobj__new(allocator ? allocator : obj->allocator);
    int rc = copy ? PSTRING_OK : PSTRING_ENOMEM;

    if (copy && obj->key) {
        pstring_t key = { 0 };

        if ((rc = pstrdup(&key, obj->key, copy->allocator)))
            rc = PSTRING_ENOMEM;
        else
            pstrobj__set_key(copy, &key);
    }

    if (!rc)
        rc = copy_value(copy, obj, 0);

    if (rc) {
        pstrobj_free(copy);
        PSTR__GUARD_THROW(&guard, rc);
        return NULL;
    }

    pstr__guard_end(&guard);
    return copy;
}

static int numbers_equal(const pstrobj_t *a, const pstrobj_t *b) {
    int64_t x, y;
    uint64_t ux, uy;

    if (a->type == PSTROBJ_DOUBLE && b->type == PSTROBJ_DOUBLE)
        return a->as.double_ == b->as.double_;

    /* One of them is an integer: equal only to an integral double. */
    if (!read_int64(a, &x))
        return !read_int64(b, &y) && x == y;
    return !read_uint64(a, &ux) && !read_uint64(b, &uy) && ux == uy;
}

static int is_number(const pstrobj_t *obj) {
    return obj->type == PSTROBJ_LONG || obj->type == PSTROBJ_ULONG
        || obj->type == PSTROBJ_DOUBLE;
}

static int equal_value(const pstrobj_t *a, const pstrobj_t *b, int depth) {
    if (is_number(a) && is_number(b))
        return numbers_equal(a, b);

    if (a->type != b->type)
        return PSTRING_FALSE;

    switch (a->type) {
    case PSTROBJ_NULL:
        return PSTRING_TRUE;
    case PSTROBJ_BOOL:
        return a->as.bool_ == b->as.bool_;
    case PSTROBJ_POINTER:
        return a->as.pointer == b->as.pointer;
    case PSTROBJ_TOML_DATETIME: {
        const pstrobj_toml_datetime_t *x = &a->as.toml_datetime;
        const pstrobj_toml_datetime_t *y = &b->as.toml_datetime;

        return x->kind == y->kind && x->year == y->year && x->month == y->month
            && x->day == y->day && x->hour == y->hour && x->minute == y->minute
            && x->second == y->second && x->nanosecond == y->nanosecond
            && x->offset == y->offset;
    }
    case PSTROBJ_STRING:
        return pstrequal(a->as.string, b->as.string);
    case PSTROBJ_LIST:
    case PSTROBJ_DICT:
        break;
    default:
        return PSTRING_FALSE;
    }

    if (depth >= PSTROBJ_MAX_DEPTH
        || a->as.container.count != b->as.container.count)
        return PSTRING_FALSE;

    const pstrobj_t *x = a->child, *y = b->child;

    for (; x; x = x->next) {
        if (a->type == PSTROBJ_DICT)
            y = dict_find(b, pstrbuf(x->key), pstrlen(x->key));

        if (!y || !equal_value(x, y, depth + 1))
            return PSTRING_FALSE;

        if (a->type == PSTROBJ_LIST)
            y = y->next;
    }

    return PSTRING_TRUE;
}

int pstrobj_equal(const pstrobj_t *a, const pstrobj_t *b) {
    if (!a || !b)
        return a == b;

    return equal_value(a, b, 0);
}

static const pstrobj_t *tree_root(const pstrobj_t *obj) {
    while (obj->parent)
        obj = obj->parent;
    return obj;
}

static int merge_value(pstrobj_t *target, const pstrobj_t *patch, int depth) {
    if (patch->type != PSTROBJ_DICT) {
        reset_value(target);
        return copy_value(target, patch, depth);
    }

    if (depth >= PSTROBJ_MAX_DEPTH)
        return PSTRING_ERANGE;

    if (target->type != PSTROBJ_DICT) {
        reset_value(target);
        target->type = PSTROBJ_DICT;
    }

    for (const pstrobj_t *p = patch->child; p; p = p->next) {
        const char *key = pstrbuf(p->key);
        size_t len = pstrlen(p->key);
        pstrobj_t *item = dict_find(target, key, len);
        int rc;

        if (p->type == PSTROBJ_NULL) {
            pstrobj_free(item);
            continue;
        }

        if (!item && !(item = dict_add(target, key, len)))
            return PSTRING_ENOMEM;

        if ((rc = merge_value(item, p, depth + 1)))
            return rc;
    }

    return PSTRING_OK;
}

int pstrobj_merge(pstrobj_t *target, const pstrobj_t *patch) {
    if (!target || !patch || tree_root(target) == tree_root(patch))
        return PSTRTHROW_EINVAL;

    /* new items are freed if copying them throws */
    pstr__guard_t guard;
    pstr__guard_begin(&guard);

    int rc = merge_value(target, patch, 0);
    return PSTR__GUARD_THROW(&guard, rc);
}
