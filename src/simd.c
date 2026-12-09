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

#include <cpolyfill/bitwise.h>
#include <cpolyfill/macro.h>
#include <cpolyfill/stdc.h>

#include <stdint.h>
#include <string.h>

/* Instruction sets

   With GCC and Clang on x86, every vector path is compiled, using function
   attributes instead of compiler flags, and the best one for the CPU is
   chosen when the library is loaded (unless PSTRING_NO_DISPATCH is
   defined). Elsewhere the flags given to the compiler decide, as `__AVX2__`
   and friends tell. */

#if (defined(__x86_64__) || defined(__i386__))                               \
    && (defined(__GNUC__) || defined(__clang__)) && !defined(PSTRING_NO_SSE) \
    && !defined(PSTRING_NO_DISPATCH)
    #define PSTRING_DISPATCH
    #include <immintrin.h>
    #define PSTRING_SSE
    #define TARGET_SSE2 __attribute__((target("sse2")))
    #ifndef PSTRING_NO_SSSE3
        #define PSTRING_SSSE3
        #define TARGET_SSSE3 __attribute__((target("ssse3")))
    #endif
    #ifndef PSTRING_NO_AVX
        #define PSTRING_AVX
        #define TARGET_AVX2 __attribute__((target("avx2")))
    #endif
#else
    #if !defined(PSTRING_NO_AVX) && defined(__AVX2__)
        #include <immintrin.h>
        #define PSTRING_AVX
    #endif
    #if !defined(PSTRING_NO_SSE) && defined(__SSE2__)
        #include <emmintrin.h>
        #define PSTRING_SSE
    #endif
    /* The nibble-lookup set matcher needs SSSE3's `pshufb`. */
    #if defined(PSTRING_SSE) && !defined(PSTRING_NO_SSSE3) && defined(__SSSE3__)
        #include <tmmintrin.h>
        #define PSTRING_SSSE3
    #endif
    /* Only for 64-bit ARM, where NEON is always present. 32-bit NEON has
       neither the 16-byte table lookup nor the horizontal add. */
    #if !defined(PSTRING_NO_NEON) && defined(__aarch64__) && defined(__ARM_NEON)
        #include <arm_neon.h>
        #define PSTRING_NEON
    #endif
    #define TARGET_SSE2
    #define TARGET_SSSE3
    #define TARGET_AVX2
#endif

/* Each configuration leaves some of the generated functions unused. */
#if defined(__GNUC__) || defined(__clang__)
    #define MAYBE_UNUSED __attribute__((unused))
#else
    #define MAYBE_UNUSED
#endif

#define PSTRING_MAX_SET 256

/** A character set is compiled once per call into two 16-byte tables, used
    by the vectorised `pshufb` or `tbl` lookup and by the scalar code alike:
    `low` for bytes below 0x80 and `high` for the others.

    Entry `i` of `low` holds a bitmask of every high nibble `h` such that the
    byte `(h << 4) | i` is a member of the set, and `high` does the same for
    `((h + 8) << 4) | i`. Both lookups give 0 for an index with the top bit
    set, so a byte only finds its row in the table that covers it. Testing a
    vector of bytes then takes three lookups, however large the set is.

    There is no separate bitmap for the scalar code: updating it made a
    chain of dependent loads and stores, as neighbouring characters share
    its bytes, which took most of the time of a call with a large set. */
typedef struct pstr_set {
    unsigned char low[16];
    unsigned char high[16];
} pstr_set_t;

static void pstr__set_build(pstr_set_t *s, const char *set, size_t length) {
    memset(s, 0, sizeof(*s));

    for (size_t i = 0; i < length; i++) {
        unsigned char c = (unsigned char)set[i];
        unsigned char *table = c < 0x80 ? s->low : s->high;
        table[c & 0x0F] |= (unsigned char)(1u << ((c >> 4) & 7));
    }
}

static inline int pstr__set_test(const pstr_set_t *s, char c) {
    unsigned char u = (unsigned char)c;
    const unsigned char *table = u < 0x80 ? s->low : s->high;
    return (table[u & 0x0F] >> ((u >> 4) & 7)) & 1;
}

