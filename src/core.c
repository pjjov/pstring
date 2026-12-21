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
#include <pstring/search.h>
#include <pstring/transform.h>

#include <allocator.h>
#include <allocator_std.h>
#include <cpolyfill/macro.h>

#include <limits.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#include "utf8.h"

#define ALIGNMENT 32

#define GROWTH(old, req) (((old) + (req)) * 2 - (old))

#define PSTRING_MAX_ENV_NAME 4096

size_t pstr__nlen(const char *str, size_t max) {
    if (!str)
        return 0;

    size_t i = 0;

    for (; i < max; i++)
        if (str[i] == '\0')
            break;

    return i;
}

int pstrnew(pstring_t *out, const char *str, size_t len, allocator_t *alloc) {
    if (!out || !str)
        return PSTRTHROW_EINVAL;

    return pstrnewb(out, str, len ? len : strlen(str), alloc);
}

int pstrnewb(pstring_t *out, const char *str, size_t len, allocator_t *alloc) {
    if (!out || (!str && len > 0))
        return PSTRTHROW_EINVAL;

    if (pstralloc(out, len, alloc))
        return PSTRING_ENOMEM;

    if (len > 0)
        memcpy(pstrbuf(out), str, len);
    pstr__setlen(out, len);
    return PSTRING_OK;
}

int pstralloc(pstring_t *out, size_t capacity, allocator_t *alloc) {
    if (!out)
        return PSTRTHROW_EINVAL;

    if (!alloc) {
        alloc = &standard_allocator;
        if (capacity <= PSTRING_SSO_SIZE) {
            out->buffer = NULL;
            pstr__setlen(out, 0);
            return PSTRING_OK;
        }
    }

    capacity = PF_ALIGN_UP(capacity + 1, ALIGNMENT);
    char *buffer = allocate_aligned(alloc, capacity, ALIGNMENT);
    if (!buffer) {
        deallocate(alloc, buffer, capacity);
        return PSTRTHROW_ENOMEM;
    }

    out->base.allocator = alloc;
    out->base.capacity = capacity - 1;
    out->buffer = buffer;
    pstr__setlen(out, 0);
    return PSTRING_OK;
}

int pstrwrap(pstring_t *out, char *buffer, size_t length, size_t capacity) {
    if (!out || !buffer)
        return PSTRTHROW_EINVAL;

    if (length == 0) {
        if (capacity > 0)
            length = pstr__nlen(buffer, capacity);
        else
            length = strlen(buffer);
    }

    if (capacity == 0)
        capacity = length;

    return pstrwrapb(out, buffer, length, capacity);
}

int pstrwrapb(pstring_t *out, char *buffer, size_t length, size_t capacity) {
    if (!out || !buffer || length > capacity)
        return PSTRTHROW_EINVAL;

    out->buffer = buffer;
    out->base.allocator = NULL;
    out->base.capacity = capacity;
    out->base.length = length;
    return PSTRING_OK;
}

int pstrdup(pstring_t *out, const pstring_t *str, allocator_t *allocator) {
    if (!out || !str)
        return PSTRTHROW_EINVAL;

    pstring_t tmp;
    if (out == str) {
        tmp = *str;
        str = &tmp;
    }

    return pstrnewb(out, pstrbuf(str), pstrlen(str), allocator);
}

int pstrslice(pstring_t *out, const pstring_t *str, size_t from, size_t to) {
    if (!out || !str)
        return PSTRTHROW_EINVAL;

    if (to > pstrlen(str))
        to = pstrlen(str);
    if (from > to)
        from = to;

    out->buffer = &pstrbuf(str)[from];
    out->base.allocator = NULL;
    out->base.capacity = to - from;
    out->base.length = to - from;
    return PSTRING_OK;
}

int pstrcut(pstring_t *str, size_t from, size_t to) {
    if (!str)
        return PSTRTHROW_EINVAL;

    if (to > pstrlen(str))
        to = pstrlen(str);
    if (from > to)
        from = to;

    if (pstrowned(str)) {
        if (to - from == 0) {
            pstrclear(str);
            return PSTRING_OK;
        }

        if (from > 0)
            memmove(pstrslot(str, 0), pstrslot(str, from), to - from);
        pstr__setlen(str, to - from);
    } else {
        pstrslice(str, str, from, to);
    }

    return PSTRING_OK;
}

