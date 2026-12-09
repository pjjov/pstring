/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

/* Loops over vectors, included by simd.c once for each instruction set.
   No include guard: every inclusion defines a new set of functions.

   Before including it, define:
   - LOOP_ISA      suffix of the generated functions (`sse2`, `avx2`, ...)
   - LOOP_WIDTH    vector width in bytes, at most 32
   - LOOP_TARGET   function attributes, such as `target("avx2")`, or nothing
   - LOOP_CHR      uint32_t (const char *buffer, int ch): mask of bytes == ch
   - LOOP_HIGH     uint32_t (const char *buffer): mask of bytes >= 0x80
   - LOOP_FLIP     void (char *dst, const char *src, char first): flips the
                   case of the 26 letters from `first`
   - LOOP_SET      optional, uint32_t (const char *buffer, const pstr_set_t *)
                   mask of the bytes in the set
   - LOOP_SHORT    optional, the suffix of narrower loops that take inputs
                   shorter than one vector

   Main loops look at four vectors per iteration. Searches finish with one
   vector that overlaps the bytes already checked, instead of a scalar
   loop, whenever the input is at least one vector long. */

#define LOOP_CAT2(a, b) a##_##b
#define LOOP_CAT(a, b) LOOP_CAT2(a, b)
#define LOOP_FN(name) LOOP_CAT(name, LOOP_ISA)
#define LOOP_KEEP pstr__width_mask(LOOP_WIDTH)

#ifdef LOOP_SHORT
    #define LOOP_DELEGATE(name, ...)                        \
        if (length < LOOP_WIDTH)                            \
            return LOOP_CAT(name, LOOP_SHORT)(__VA_ARGS__);
#else
    #define LOOP_DELEGATE(name, ...)
#endif

/** Index of the last byte equal to `ch`, or `length`. */
LOOP_TARGET static size_t LOOP_FN(pstr__rchr)(
    const char *buffer, size_t length, int ch
) {
    LOOP_DELEGATE(pstr__rchr, buffer, length, ch)
    size_t left = length;

    for (; left >= 4 * LOOP_WIDTH; left -= 4 * LOOP_WIDTH) {
        const char *base = buffer + left - 4 * LOOP_WIDTH;
        uint32_t d = LOOP_CHR(base + 3 * LOOP_WIDTH, ch);
        uint32_t c = LOOP_CHR(base + 2 * LOOP_WIDTH, ch);
        uint32_t b = LOOP_CHR(base + LOOP_WIDTH, ch);
        uint32_t a = LOOP_CHR(base, ch);

        if (a | b | c | d) {
            if (d)
                return (size_t)(base - buffer) + 3 * LOOP_WIDTH
                    + pstr__last_bit(d);
            if (c)
                return (size_t)(base - buffer) + 2 * LOOP_WIDTH
                    + pstr__last_bit(c);
            if (b)
                return (size_t)(base - buffer) + LOOP_WIDTH + pstr__last_bit(b);
            return (size_t)(base - buffer) + pstr__last_bit(a);
        }
    }

    for (; left >= LOOP_WIDTH; left -= LOOP_WIDTH) {
        uint32_t hits = LOOP_CHR(buffer + left - LOOP_WIDTH, ch);
        if (hits)
            return left - LOOP_WIDTH + pstr__last_bit(hits);
    }

    if (left > 0 && length >= LOOP_WIDTH) {
        /* the first vector, keeping the bytes before `left` */
        uint32_t hits = LOOP_CHR(buffer, ch) & pstr__width_mask(left);
        return hits ? (size_t)pstr__last_bit(hits) : length;
    }

    while (left-- > 0)
        if (buffer[left] == (char)ch)
            return left;
    return length;
}

/** Number of leading bytes below 0x80. */
LOOP_TARGET static size_t LOOP_FN(pstr__ascii_span)(
    const char *str, size_t length
) {
    LOOP_DELEGATE(pstr__ascii_span, str, length)
    size_t i = 0;

    for (; length - i >= 4 * LOOP_WIDTH; i += 4 * LOOP_WIDTH) {
        uint32_t a = LOOP_HIGH(str + i);
        uint32_t b = LOOP_HIGH(str + i + LOOP_WIDTH);
        uint32_t c = LOOP_HIGH(str + i + 2 * LOOP_WIDTH);
        uint32_t d = LOOP_HIGH(str + i + 3 * LOOP_WIDTH);

        if (a | b | c | d) {
            if (a)
                return i + pf_ctz32(a);
            if (b)
                return i + LOOP_WIDTH + pf_ctz32(b);
            if (c)
                return i + 2 * LOOP_WIDTH + pf_ctz32(c);
            return i + 3 * LOOP_WIDTH + pf_ctz32(d);
        }
    }

    for (; length - i >= LOOP_WIDTH; i += LOOP_WIDTH) {
        uint32_t hits = LOOP_HIGH(str + i);
        if (hits)
            return i + pf_ctz32(hits);
    }

    if (i < length && length >= LOOP_WIDTH) {
        size_t start = length - LOOP_WIDTH;
        uint32_t hits = LOOP_HIGH(str + start) >> (i - start);
        return hits ? i + pf_ctz32(hits) : length;
    }

    while (i < length && !(str[i] & 0x80))
        i++;
    return i;
}