/** Mask covering the `size` low bits, avoiding the undefined `1 << 32`. */
static inline uint32_t pstr__width_mask(size_t size) {
    return size >= 32 ? UINT32_MAX : (uint32_t)((1u << size) - 1);
}

/** Index of the highest set bit, i.e. the last matching byte in a block.
    `x` must be non-zero. */
static inline int pstr__last_bit(uint32_t x) {
#if defined(__GNUC__) || defined(__clang__)
    return 31 - __builtin_clz(x);
#else
    int n = 0;
    while (x >>= 1)
        n++;
    return n;
#endif
}

/* Primitives: each one looks at one vector and returns a mask with a bit
   for every byte. */

#ifdef PSTRING_AVX
TARGET_AVX2 static inline uint32_t pstr__chr_avx2(const char *buffer, int ch) {
    __m256i vec = _mm256_set1_epi8((char)ch);
    __m256i chars = _mm256_loadu_si256((const __m256i *)buffer);
    return (uint32_t)_mm256_movemask_epi8(_mm256_cmpeq_epi8(vec, chars));
}

TARGET_AVX2 static inline uint32_t pstr__high_avx2(const char *buffer) {
    return (uint32_t)_mm256_movemask_epi8(
        _mm256_loadu_si256((const __m256i *)buffer)
    );
}

TARGET_AVX2 static inline void pstr__flip_avx2(
    char *dst, const char *src, char first
) {
    __m256i vec = _mm256_loadu_si256((const __m256i *)src);
    /* ASCII bytes are never negative, so signed comparisons are fine */
    __m256i above = _mm256_cmpgt_epi8(vec, _mm256_set1_epi8((char)(first - 1)));
    __m256i below = _mm256_cmpgt_epi8(
        _mm256_set1_epi8((char)(first + 26)), vec
    );
    __m256i bit = _mm256_and_si256(
        _mm256_and_si256(above, below), _mm256_set1_epi8(0x20)
    );
    _mm256_storeu_si256((__m256i *)dst, _mm256_xor_si256(vec, bit));
}

TARGET_AVX2 static inline uint32_t pstr__set_avx2(
    const char *buffer, const pstr_set_t *s
) {
    __m256i low = _mm256_broadcastsi128_si256(
        _mm_loadu_si128((const __m128i *)s->low)
    );
    __m256i high = _mm256_broadcastsi128_si256(
        _mm_loadu_si128((const __m128i *)s->high)
    );
    __m256i bits = _mm256_setr_epi8(
        /* clang-format off */
        1, 2, 4, 8, 16, 32, 64, (char)128, 1, 2, 4, 8, 16, 32, 64, (char)128,
        1, 2, 4, 8, 16, 32, 64, (char)128, 1, 2, 4, 8, 16, 32, 64, (char)128
        /* clang-format on */
    );

    __m256i vec = _mm256_loadu_si256((const __m256i *)buffer);
    __m256i lo = _mm256_and_si256(vec, _mm256_set1_epi8((char)0x8F));
    __m256i hi = _mm256_and_si256(
        _mm256_srli_epi16(vec, 4), _mm256_set1_epi8(0x0F)
    );

    __m256i flipped = _mm256_xor_si256(lo, _mm256_set1_epi8((char)0x80));
    __m256i rows = _mm256_or_si256(
        _mm256_shuffle_epi8(low, lo), _mm256_shuffle_epi8(high, flipped)
    );
    __m256i cols = _mm256_shuffle_epi8(bits, hi);
    __m256i test = _mm256_and_si256(rows, cols);

    /* `cols` never contains a zero byte, so `test == cols` exactly when the
       row selected by the low nibble carries the high nibble's bit. */
    return (uint32_t)_mm256_movemask_epi8(_mm256_cmpeq_epi8(test, cols));
}
#endif

#ifdef PSTRING_SSE
TARGET_SSE2 static inline uint32_t pstr__chr_sse2(const char *buffer, int ch) {
    __m128i vec = _mm_set1_epi8((char)ch);
    __m128i chars = _mm_loadu_si128((const __m128i *)buffer);
    return (uint32_t)_mm_movemask_epi8(_mm_cmpeq_epi8(vec, chars));
}

TARGET_SSE2 static inline uint32_t pstr__high_sse2(const char *buffer) {
    return (uint32_t)_mm_movemask_epi8(
        _mm_loadu_si128((const __m128i *)buffer)
    );
}