int pstrrange(
    pstring_t *out, const pstring_t *str, const char *from, const char *to
) {
    if (!out)
        return PSTRTHROW_EINVAL;

    if (str) {
        /* NULL or outside of `str`: the start, or the end for `to`. */
        if (!from || from < pstrbuf(str) || from > pstrend(str))
            from = pstrbuf(str);
        if (!to || to < pstrbuf(str) || to > pstrend(str))
            to = pstrend(str);
    }

    if (from > to)
        from = to;

    out->buffer = (char *)from;
    out->base.allocator = NULL;
    out->base.capacity = to - from;
    out->base.length = to - from;
    return PSTRING_OK;
}

void pstrfree(pstring_t *str) {
    if (str && pstrallocator(str)) {
        deallocate(pstrallocator(str), pstrbuf(str), pstrcap(str) + 1);
        *str = (pstring_t) { 0 };
    }
}

void pstrarray_free(pstrarray_t *array) {
    if (!array)
        return;

    for (size_t i = 0; i < array->length; i++)
        pstrfree(&array->items[i]);

    if (array->items && array->allocator) {
        deallocate(
            array->allocator, array->items, array->capacity * sizeof(pstring_t)
        );
    }

    *array = (pstrarray_t) { 0 };
}

int pstrarray_reserve(pstrarray_t *array, size_t count) {
    if (!array)
        return PSTRTHROW_EINVAL;

    if (count <= array->capacity - array->length)
        return PSTRING_OK;
    if (array->items && !array->allocator)
        return PSTRTHROW(PSTRING_ERANGE, "array is too small");
    if (count > SIZE_MAX / 4 / sizeof(pstring_t) - array->length)
        return PSTRTHROW_ENOMEM;

    allocator_t *alloc = array->allocator;
    if (!alloc)
        alloc = &standard_allocator;

    size_t capacity = (array->length + count) * 2;
    size_t old = array->capacity * sizeof(pstring_t);
    size_t size = capacity * sizeof(pstring_t);
    pstring_t *items = array->items ? reallocate(alloc, array->items, old, size)
                                    : allocate(alloc, size);

    if (!items)
        return PSTRTHROW_ENOMEM;

    array->items = items;
    array->capacity = capacity;
    array->allocator = alloc;
    return PSTRING_OK;
}

int pstrarray_push(pstrarray_t *array, const pstring_t *str) {
    if (!array || !str)
        return PSTRTHROW_EINVAL;

    /* `str` could be in the array */
    pstring_t item = *str;
    int res = pstrarray_reserve(array, 1);
    if (res)
        return res;

    array->items[array->length++] = item;
    return PSTRING_OK;
}

int pstrarray_add(pstrarray_t *array, const pstring_t *str) {
    if (!array || !str)
        return PSTRTHROW_EINVAL;

    pstring_t src = *str;
    int res = pstrarray_reserve(array, 1);
    if (res)
        return res;

    if (pstrdup(&array->items[array->length], &src, array->allocator))
        return PSTRING_ENOMEM;

    array->length++;
    return PSTRING_OK;
}

int pstrarray_adds(pstrarray_t *array, const char *str, size_t length) {
    pstring_t tmp;
    if (pstrwrap(&tmp, (char *)str, length, length))
        return PSTRING_EINVAL;
    return pstrarray_add(array, &tmp);
}

int pstrarray_insert(pstrarray_t *array, size_t index, const pstring_t *str) {
    if (!array || !str || index > array->length)
        return PSTRTHROW_EINVAL;

    /* `str` could be in the array */
    pstring_t item = *str;
    int res = pstrarray_reserve(array, 1);
    if (res)
        return res;

    memmove(
        &array->items[index + 1],
        &array->items[index],
        (array->length - index) * sizeof(pstring_t)
    );
    array->items[index] = item;
    array->length++;
    return PSTRING_OK;
}

int pstrarray_remove(pstrarray_t *array, size_t index, size_t count) {
    if (!array || index > array->length || count > array->length - index)
        return PSTRTHROW_EINVAL;

    for (size_t i = index; i < index + count; i++)
        pstrfree(&array->items[i]);

    size_t after = array->length - index - count;
    if (after > 0)
        memmove(
            &array->items[index],
            &array->items[index + count],
            after * sizeof(pstring_t)
        );

    array->length -= count;
    return PSTRING_OK;
}

