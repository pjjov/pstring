/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include <pstring/core.h>
#include <pstring/pack.h>

#include <cpolyfill/endian.h>

#include <float.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* The largest size of packed data. It leaves room for growing the string, so
   that sums of two sizes and those in pstrreserve can't overflow. */
#define PACK_MAX (SIZE_MAX / 8)

enum pack_kind {
    PACK_ONE,    /* a single value */
    PACK_ARRAY,  /* a pointer to `count` values */
    PACK_SKIP,   /* `count` bytes of padding */
    PACK_STRING, /* a string in a field of `count` bytes */
    PACK_PREFIX, /* a string after its length, an integer of type `type` */
    PACK_REST,   /* a string that takes the rest */
};

typedef struct pack_item_t {
    enum pack_kind kind;
    char type;
    size_t width; /* of one value or of the length, in bytes */
    size_t count;
} pack_item_t;

/* A list that can be passed by pointer, even if va_list is an array. */
typedef struct pack_args_t {
    va_list list;
} pack_args_t;

/* An argument of pstrpack: a value as its bits, an array or a string. */
typedef struct pack_value_t {
    uint64_t bits;
    const void *array;
    const pstring_t *str;
} pack_value_t;

static size_t pack_width(char type) {
    switch (type) {
        /* clang-format off */
    case 'x': case 's': case 'b': case 'B': case '?': return 1;
    case 'h': case 'H':                               return 2;
    case 'i': case 'I': case 'f':                     return 4;
    case 'q': case 'Q': case 'd':                     return 8;
    default:                                          return 0;
        /* clang-format on */
    }
}

/* Reads the byte order at the start of a format. */
static int pack_order(const char **fmt, bool *big) {
    switch (*(*fmt)++) {
        /* clang-format off */
    case '<': *big = false;         return PSTRING_OK;
    case '>':
    case '!': *big = true;          return PSTRING_OK;
    case '=': *big = PF_ENDIAN_BIG; return PSTRING_OK;
    default:                        return PSTRING_EINVAL;
        /* clang-format on */
    }
}

/* Reads the next item of a format. Returns PSTRING_FALSE at the end. */
static int pack_next(const char **fmt, pack_item_t *item) {
    const char *chr = *fmt;
    bool counted = false, large = false;

    while (*chr == ' ' || (*chr >= '\t' && *chr <= '\r'))
        chr++;
    if (!*chr)
        return PSTRING_FALSE;

    if (chr[0] == '*') {
        /* nothing can follow the rest */
        if (chr[1] != 's')
            return PSTRING_EINVAL;
        chr += 2;
        while (*chr == ' ' || (*chr >= '\t' && *chr <= '\r'))
            chr++;
        if (*chr)
            return PSTRING_EINVAL;

        *item = (pack_item_t) { PACK_REST, 's', 0, 0 };
        *fmt = chr;
        return PSTRING_TRUE;
    }

    size_t count = 0;
    for (; *chr >= '0' && *chr <= '9'; chr++) {
        counted = true;
        if (count > PACK_MAX / 10)
            large = true;
        else
            count = count * 10 + (size_t)(*chr - '0');
    }

    item->type = *chr++;
    item->width = pack_width(item->type);
    item->count = counted ? count : 1;
    if (item->width == 0)
        return PSTRING_EINVAL;

    if (*chr == '/') {
        if (counted || !strchr("BHIQ", item->type) || chr[1] != 's')
            return PSTRING_EINVAL;
        chr += 2;
        item->kind = PACK_PREFIX;
    } else if (item->type == 'x') {
        item->kind = PACK_SKIP;
    } else if (item->type == 's') {
        item->kind = PACK_STRING;
    } else {
        item->kind = counted ? PACK_ARRAY : PACK_ONE;
    }

    if (large || item->count > PACK_MAX / item->width)
        return PSTRING_ERANGE;

    *fmt = chr;
    return PSTRING_TRUE;
}