TARGET_SSE2 static inline void pstr__flip_sse2(
    char *dst, const char *src, char first
) {
    __m128i vec = _mm_loadu_si128((const __m128i *)src);
    /* ASCII bytes are never negative, so signed comparisons are fine */
    __m128i above = _mm_cmpgt_epi8(vec, _mm_set1_epi8((char)(first - 1)));
    __m128i below = _mm_cmpgt_epi8(_mm_set1_epi8((char)(first + 26)), vec);
    __m128i bit = _mm_and_si128(
        _mm_and_si128(above, below), _mm_set1_epi8(0x20)
    );
    _mm_storeu_si128((__m128i *)dst, _mm_xor_si128(vec, bit));
}
#endif

#ifdef PSTRING_SSSE3
TARGET_SSSE3 static inline uint32_t pstr__set_ssse3(
    const char *buffer, const pstr_set_t *s
) {
    __m128i low = _mm_loadu_si128((const __m128i *)s->low);
    __m128i high = _mm_loadu_si128((const __m128i *)s->high);
    __m128i bits = _mm_setr_epi8(
        1, 2, 4, 8, 16, 32, 64, (char)128, 1, 2, 4, 8, 16, 32, 64, (char)128
    );

    __m128i vec = _mm_loadu_si128((const __m128i *)buffer);
    __m128i lo = _mm_and_si128(vec, _mm_set1_epi8((char)0x8F));
    __m128i hi = _mm_and_si128(_mm_srli_epi16(vec, 4), _mm_set1_epi8(0x0F));

    __m128i flipped = _mm_xor_si128(lo, _mm_set1_epi8((char)0x80));
    __m128i rows = _mm_or_si128(
        _mm_shuffle_epi8(low, lo), _mm_shuffle_epi8(high, flipped)
    );
    __m128i cols = _mm_shuffle_epi8(bits, hi);
    __m128i test = _mm_and_si128(rows, cols);

    /* a byte is a member when `rows & cols` keeps the selected bit */
    return (uint32_t)_mm_movemask_epi8(_mm_cmpeq_epi8(test, cols));
}
#endif

#ifdef PSTRING_NEON
static const uint8_t g_neon_bits[16] = {
    1, 2, 4, 8, 16, 32, 64, 128, 1, 2, 4, 8, 16, 32, 64, 128,
};

/* Counterpart of `movemask`. Every byte of `vec` must be 0 or 0xFF. */
static inline uint32_t pstr__movemask_neon(uint8x16_t vec) {
    uint8x16_t bits = vandq_u8(vec, vld1q_u8(g_neon_bits));
    return (uint32_t)vaddv_u8(vget_low_u8(bits))
        | (uint32_t)vaddv_u8(vget_high_u8(bits)) << 8;
}

static inline uint32_t pstr__chr_neon(const char *buffer, int ch) {
    uint8x16_t chars = vld1q_u8((const uint8_t *)buffer);
    return pstr__movemask_neon(vceqq_u8(chars, vdupq_n_u8((uint8_t)ch)));
}

static inline uint32_t pstr__high_neon(const char *buffer) {
    uint8x16_t chars = vld1q_u8((const uint8_t *)buffer);
    return pstr__movemask_neon(vcgeq_u8(chars, vdupq_n_u8(0x80)));
}

static inline void pstr__flip_neon(char *dst, const char *src, char first) {
    uint8x16_t vec = vld1q_u8((const uint8_t *)src);
    /* bytes below `first` wrap around to large values */
    uint8x16_t index = vsubq_u8(vec, vdupq_n_u8((uint8_t)first));
    uint8x16_t bit = vandq_u8(
        vcltq_u8(index, vdupq_n_u8(26)), vdupq_n_u8(0x20)
    );
    vst1q_u8((uint8_t *)dst, veorq_u8(vec, bit));
}