/** Flips the case of the ASCII letters from `first` to `first + 25`. */
LOOP_TARGET static void LOOP_FN(pstr__ascii_flip)(
    char *dst, const char *src, size_t length, char first
) {
    size_t i = 0;

    /* dst may be src, so the vectors can't overlap */
    for (; length - i >= 2 * LOOP_WIDTH; i += 2 * LOOP_WIDTH) {
        LOOP_FLIP(dst + i, src + i, first);
        LOOP_FLIP(dst + i + LOOP_WIDTH, src + i + LOOP_WIDTH, first);
    }
    for (; length - i >= LOOP_WIDTH; i += LOOP_WIDTH)
        LOOP_FLIP(dst + i, src + i, first);

#ifdef LOOP_SHORT
    LOOP_CAT(pstr__ascii_flip, LOOP_SHORT)(dst + i, src + i, length - i, first);
    return;
#endif
    for (; i < length; i++)
        dst[i] = src[i] >= first && src[i] < first + 26 ? src[i] ^ 0x20
                                                        : src[i];
}

#ifdef LOOP_SET

/** Index of the first byte whose membership in `set` is `wanted`, or
    `length`. */
LOOP_TARGET static size_t LOOP_FN(pstr__scan)(
    const char *buffer, size_t length, const pstr_set_t *set, int wanted
) {
    LOOP_DELEGATE(pstr__scan, buffer, length, set, wanted)
    uint32_t flip = wanted ? 0 : LOOP_KEEP;
    size_t i = 0;

    for (; length - i >= 4 * LOOP_WIDTH; i += 4 * LOOP_WIDTH) {
        uint32_t a = LOOP_SET(buffer + i, set) ^ flip;
        uint32_t b = LOOP_SET(buffer + i + LOOP_WIDTH, set) ^ flip;
        uint32_t c = LOOP_SET(buffer + i + 2 * LOOP_WIDTH, set) ^ flip;
        uint32_t d = LOOP_SET(buffer + i + 3 * LOOP_WIDTH, set) ^ flip;

        if (a | b | c | d) {
            if (a)
                return i + pf_ctz32(a);
            if (b)
                return i + LOOP_WIDTH + pf_ctz32(b);
            if (c)
                return i + 2 * LOOP_WIDTH + pf_ctz32(c);
            return i + 3 * LOOP_WIDTH + pf_ctz32(d);
        }
    }

    for (; length - i >= LOOP_WIDTH; i += LOOP_WIDTH) {
        uint32_t hits = LOOP_SET(buffer + i, set) ^ flip;
        if (hits)
            return i + pf_ctz32(hits);
    }

    if (i < length && length >= LOOP_WIDTH) {
        size_t start = length - LOOP_WIDTH;
        uint32_t hits = (LOOP_SET(buffer + start, set) ^ flip) >> (i - start);
        return hits ? i + pf_ctz32(hits) : length;
    }

    for (; i < length; i++)
        if (pstr__set_test(set, buffer[i]) == !!wanted)
            return i;
    return length;
}

/** Index of the last byte whose membership in `set` is `wanted`, or
    `length`. */
LOOP_TARGET static size_t LOOP_FN(pstr__rscan)(
    const char *buffer, size_t length, const pstr_set_t *set, int wanted
) {
    LOOP_DELEGATE(pstr__rscan, buffer, length, set, wanted)
    uint32_t flip = wanted ? 0 : LOOP_KEEP;
    size_t left = length;

    for (; left >= 4 * LOOP_WIDTH; left -= 4 * LOOP_WIDTH) {
        const char *base = buffer + left - 4 * LOOP_WIDTH;
        size_t at = (size_t)(base - buffer);
        uint32_t d = LOOP_SET(base + 3 * LOOP_WIDTH, set) ^ flip;
        uint32_t c = LOOP_SET(base + 2 * LOOP_WIDTH, set) ^ flip;
        uint32_t b = LOOP_SET(base + LOOP_WIDTH, set) ^ flip;
        uint32_t a = LOOP_SET(base, set) ^ flip;

        if (a | b | c | d) {
            if (d)
                return at + 3 * LOOP_WIDTH + pstr__last_bit(d);
            if (c)
                return at + 2 * LOOP_WIDTH + pstr__last_bit(c);
            if (b)
                return at + LOOP_WIDTH + pstr__last_bit(b);
            return at + pstr__last_bit(a);
        }
    }

    for (; left >= LOOP_WIDTH; left -= LOOP_WIDTH) {
        uint32_t hits = LOOP_SET(buffer + left - LOOP_WIDTH, set) ^ flip;
        if (hits)
            return left - LOOP_WIDTH + pstr__last_bit(hits);
    }

    if (left > 0 && length >= LOOP_WIDTH) {
        uint32_t hits = (LOOP_SET(buffer, set) ^ flip) & pstr__width_mask(left);
        return hits ? (size_t)pstr__last_bit(hits) : length;
    }

    while (left-- > 0)
        if (pstr__set_test(set, buffer[left]) == !!wanted)
            return left;
    return length;
}

#endif

#undef LOOP_CAT2
#undef LOOP_CAT
#undef LOOP_FN
#undef LOOP_KEEP
#undef LOOP_DELEGATE
#undef LOOP_SHORT
#undef LOOP_ISA
#undef LOOP_WIDTH
#undef LOOP_TARGET
#undef LOOP_CHR
#undef LOOP_HIGH
#undef LOOP_FLIP
#undef LOOP_SET