static void pack_store(char *out, uint64_t bits, size_t width, bool big) {
    switch (width) {
    case 1:
        *(unsigned char *)out = (unsigned char)bits;
        break;
    case 2:
        big ? pf_store_be16(out, (uint16_t)bits)
            : pf_store_le16(out, (uint16_t)bits);
        break;
    case 4:
        big ? pf_store_be32(out, (uint32_t)bits)
            : pf_store_le32(out, (uint32_t)bits);
        break;
    default:
        big ? pf_store_be64(out, bits) : pf_store_le64(out, bits);
        break;
    }
}

static uint64_t pack_load(const char *src, size_t width, bool big) {
    switch (width) {
        /* clang-format off */
    case 1:  return *(const unsigned char *)src;
    case 2:  return big ? pf_load_be16(src) : pf_load_le16(src);
    case 4:  return big ? pf_load_be32(src) : pf_load_le32(src);
    default: return big ? pf_load_be64(src) : pf_load_le64(src);
        /* clang-format on */
    }
}

/* Copies `count` values, changing the byte order if it's not the native one.
   Works in both directions. */
static void pack_copy(
    char *dst, const char *src, size_t count, size_t width, bool big
) {
    if (width == 1 || big == (bool)PF_ENDIAN_BIG) {
        if (count > 0)
            memcpy(dst, src, count * width);
        return;
    }

    for (size_t i = 0; i < count * width; i += width)
        pack_store(dst + i, pack_load(src + i, width, big), width, !big);
}

/* Takes a pointer to a value of the given type. */
static void *pack_pointer(pack_args_t *args, char type) {
    switch (type) {
        /* clang-format off */
    case 'b': return va_arg(args->list, int8_t *);
    case 'B': return va_arg(args->list, uint8_t *);
    case 'h': return va_arg(args->list, int16_t *);
    case 'H': return va_arg(args->list, uint16_t *);
    case 'i': return va_arg(args->list, int32_t *);
    case 'I': return va_arg(args->list, uint32_t *);
    case 'q': return va_arg(args->list, int64_t *);
    case 'Q': return va_arg(args->list, uint64_t *);
    case '?': return va_arg(args->list, bool *);
    case 'f': return va_arg(args->list, float *);
    case 'd': return va_arg(args->list, double *);
    default:  return NULL;
        /* clang-format on */
    }
}

static int pack_int(pack_args_t *args, int min, int max, uint64_t *bits) {
    int value = va_arg(args->list, int);
    *bits = (uint64_t)value;
    return value < min || value > max ? PSTRING_ERANGE : PSTRING_OK;
}

/* Takes a single value. */
static int pack_number(pack_args_t *args, char type, uint64_t *bits) {
    double number;
    float single;
    uint32_t half;

    switch (type) {
        /* clang-format off */
    case 'b': return pack_int(args, INT8_MIN, INT8_MAX, bits);
    case 'B': return pack_int(args, 0, UINT8_MAX, bits);
    case 'h': return pack_int(args, INT16_MIN, INT16_MAX, bits);
    case 'H': return pack_int(args, 0, UINT16_MAX, bits);
    case 'i': *bits = (uint64_t)va_arg(args->list, int32_t); break;
    case 'I': *bits = va_arg(args->list, uint32_t);          break;
    case 'q': *bits = (uint64_t)va_arg(args->list, int64_t); break;
    case 'Q': *bits = va_arg(args->list, uint64_t);          break;
    case '?': *bits = va_arg(args->list, int) != 0;          break;
        /* clang-format on */
    case 'f':
        number = va_arg(args->list, double);
        if (isfinite(number) && (number > FLT_MAX || number < -FLT_MAX))
            return PSTRING_ERANGE;
        single = (float)number;
        memcpy(&half, &single, sizeof(half));
        *bits = half;
        break;
    default: /* 'd' */
        number = va_arg(args->list, double);
        memcpy(bits, &number, sizeof(number));
        break;
    }
    return PSTRING_OK;
}

/* Takes the argument of an item, checks it, and stores the number of bytes
   that the item takes in `size`. */