int pstrarray_pop(pstrarray_t *array, pstring_t *out) {
    if (!array)
        return PSTRTHROW_EINVAL;
    if (array->length == 0)
        return PSTRING_ENOENT;

    pstring_t *last = &array->items[--array->length];
    if (out)
        *out = *last;
    else
        pstrfree(last);
    return PSTRING_OK;
}

int pstrarray_split(
    pstrarray_t *array, const pstring_t *src, const pstring_t *sep
) {
    if (!array || !src || !sep || pstrlen(sep) == 0)
        return PSTRTHROW_EINVAL;

    int res = pstrarray_reserve(array, pstrstrcount(src, sep) + 1);
    if (res)
        return res;

    pstring_t part = { 0 };
    while (pstrsplit(&part, src, sep) == PSTRING_OK)
        array->items[array->length++] = part;

    return PSTRING_OK;
}

pstring_t *pstrarray_find(const pstrarray_t *array, const pstring_t *str) {
    if (!array || !str)
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    for (size_t i = 0; i < array->length; i++)
        if (pstrequal(&array->items[i], str))
            return &array->items[i];

    return NULL;
}

/* Merges the sorted halves of `items`, using `tmp` for the left one. */
static void merge(
    pstring_t *items, size_t half, size_t count, pstring_t *tmp, pstrcmp_fn *cmp
) {
    size_t left = 0, right = half, out = 0;
    memcpy(tmp, items, half * sizeof(*tmp));

    while (left < half) {
        if (right < count && cmp(&items[right], &tmp[left]) < 0)
            items[out++] = items[right++];
        else
            items[out++] = tmp[left++];
    }
}

static void merge_sort(
    pstring_t *items, size_t count, pstring_t *tmp, pstrcmp_fn *cmp
) {
    if (count < 2)
        return;

    size_t half = count / 2;
    merge_sort(items, half, tmp, cmp);
    merge_sort(&items[half], count - half, tmp, cmp);

    if (cmp(&items[half], &items[half - 1]) < 0)
        merge(items, half, count, tmp, cmp);
}

int pstrarray_sort(pstrarray_t *array, pstrcmp_fn *cmp) {
    if (!array)
        return PSTRTHROW_EINVAL;
    if (array->length < 2)
        return PSTRING_OK;

    /* `qsort` is not stable and can't be passed `cmp` */
    size_t size = array->length / 2 * sizeof(pstring_t);
    pstring_t *tmp = allocate(&standard_allocator, size);
    if (!tmp)
        return PSTRTHROW_ENOMEM;

    merge_sort(array->items, array->length, tmp, cmp ? cmp : pstrcmp);
    deallocate(&standard_allocator, tmp, size);
    return PSTRING_OK;
}

int pstrarray_bsearch(
    const pstrarray_t *array,
    const pstring_t *str,
    pstrcmp_fn *cmp,
    size_t *index
) {
    if (!array || !str)
        return PSTRTHROW_EINVAL;
    if (!cmp)
        cmp = pstrcmp;

    /* the first position whose string isn't less than `str` */
    size_t low = 0, high = array->length;
    while (low < high) {
        size_t mid = low + (high - low) / 2;
        if (cmp(&array->items[mid], str) < 0)
            low = mid + 1;
        else
            high = mid;
    }

    if (index)
        *index = low;
    return low < array->length && cmp(&array->items[low], str) == 0
        ? PSTRING_TRUE
        : PSTRING_FALSE;
}

int pstrdump(const pstring_t *str, char *buffer, size_t size) {
    if (!str || !buffer || size == 0)
        return PSTRING_EINVAL;
    if (pstrlen(str) >= size)
        return PSTRING_ENOMEM;

    if (pstrlen(str) != 0)
        memcpy(buffer, pstrbuf(str), pstrlen(str));
    buffer[pstrlen(str)] = '\0';
    return PSTRING_OK;
}

int pstrreserve(pstring_t *str, size_t count) {
    if (!str)
        return PSTRTHROW_EINVAL;

    if (count > 0 && pstrlen(str) + count > pstrcap(str))
        if (pstrgrow(str, GROWTH(pstrlen(str), count)))
            return PSTRING_ENOMEM;

    return PSTRING_OK;
}