static inline uint32_t pstr__set_neon(const char *buffer, const pstr_set_t *s) {
    uint8x16_t vec = vld1q_u8((const uint8_t *)buffer);
    uint8x16_t lo = vandq_u8(vec, vdupq_n_u8(0x8F));
    uint8x16_t hi = vshrq_n_u8(vec, 4);

    uint8x16_t flipped = veorq_u8(lo, vdupq_n_u8(0x80));
    uint8x16_t rows = vorrq_u8(
        vqtbl1q_u8(vld1q_u8(s->low), lo), vqtbl1q_u8(vld1q_u8(s->high), flipped)
    );
    uint8x16_t cols = vqtbl1q_u8(vld1q_u8(g_neon_bits), hi);

    /* a byte is a member when `rows & cols` is not zero */
    return pstr__movemask_neon(vtstq_u8(rows, cols));
}
#endif

/* Loops, generated from simd_loops.h */

#ifdef PSTRING_SSE
    #define LOOP_ISA sse2
    #define LOOP_WIDTH 16
    #define LOOP_TARGET TARGET_SSE2 MAYBE_UNUSED
    #define LOOP_CHR pstr__chr_sse2
    #define LOOP_HIGH pstr__high_sse2
    #define LOOP_FLIP pstr__flip_sse2
    #include "simd_loops.h"
#endif

#ifdef PSTRING_SSSE3
    #define LOOP_ISA ssse3
    #define LOOP_WIDTH 16
    #define LOOP_TARGET TARGET_SSSE3 MAYBE_UNUSED
    #define LOOP_CHR pstr__chr_sse2
    #define LOOP_HIGH pstr__high_sse2
    #define LOOP_FLIP pstr__flip_sse2
    #define LOOP_SET pstr__set_ssse3
    #include "simd_loops.h"
#endif

#ifdef PSTRING_AVX
    #define LOOP_ISA avx2
    #define LOOP_WIDTH 32
    #define LOOP_TARGET TARGET_AVX2 MAYBE_UNUSED
    #define LOOP_CHR pstr__chr_avx2
    #define LOOP_HIGH pstr__high_avx2
    #define LOOP_FLIP pstr__flip_avx2
    #define LOOP_SET pstr__set_avx2
    #ifdef PSTRING_SSSE3
        #define LOOP_SHORT ssse3
    #endif
    #include "simd_loops.h"
#endif

#ifdef PSTRING_NEON
    #define LOOP_ISA neon
    #define LOOP_WIDTH 16
    #define LOOP_TARGET MAYBE_UNUSED
    #define LOOP_CHR pstr__chr_neon
    #define LOOP_HIGH pstr__high_neon
    #define LOOP_FLIP pstr__flip_neon
    #define LOOP_SET pstr__set_neon
    #include "simd_loops.h"
#endif

/* Scalar loops, for the paths without vectors */

MAYBE_UNUSED static size_t pstr__rchr_scalar(
    const char *buffer, size_t length, int ch
) {
    size_t left = length;
    while (left-- > 0)
        if (buffer[left] == (char)ch)
            return left;
    return length;
}

MAYBE_UNUSED static size_t pstr__ascii_span_scalar(
    const char *str, size_t length
) {
    size_t i = 0;
    while (i < length && !(str[i] & 0x80))
        i++;
    return i;
}

MAYBE_UNUSED static void pstr__ascii_flip_scalar(
    char *dst, const char *src, size_t length, char first
) {
    for (size_t i = 0; i < length; i++)
        dst[i] = src[i] >= first && src[i] < first + 26 ? src[i] ^ 0x20
                                                        : src[i];
}

MAYBE_UNUSED static size_t pstr__scan_scalar(
    const char *buffer, size_t length, const pstr_set_t *set, int wanted
) {
    for (size_t i = 0; i < length; i++)
        if (pstr__set_test(set, buffer[i]) == !!wanted)
            return i;
    return length;
}

MAYBE_UNUSED static size_t pstr__rscan_scalar(
    const char *buffer, size_t length, const pstr_set_t *set, int wanted
) {
    size_t left = length;
    while (left-- > 0)
        if (pstr__set_test(set, buffer[left]) == !!wanted)
            return left;
    return length;
}

/* Dispatch: one indirect call per operation, not per vector. */

typedef struct simd_impl {
    size_t (*rchr)(const char *buffer, size_t length, int ch);
    size_t (*ascii_span)(const char *str, size_t length);
    void (*flip)(char *dst, const char *src, size_t length, char first);
    size_t (*scan)(
        const char *buffer, size_t length, const pstr_set_t *set, int wanted
    );
    size_t (*rscan)(
        const char *buffer, size_t length, const pstr_set_t *set, int wanted
    );
} simd_impl_t;