static int pack_take(
    const pack_item_t *item,
    pack_args_t *args,
    pack_value_t *value,
    size_t *size
) {
    *size = item->count * item->width;

    switch (item->kind) {
    case PACK_SKIP:
        return PSTRING_OK;
    case PACK_ONE:
        return pack_number(args, item->type, &value->bits);
    case PACK_ARRAY:
        value->array = pack_pointer(args, item->type);
        return value->array ? PSTRING_OK : PSTRING_EINVAL;
    default:
        break;
    }

    value->str = va_arg(args->list, const pstring_t *);
    if (!value->str)
        return PSTRING_EINVAL;

    size_t length = pstrlen(value->str);
    if (item->kind == PACK_STRING)
        return length > item->count ? PSTRING_ERANGE : PSTRING_OK;
    if (length > PACK_MAX - item->width)
        return PSTRING_ERANGE;
    if (item->kind == PACK_PREFIX && item->width < sizeof(uint64_t)
        && (uint64_t)length >> (item->width * 8))
        return PSTRING_ERANGE;

    *size = item->width + length;
    return PSTRING_OK;
}

static void pack_write(
    const pack_item_t *item,
    const pack_value_t *value,
    char *out,
    size_t size,
    bool big
) {
    size_t length;

    switch (item->kind) {
    case PACK_SKIP:
        memset(out, 0, size);
        break;
    case PACK_ONE:
        pack_store(out, value->bits, item->width, big);
        break;
    case PACK_ARRAY:
        if (item->type == '?')
            for (size_t i = 0; i < item->count; i++)
                out[i] = ((const bool *)value->array)[i];
        else
            pack_copy(out, value->array, item->count, item->width, big);
        break;
    default:
        length = pstrlen(value->str);
        if (item->kind == PACK_PREFIX) {
            pack_store(out, length, item->width, big);
            out += item->width;
            size -= item->width;
        }
        if (length > 0)
            memcpy(out, pstrbuf(value->str), length);
        if (size > length)
            memset(out + length, 0, size - length);
        break;
    }
}

/* Checks the format and arguments, and adds up the size. */
static int pack_measure(const char *fmt, pack_args_t *args, size_t *total) {
    pack_item_t item;
    pack_value_t value = { 0 };
    size_t size;
    int rc;

    *total = 0;
    while ((rc = pack_next(&fmt, &item)) == PSTRING_TRUE) {
        if ((rc = pack_take(&item, args, &value, &size)))
            return rc;
        if (size > PACK_MAX - *total)
            return PSTRING_ERANGE;
        *total += size;
    }
    return rc;
}

int pstrpackv(pstring_t *dst, const char *fmt, va_list args) {
    if (!dst || !fmt)
        return PSTRTHROW_EINVAL;

    bool big;
    int rc = pack_order(&fmt, &big);
    if (rc)
        return PSTRTHROW(rc, NULL);

    pack_args_t copy;
    size_t total;
    va_copy(copy.list, args);
    rc = pack_measure(fmt, &copy, &total);
    va_end(copy.list);
    if (rc)
        return PSTRTHROW(rc, NULL);

    if (pstrreserve(dst, total))
        return PSTRING_ENOMEM;

    /* the length is set at the end, since `dst` can also be an argument */
    pack_item_t item;
    pack_value_t value = { 0 };
    size_t size;
    char *out = pstrend(dst);

    va_copy(copy.list, args);
    while (pack_next(&fmt, &item) == PSTRING_TRUE) {
        pack_take(&item, &copy, &value, &size);
        pack_write(&item, &value, out, size, big);
        out += size;
    }
    va_end(copy.list);

    if (total > 0)
        pstr__setlen(dst, pstrlen(dst) + total);
    return PSTRING_OK;
}

int pstrpack(pstring_t *dst, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int result = pstrpackv(dst, fmt, args);
    va_end(args);
    return result;
}

/* Finds the size of an item at the start of `src`, which has `left` bytes. */
static int unpack_size(
    const pack_item_t *item,
    const char *src,
    size_t left,
    bool big,
    size_t *size
) {
    *size = item->kind == PACK_REST ? left : item->count * item->width;
    if (*size > left)
        return PSTRING_ENODATA;

    if (item->kind == PACK_PREFIX) {
        uint64_t length = pack_load(src, item->width, big);
        if (length > left - item->width)
            return PSTRING_ENODATA;
        *size += (size_t)length;
    }
    return PSTRING_OK;
}