int pstrgrow(pstring_t *str, size_t count) {
    if (!str || count == 0 || (!pstrsso(str) && !pstrallocator(str)))
        return PSTRTHROW_EINVAL;

    if (pstrsso(str)) {
        pstring_t tmp;
        if (pstralloc(&tmp, PSTRING_SSO_SIZE + count, NULL))
            return PSTRING_ENOMEM;

        memcpy(pstrbuf(&tmp), str->sso.buffer, PSTRING_SSO_SIZE + 1);
        tmp.base.length = str->sso.length;
        *str = tmp;
        return PSTRING_OK;
    }

    size_t old = pstrcap(str) + 1;
    size_t capacity = PF_ALIGN_UP(old + count, ALIGNMENT);
    char *buffer = reallocate(pstrallocator(str), pstrbuf(str), old, capacity);

    if (!buffer)
        return PSTRTHROW_ENOMEM;

    str->buffer = buffer;
    str->base.capacity = capacity - 1;
    return PSTRING_OK;
}

int pstrshrink(pstring_t *str) {
    if (!str || !pstrallocator(str))
        return PSTRTHROW_EINVAL;

    size_t old = pstrcap(str) + 1;
    size_t capacity = PF_ALIGN_UP(pstrlen(str) + 1, ALIGNMENT);
    char *buffer = reallocate(pstrallocator(str), pstrbuf(str), old, capacity);

    if (!buffer)
        return PSTRTHROW_ENOMEM;

    str->buffer = buffer;
    str->base.capacity = capacity - 1;
    return PSTRING_OK;
}

int pstrequals(const pstring_t *left, const char *right, size_t length) {
    pstring_t tmp;
    if (pstrwrap(&tmp, (char *)right, length, length))
        return PSTRING_FALSE;
    return pstrequal(left, &tmp);
}

int pstrequalb(const pstring_t *left, const char *right, size_t length) {
    pstring_t tmp = { 0 };
    if (length > 0 && pstrwrapb(&tmp, (char *)right, length, length))
        return PSTRING_FALSE;
    return pstrequal(left, &tmp);
}

static inline unsigned char fold_ascii(char chr) {
    unsigned char c = (unsigned char)chr;
    return c >= 'A' && c <= 'Z' ? c | 0x20 : c;
}

int pstrcaseequal_ascii(const pstring_t *left, const pstring_t *right) {
    if (left == right)
        return PSTRING_TRUE;

    size_t length = pstrlen(left);
    if (length != pstrlen(right))
        return PSTRING_FALSE;
    if (length == 0)
        return PSTRING_TRUE;

    const char *l = pstrbuf(left);
    const char *r = pstrbuf(right);

    for (size_t i = 0; i < length; i++)
        if (fold_ascii(l[i]) != fold_ascii(r[i]))
            return PSTRING_FALSE;

    return PSTRING_TRUE;
}

int pstrcaseequals_ascii(
    const pstring_t *left, const char *right, size_t length
) {
    pstring_t tmp;
    if (pstrwrap(&tmp, (char *)right, length, length))
        return PSTRING_FALSE;
    return pstrcaseequal_ascii(left, &tmp);
}

int pstrcaseequalb_ascii(
    const pstring_t *left, const char *right, size_t length
) {
    pstring_t tmp = { 0 };
    if (length > 0 && pstrwrapb(&tmp, (char *)right, length, length))
        return PSTRING_FALSE;
    return pstrcaseequal_ascii(left, &tmp);
}

int pstrcmps(const pstring_t *left, const char *right, size_t length) {
    pstring_t tmp;
    if (pstrwrap(&tmp, (char *)right, length, length))
        return PSTRING_EINVAL;
    return pstrcmp(left, &tmp);
}

int pstrcmpb(const pstring_t *left, const char *right, size_t length) {
    pstring_t tmp = { 0 };
    if (length > 0 && pstrwrapb(&tmp, (char *)right, length, length))
        return PSTRING_EINVAL;
    return pstrcmp(left, &tmp);
}

/* Natural order */

static int nat_isdigit(unsigned char c) { return c >= '0' && c <= '9'; }