#define IMPL(isa, scan_isa)                                                    \
    {                                                                          \
        pstr__rchr_##isa,      pstr__ascii_span_##isa, pstr__ascii_flip_##isa, \
        pstr__scan_##scan_isa, pstr__rscan_##scan_isa,                         \
    }

/* What the compiler flags allow, before any detection */
static simd_impl_t g_impl =
#if defined(PSTRING_DISPATCH) && defined(__AVX2__) && defined(PSTRING_AVX)
    IMPL(avx2, avx2);
#elif defined(PSTRING_DISPATCH) && defined(__SSSE3__) && defined(PSTRING_SSSE3)
    IMPL(ssse3, ssse3);
#elif defined(PSTRING_DISPATCH) && defined(__SSE2__)
    IMPL(sse2, scalar);
#elif defined(PSTRING_DISPATCH)
    IMPL(scalar, scalar);
#elif defined(PSTRING_AVX)
    IMPL(avx2, avx2);
#elif defined(PSTRING_SSSE3)
    IMPL(ssse3, ssse3);
#elif defined(PSTRING_SSE)
    IMPL(sse2, scalar);
#elif defined(PSTRING_NEON)
    IMPL(neon, neon);
#else
    IMPL(scalar, scalar);
#endif

void pstrdetect(void) {
#ifdef PSTRING_DISPATCH
    __builtin_cpu_init();

    #ifdef PSTRING_AVX
    if (__builtin_cpu_supports("avx2")) {
        simd_impl_t avx2 = IMPL(avx2, avx2);
        g_impl = avx2;
        return;
    }
    #endif
    #ifdef PSTRING_SSSE3
    if (__builtin_cpu_supports("ssse3")) {
        simd_impl_t ssse3 = IMPL(ssse3, ssse3);
        g_impl = ssse3;
        return;
    }
    #endif
    if (__builtin_cpu_supports("sse2")) {
        simd_impl_t sse2 = IMPL(sse2, scalar);
        g_impl = sse2;
    }
#endif
}

#ifdef PSTRING_DISPATCH
/* Runs when the library is loaded, before any thread could use it. */
__attribute__((constructor)) static void pstr__simd_init(void) { pstrdetect(); }
#endif

size_t pstr__ascii_span(const char *str, size_t length) {
    return g_impl.ascii_span(str, length);
}

void pstr__ascii_flip(char *dst, const char *src, size_t length, char first) {
    g_impl.flip(dst, src, length, first);
}

/* Comparisons and single bytes go to the C library, which has the fastest
   code for the CPU: glibc, for one, chooses it at run time. */

int pstrequal(const pstring_t *left, const pstring_t *right) {
    if (left == right)
        return PSTRING_TRUE;

    size_t length = pstrlen(left);
    if (length != pstrlen(right))
        return PSTRING_FALSE;
    if (length == 0)
        return PSTRING_TRUE;

    return memcmp(pstrbuf(left), pstrbuf(right), length) == 0 ? PSTRING_TRUE
                                                              : PSTRING_FALSE;
}

int pstrcmp(const pstring_t *left, const pstring_t *right) {
    if (left == right)
        return 0;

    size_t llen = pstrlen(left);
    size_t rlen = pstrlen(right);
    size_t length = PF_MIN(llen, rlen);

    if (length > 0) {
        int rc = memcmp(pstrbuf(left), pstrbuf(right), length);
        if (rc)
            return rc;
    }

    /* a proper prefix sorts before the longer string */
    if (llen != rlen)
        return llen < rlen ? -1 : 1;
    return 0;
}

char *pstrchr(const pstring_t *str, int ch) {
    if (!str)
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    size_t length = pstrlen(str);
    if (length == 0)
        return NULL;
    return memchr(pstrbuf(str), (unsigned char)ch, length);
}

char *pstrrchr(const pstring_t *str, int ch) {
    if (!str)
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    size_t length = pstrlen(str);
    char *buffer = pstrbuf(str);
    size_t at = g_impl.rchr(buffer, length, ch);
    return at == length ? NULL : &buffer[at];
}