static void *unpack_take(const pack_item_t *item, pack_args_t *args) {
    if (item->kind == PACK_ONE || item->kind == PACK_ARRAY)
        return pack_pointer(args, item->type);
    return va_arg(args->list, pstring_t *);
}

/* Checks the format, arguments and data, and adds up the size. Errors of the
   format and arguments come before missing data, which may still arrive. */
static int unpack_measure(
    const char *src,
    size_t length,
    const char *fmt,
    pack_args_t *args,
    bool big,
    size_t *total
) {
    pack_item_t item;
    size_t size;
    int rc, missing = PSTRING_OK;

    *total = 0;
    while ((rc = pack_next(&fmt, &item)) == PSTRING_TRUE) {
        if (item.kind != PACK_SKIP && !unpack_take(&item, args))
            return PSTRING_EINVAL;
        if (missing)
            continue;

        missing = unpack_size(&item, src + *total, length - *total, big, &size);
        if (!missing)
            *total += size;
    }
    return rc ? rc : missing;
}

static void unpack_read(
    const pack_item_t *item, void *out, const char *src, size_t size, bool big
) {
    switch (item->kind) {
    case PACK_SKIP:
        break;
    case PACK_ONE:
    case PACK_ARRAY:
        if (item->type == '?')
            for (size_t i = 0; i < item->count; i++)
                ((bool *)out)[i] = src[i] != 0;
        else
            pack_copy(out, src, item->count, item->width, big);
        break;
    default:
        if (item->kind == PACK_PREFIX) {
            src += item->width;
            size -= item->width;
        }
        pstrwrapb(out, (char *)src, size, size);
        break;
    }
}

int pstrunpackv(
    const pstring_t *src, size_t *length, const char *fmt, va_list args
) {
    if (!src || !pstrbuf(src) || !fmt)
        return PSTRTHROW_EINVAL;

    bool big;
    int rc = pack_order(&fmt, &big);
    if (rc)
        return PSTRTHROW(rc, NULL);

    /* `src` can be replaced by an output */
    const char *data = pstrbuf(src);
    size_t available = pstrlen(src);
    size_t total;

    pack_args_t copy;
    va_copy(copy.list, args);
    rc = unpack_measure(data, available, fmt, &copy, big, &total);
    va_end(copy.list);

    if (!rc && !length && total != available)
        rc = PSTRING_EINVAL;
    if (rc)
        return PSTRTHROW(rc, NULL);

    pack_item_t item;
    size_t size, at = 0;

    va_copy(copy.list, args);
    while (pack_next(&fmt, &item) == PSTRING_TRUE) {
        void *out = item.kind == PACK_SKIP ? NULL : unpack_take(&item, &copy);
        unpack_size(&item, data + at, available - at, big, &size);
        unpack_read(&item, out, data + at, size, big);
        at += size;
    }
    va_end(copy.list);

    if (length)
        *length = total;
    return PSTRING_OK;
}

int pstrunpack(const pstring_t *src, size_t *length, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int result = pstrunpackv(src, length, fmt, args);
    va_end(args);
    return result;
}

int pstrpacksize(size_t *out, const char *fmt) {
    if (!out || !fmt)
        return PSTRTHROW_EINVAL;

    bool big;
    pack_item_t item;
    size_t total = 0;
    int rc = pack_order(&fmt, &big);
    if (rc)
        return PSTRTHROW(rc, NULL);

    while ((rc = pack_next(&fmt, &item)) == PSTRING_TRUE) {
        if (item.kind == PACK_PREFIX || item.kind == PACK_REST)
            return PSTRTHROW_EINVAL;
        if (item.count * item.width > PACK_MAX - total)
            return PSTRTHROW_ERANGE;
        total += item.count * item.width;
    }
    if (rc)
        return PSTRTHROW(rc, NULL);

    *out = total;
    return PSTRING_OK;
}