static unsigned char nat_lower(unsigned char c, int nocase) {
    return nocase && c >= 'A' && c <= 'Z' ? (unsigned char)(c + 'a' - 'A') : c;
}

/** Compares bytewise, folding ASCII case if `nocase` is set. Used to order
    strings that are equal in natural order. */
static int nat_bytes(
    const pstring_t *left, const pstring_t *right, int nocase
) {
    const unsigned char *a = (const unsigned char *)pstrbuf(left);
    const unsigned char *b = (const unsigned char *)pstrbuf(right);
    size_t alen = pstrlen(left);
    size_t blen = pstrlen(right);

    for (size_t i = 0; i < alen && i < blen; i++) {
        unsigned char x = nat_lower(a[i], nocase);
        unsigned char y = nat_lower(b[i], nocase);
        if (x != y)
            return x < y ? -1 : 1;
    }
    return alen < blen ? -1 : alen > blen;
}

static int nat_compare(
    const pstring_t *left, const pstring_t *right, int nocase
) {
    const unsigned char *a = (const unsigned char *)pstrbuf(left);
    const unsigned char *b = (const unsigned char *)pstrbuf(right);
    size_t alen = pstrlen(left);
    size_t blen = pstrlen(right);
    size_t i = 0, j = 0;

    while (i < alen && j < blen) {
        if (nat_isdigit(a[i]) && nat_isdigit(b[j])) {
            /* skip leading zeros, then the longer number is larger and
               numbers of the same length compare digit by digit */
            while (i < alen && a[i] == '0')
                i++;
            while (j < blen && b[j] == '0')
                j++;

            size_t as = i, bs = j;
            while (i < alen && nat_isdigit(a[i]))
                i++;
            while (j < blen && nat_isdigit(b[j]))
                j++;

            size_t an = i - as, bn = j - bs;
            if (an != bn)
                return an < bn ? -1 : 1;

            int rc = memcmp(a + as, b + bs, an);
            if (rc)
                return rc < 0 ? -1 : 1;
            continue;
        }

        unsigned char x = nat_lower(a[i], nocase);
        unsigned char y = nat_lower(b[j], nocase);
        if (x != y)
            return x < y ? -1 : 1;
        i++, j++;
    }

    if (i < alen || j < blen)
        return i < alen ? 1 : -1;

    /* equal apart from leading zeros (or case) */
    int rc = nat_bytes(left, right, nocase);
    return rc || !nocase ? rc : nat_bytes(left, right, 0);
}

int pstrnatcmp(const pstring_t *left, const pstring_t *right) {
    if (left == right)
        return 0;
    return nat_compare(left, right, 0);
}

int pstrnatcasecmp(const pstring_t *left, const pstring_t *right) {
    if (left == right)
        return 0;
    return nat_compare(left, right, 1);
}

int pstrcpy(pstring_t *dst, const pstring_t *src) {
    if (!dst || !src)
        return PSTRTHROW_EINVAL;

    pstr__setlen(dst, 0);
    return pstrcat(dst, src);
}

/* Stores the characters of `str` in `keys`, returning their number. */
static size_t split_chars(const pstring_t *str, uint32_t *keys) {
    const char *chr = pstrbuf(str);
    const char *end = pstrend(str);
    size_t count = 0;

    while (chr < end) {
        size_t size = pstr__utf8_len(chr, end);
        keys[count++] = pstr__utf8_key(chr, size);
        chr += size;
    }

    return count;
}

/* The optimal string alignment distance, with three rows of `rcount + 1`. */
static int distance(
    const uint32_t *left,
    size_t lcount,
    const uint32_t *right,
    size_t rcount,
    int *rows
) {
#define MIN3(a, b, c) (PF_MIN(PF_MIN((a), (b)), (c)))
    int *transpose = rows;
    int *prev = rows + (rcount + 1);
    int *curr = rows + 2 * (rcount + 1);

    for (size_t j = 0; j <= rcount; j++)
        prev[j] = (int)j;

    for (size_t i = 1; i <= lcount; i++) {
        curr[0] = (int)i;

        for (size_t j = 1; j <= rcount; j++) {
            int cost = left[i - 1] == right[j - 1] ? 0 : 1;

            curr[j] = MIN3(curr[j - 1] + 1, prev[j] + 1, prev[j - 1] + cost);

            if (i > 1 && j > 1 && left[i - 1] == right[j - 2]
                && left[i - 2] == right[j - 1]) {
                curr[j] = PF_MIN(curr[j], transpose[j - 2] + cost);
            }
        }

        int *tmp = transpose;
        transpose = prev;
        prev = curr;
        curr = tmp;
    }

    return prev[rcount];
}