static size_t pstr__scan(
    const char *buffer, size_t length, const pstr_set_t *set, int wanted
) {
    return g_impl.scan(buffer, length, set, wanted);
}

static size_t pstr__rscan(
    const char *buffer, size_t length, const pstr_set_t *set, int wanted
) {
    return g_impl.rscan(buffer, length, set, wanted);
}

/* Building a set costs about a nanosecond per character, so the last large
   set compiled by each thread is kept, and compared by content: calls in a
   loop usually pass the same set. */
#define PSTRING_SMALL_SET 8

#if PF_HAS_THREAD_LOCAL
typedef struct set_cache {
    size_t length;
    char chars[PSTRING_MAX_SET];
    pstr_set_t set;
} set_cache_t;

static PF_THREAD_LOCAL set_cache_t g_set_cache;
#endif

/** Compiles `set` and reports whether the string is usable. */
static int pstr__set_from(pstr_set_t *out, const char *set) {
    if (!set)
        return 0;

    size_t length = pstr__nlen(set, PSTRING_MAX_SET);

#if PF_HAS_THREAD_LOCAL
    if (length > PSTRING_SMALL_SET) {
        set_cache_t *cache = &g_set_cache;
        if (cache->length != length || memcmp(cache->chars, set, length)) {
            pstr__set_build(&cache->set, set, length);
            memcpy(cache->chars, set, length);
            cache->length = length;
        }
        *out = cache->set;
        return 1;
    }
#endif

    pstr__set_build(out, set, length);
    return 1;
}

size_t pstrspn(const pstring_t *str, const char *set) {
    pstr_set_t compiled;
    if (!str || !pstr__set_from(&compiled, set))
        return 0;

    /* number of leading bytes that are members: index of the first non-member */
    return pstr__scan(pstrbuf(str), pstrlen(str), &compiled, 0);
}

size_t pstrcspn(const pstring_t *str, const char *set) {
    pstr_set_t compiled;
    if (!str || !pstr__set_from(&compiled, set))
        return 0;

    return pstr__scan(pstrbuf(str), pstrlen(str), &compiled, 1);
}

size_t pstrrspn(const pstring_t *str, const char *set) {
    pstr_set_t compiled;
    if (!str || !pstr__set_from(&compiled, set))
        return 0;

    size_t length = pstrlen(str);
    size_t at = pstr__rscan(pstrbuf(str), length, &compiled, 0);

    /* distance from the end back to the last non-member */
    return at == length ? length : length - at - 1;
}

size_t pstrrcspn(const pstring_t *str, const char *set) {
    pstr_set_t compiled;
    if (!str || !pstr__set_from(&compiled, set))
        return 0;

    size_t length = pstrlen(str);
    size_t at = pstr__rscan(pstrbuf(str), length, &compiled, 1);

    return at == length ? length : length - at - 1;
}

char *pstrpbrk(const pstring_t *str, const char *set) {
    pstr_set_t compiled;
    if (!str || !pstr__set_from(&compiled, set))
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    size_t length = pstrlen(str);
    size_t at = pstr__scan(pstrbuf(str), length, &compiled, 1);
    return at == length ? NULL : &pstrbuf(str)[at];
}

char *pstrcpbrk(const pstring_t *str, const char *set) {
    pstr_set_t compiled;
    if (!str || !pstr__set_from(&compiled, set))
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    size_t length = pstrlen(str);
    size_t at = pstr__scan(pstrbuf(str), length, &compiled, 0);
    return at == length ? NULL : &pstrbuf(str)[at];
}

char *pstrrpbrk(const pstring_t *str, const char *set) {
    pstr_set_t compiled;
    if (!str || !pstr__set_from(&compiled, set))
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    size_t length = pstrlen(str);
    size_t at = pstr__rscan(pstrbuf(str), length, &compiled, 1);
    return at == length ? NULL : &pstrbuf(str)[at];
}

char *pstrrcpbrk(const pstring_t *str, const char *set) {
    pstr_set_t compiled;
    if (!str || !pstr__set_from(&compiled, set))
        return PSTRTHROW_NULL(PSTRING_EINVAL);

    size_t length = pstrlen(str);
    size_t at = pstr__rscan(pstrbuf(str), length, &compiled, 0);
    return at == length ? NULL : &pstrbuf(str)[at];
}