/* Strings up to this many bytes are measured without allocating memory. */
#define PSTRDISTANCE_STACK 256

int pstrdistance(const pstring_t *left, const pstring_t *right) {
    if (!left || !right)
        return PSTRTHROW_EINVAL;

    /* characters are never more than bytes */
    size_t lbytes = pstrlen(left), rbytes = pstrlen(right);
    uint32_t stack_keys[2 * PSTRDISTANCE_STACK];
    int stack_rows[3 * (PSTRDISTANCE_STACK + 1)];
    uint32_t *keys = stack_keys;
    int *rows = stack_rows;

    size_t key_bytes = (lbytes + rbytes) * sizeof(uint32_t);
    size_t row_bytes = 3 * (rbytes + 1) * sizeof(int);
    int heap = lbytes > PSTRDISTANCE_STACK || rbytes > PSTRDISTANCE_STACK;

    if (heap) {
        keys = allocate(&standard_allocator, key_bytes);
        rows = allocate(&standard_allocator, row_bytes);
        if (!keys || !rows) {
            if (keys)
                deallocate(&standard_allocator, keys, key_bytes);
            if (rows)
                deallocate(&standard_allocator, rows, row_bytes);
            return PSTRTHROW_ENOMEM;
        }
    }

    size_t lcount = split_chars(left, keys);
    size_t rcount = split_chars(right, keys + lcount);
    int result = distance(keys, lcount, keys + lcount, rcount, rows);

    if (heap) {
        deallocate(&standard_allocator, keys, key_bytes);
        deallocate(&standard_allocator, rows, row_bytes);
    }
    return result;
}

#ifdef PSTRING_USE_XXHASH

    #include <xxhash.h>

size_t pstrhash(const pstring_t *str) {
    return XXH3_64bits(pstrbuf(str), pstrlen(str));
}

#else

size_t pstrhash(const pstring_t *str) {
    #if SIZE_MAX == 0xFFFFFFFFFFFFFFFFull
        #define HASH_FNV_PRIME 0x00000100000001b3ull
        #define HASH_FNV_OFFSET 0xcbf29ce484222325ull
    #elif SIZE_MAX == 0xFFFFFFFFull
        #define HASH_FNV_PRIME 0x01000193ull
        #define HASH_FNV_OFFSET 0x811c9dc5ull
    #endif

    size_t hash = HASH_FNV_OFFSET;
    size_t length = pstrlen(str);
    const char *bytes = pstrbuf(str);

    while (length--) {
        hash ^= (size_t)(unsigned char)*bytes++;
        hash *= HASH_FNV_PRIME;
    }

    return hash;
}

#endif

int pstrterm(pstring_t *str, allocator_t *allocator) {
    if (!str)
        return PSTRING_EINVAL;
    if (pstristerm(str))
        return PSTRING_OK;

    return pstrdup(str, str, allocator);
}

char *pstrterms(const pstring_t *str, char *buffer, size_t size) {
    if (!str)
        return NULL;
    if (pstristerm(str))
        return pstrbuf(str);
    if (pstrlen(str) >= size)
        return NULL;

    if (pstrlen(str) > 0)
        memcpy(buffer, pstrbuf(str), pstrlen(str));
    buffer[pstrlen(str)] = '\0';
    return buffer;
}

int pstrenv(pstring_t *out, const pstring_t *name) {
    if (!out || !name)
        return PSTRING_EINVAL;

    char tmp[PSTRING_MAX_ENV_NAME];
    const char *cname = pstrterms(name, tmp, PSTRING_MAX_ENV_NAME);

    if (!cname)
        return PSTRING_ENOMEM;

    const char *value = getenv(cname);

    if (value) {
        pstrwrap(out, (char *)value, 0, 0);
        return PSTRING_OK;
    }

    *out = (pstring_t) { 0 };
    return PSTRING_ENOENT;
}
