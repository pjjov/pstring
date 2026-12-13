/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

/* Benchmarks of the functions with vector paths in src/simd.c.

   Each one is timed at several sizes against a baseline that does the same
   work: libc where it has an equivalent, otherwise a plain loop (which the
   compiler may vectorize itself, so it's the bar to clear). With GCC and
   Clang on x86 the best path for the CPU is chosen at run time; disable the
   others to compare instruction sets:

       meson setup build-bench -Dbenchmarks=true -Dbuildtype=release
       meson setup build-sse2 -Dbenchmarks=true -Dbuildtype=release \
           "-Dc_args=-DPSTRING_NO_AVX -DPSTRING_NO_SSSE3"
       ./build-bench/bench/pstring-bench [--time SECONDS] [FILTER...]

   A FILTER selects the benchmarks whose name contains it.
*/

#include <pstring/pstring.h>

#include <cpolyfill/time.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const size_t sizes[] = { 16, 64, 256, 4096, 65536, 1 << 20 };

#define SIZES (sizeof(sizes) / sizeof(sizes[0]))
#define MAX_SIZE ((size_t)1 << 20)

/* Results go here, so the compiler can't drop the work. */
static volatile uintptr_t sink;

/* Inputs of one run. `text` and `other` are slices of `size` bytes; `owned`
   is a copy that may be changed. */
typedef struct input_t {
    pstring_t text;
    pstring_t other;
    pstring_t owned;
    char *raw;
    char *raw_other;
    size_t size;
    unsigned long round;
} input_t;

typedef void(bench_fn)(input_t *in);

typedef struct bench_t {
    const char *name;
    const char *baseline;
    void (*prepare)(char *a, char *b, size_t size);
    bench_fn *run;
    bench_fn *base;
} bench_t;

/* Inputs */

static void fill_letters(char *buf, size_t size) {
    for (size_t i = 0; i < size; i++)
        buf[i] = (char)('a' + i % 26);
}

/* The searched byte is only at the end. */
static void prep_chr_last(char *a, char *b, size_t size) {
    fill_letters(a, size);
    a[size - 1] = '#';
    memcpy(b, a, size);
}

/* The searched byte is only at the start. */
static void prep_chr_first(char *a, char *b, size_t size) {
    fill_letters(a, size);
    a[0] = '#';
    memcpy(b, a, size);
}

/* Equal strings. */
static void prep_equal(char *a, char *b, size_t size) {
    fill_letters(a, size);
    memcpy(b, a, size);
}

/* Strings that differ in the last byte. */
static void prep_differ_last(char *a, char *b, size_t size) {
    fill_letters(a, size);
    memcpy(b, a, size);
    b[size - 1] = 'Z';
}

/* Whitespace that ends with a letter. */
static void prep_space(char *a, char *b, size_t size) {
    static const char ws[] = " \t\r\n";
    for (size_t i = 0; i < size; i++)
        a[i] = ws[i % 4];
    a[size - 1] = 'x';
    memcpy(b, a, size);
}

/* Mixed-case ASCII letters. */
static void prep_mixed(char *a, char *b, size_t size) {
    for (size_t i = 0; i < size; i++)
        a[i] = (char)((i & 1 ? 'A' : 'a') + i % 26);
    memcpy(b, a, size);
}

/* Cyrillic letters, two bytes each, then a byte of padding if needed. */
static void fill_cyrillic(char *buf, size_t size) {
    size_t i = 0;
    for (; i + 2 <= size; i += 2) {
        buf[i] = '\xD0';
        buf[i + 1] = (char)(0xB0 + (i / 2) % 16);
    }
    if (i < size)
        buf[i] = 'x';
}

/* Cyrillic text that ends with `…`, which shares the byte 0x80 with `р`. */
static void prep_utf8_last(char *a, char *b, size_t size) {
    fill_cyrillic(a, size - 3);
    memcpy(a + size - 3, "\xE2\x80\xA6", 3);
    memcpy(b, a, size);
}

/* Cyrillic text that starts with `#`. */
static void prep_utf8_first(char *a, char *b, size_t size) {
    size_t skip = 2 - size % 2;
    memset(a, '#', skip);
    fill_cyrillic(a + skip, size - skip);
    memcpy(b, a, size);
}

/* A line with whitespace around letters. */
static void prep_line(char *a, char *b, size_t size) {
    fill_letters(a, size);
    memcpy(a, "  \t ", 4);
    memcpy(a + size - 4, " \r\n ", 4);
    memcpy(b, a, size);
}

/* Benchmarks and their baselines */

static void run_chr(input_t *in) { sink += (uintptr_t)pstrchr(&in->text, '#'); }

static void base_memchr(input_t *in) {
    sink += (uintptr_t)memchr(in->raw, '#', in->size);
}

static void base_chr_loop(input_t *in) {
    const char *p = in->raw;
    size_t i = 0;
    while (i < in->size && p[i] != '#')
        i++;
    sink += i;
}

static void run_rchr(input_t *in) {
    sink += (uintptr_t)pstrrchr(&in->text, '#');
}

static void base_rchr_loop(input_t *in) {
    const char *p = in->raw;
    size_t i = in->size;
    while (i > 0 && p[i - 1] != '#')
        i--;
    sink += i;
}

static void run_equal(input_t *in) {
    sink += (uintptr_t)pstrequal(&in->text, &in->other);
}

static void base_memcmp(input_t *in) {
    sink += (uintptr_t)memcmp(in->raw, in->raw_other, in->size);
}

static void run_cmp(input_t *in) {
    sink += (uintptr_t)pstrcmp(&in->text, &in->other);
}

#define SPACE " \t\r\n"
#define STOP ",;\n#"
#define ALNUM "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_"

static void run_spn(input_t *in) { sink += pstrspn(&in->text, SPACE); }

/* The input is null-terminated, see bench_case. */
static void base_strspn(input_t *in) { sink += strspn(in->raw, SPACE); }

static void run_cspn(input_t *in) { sink += pstrcspn(&in->text, STOP); }

static void base_strcspn(input_t *in) { sink += strcspn(in->raw, STOP); }

static void run_rspn(input_t *in) { sink += pstrrspn(&in->text, ALNUM); }

static void base_rspn_loop(input_t *in) {
    const char *p = in->raw;
    size_t i = in->size;
    while (i > 0 && p[i - 1] && strchr(ALNUM, p[i - 1]))
        i--;
    sink += in->size - i;
}

static void run_pbrk(input_t *in) {
    sink += (uintptr_t)pstrpbrk(&in->text, STOP);
}

static void base_strpbrk(input_t *in) {
    sink += (uintptr_t)strpbrk(in->raw, STOP);
}

#define ELLIPSIS ",;\xE2\x80\xA6"
#define CYRILLIC                                                       \
    "\xD0\xB0\xD0\xB1\xD0\xB2\xD0\xB3\xD0\xB4\xD0\xB5\xD0\xB6\xD0\xB7" \
    "\xD0\xB8\xD0\xB9\xD0\xBA\xD0\xBB\xD0\xBC\xD0\xBD\xD0\xBE\xD0\xBF"

static void run_cspn_utf8(input_t *in) {
    sink += pstrcspn(&in->text, ELLIPSIS);
}

/* Bytes instead of characters, so it stops early at `р`: only for scale. */
static void base_strcspn_utf8(input_t *in) {
    sink += strcspn(in->raw, ELLIPSIS);
}

static void run_rspn_utf8(input_t *in) {
    sink += pstrrspn(&in->text, CYRILLIC);
}

/* The same set as bytes, which happens to give the same result here. */
static void base_rspn_utf8_loop(input_t *in) {
    const char *p = in->raw;
    size_t i = in->size;
    while (i > 0 && p[i - 1] && strchr(CYRILLIC, p[i - 1]))
        i--;
    sink += in->size - i;
}

static void run_strip(input_t *in) {
    pstring_t line = in->text;
    pstrstrip(&line, NULL);
    sink += pstrlen(&line);
}

static void base_strip_loop(input_t *in) {
    const char *p = in->raw;
    size_t from = 0, to = in->size;
    while (from < to && strchr(SPACE "\v\f", p[from]))
        from++;
    while (to > from && strchr(SPACE "\v\f", p[to - 1]))
        to--;
    sink += to - from;
}

static void run_count(input_t *in) { sink += pstrcount(&in->text); }

static void base_count_loop(input_t *in) {
    const unsigned char *p = (const unsigned char *)in->raw;
    size_t count = 0;
    for (size_t i = 0; i < in->size; i++)
        count += (p[i] & 0xC0) != 0x80;
    sink += count;
}

#ifndef PSTRING_NO_UNICODE_TABLES

/* Alternates, so every round has letters to change. */
static void run_case(input_t *in) {
    int rc = in->round++ & 1 ? pstrtolower(&in->owned)
                             : pstrtoupper(&in->owned);
    sink += (uintptr_t)rc;
}

static void base_case_loop(input_t *in) {
    char *p = in->raw_other;
    int upper = !(in->round++ & 1);
    for (size_t i = 0; i < in->size; i++) {
        char c = p[i];
        if (upper && c >= 'a' && c <= 'z')
            p[i] = (char)(c - 32);
        else if (!upper && c >= 'A' && c <= 'Z')
            p[i] = (char)(c + 32);
    }
    sink += (unsigned char)p[0];
}

#endif

static const bench_t benches[] = {
    { "pstrchr", "memchr", prep_chr_last, run_chr, base_memchr },
    { "pstrchr", "loop", prep_chr_last, run_chr, base_chr_loop },
    { "pstrrchr", "loop", prep_chr_first, run_rchr, base_rchr_loop },
    { "pstrequal", "memcmp", prep_equal, run_equal, base_memcmp },
    { "pstrcmp", "memcmp", prep_differ_last, run_cmp, base_memcmp },
    { "pstrspn", "strspn", prep_space, run_spn, base_strspn },
    { "pstrcspn", "strcspn", prep_chr_last, run_cspn, base_strcspn },
    { "pstrrspn", "loop", prep_chr_first, run_rspn, base_rspn_loop },
    { "pstrpbrk", "strpbrk", prep_chr_last, run_pbrk, base_strpbrk },
    { "pstrcspn/utf8",
      "strcspn",
      prep_utf8_last,
      run_cspn_utf8,
      base_strcspn_utf8 },
    { "pstrrspn/utf8",
      "loop",
      prep_utf8_first,
      run_rspn_utf8,
      base_rspn_utf8_loop },
    { "pstrstrip", "loop", prep_line, run_strip, base_strip_loop },
    { "pstrcount", "loop", prep_equal, run_count, base_count_loop },
#ifndef PSTRING_NO_UNICODE_TABLES
    { "pstrtoupper/lower", "loop", prep_mixed, run_case, base_case_loop },
#endif
};

/* Timing */

static double now(void) {
    struct timespec ts;
    pf_clock_gettime(PF_CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

/** Returns the nanoseconds per call of `fn`, running it for about `budget`
    seconds after a warm-up. */
static double measure(bench_fn *fn, input_t *in, double budget) {
    unsigned long iterations = 1;

    /* grow the batch until it takes a measurable time */
    for (;;) {
        double start = now();
        for (unsigned long i = 0; i < iterations; i++)
            fn(in);
        double elapsed = now() - start;

        if (elapsed >= budget / 10 || iterations >= (1UL << 30)) {
            /* the best of a few runs filters out interruptions */
            double best = elapsed;
            for (int run = 0; run < 5; run++) {
                start = now();
                for (unsigned long i = 0; i < iterations; i++)
                    fn(in);
                elapsed = now() - start;
                if (elapsed < best)
                    best = elapsed;
            }
            return best * 1e9 / (double)iterations;
        }
        iterations *= elapsed > 0 ? 2 + (unsigned long)(budget / 10 / elapsed)
                                  : 16;
    }
}

static void format_size(char *out, size_t length, size_t size) {
    if (size >= (1 << 20))
        snprintf(out, length, "%zu MiB", size >> 20);
    else if (size >= 1024)
        snprintf(out, length, "%zu KiB", size >> 10);
    else
        snprintf(out, length, "%zu B", size);
}

static int bench_case(
    const bench_t *bench, size_t size, char *a, char *b, double budget
) {
    /* the baselines that need it rely on the terminator */
    bench->prepare(a, b, size);
    a[size] = b[size] = '\0';

    input_t in = { 0 };
    in.raw = a;
    in.raw_other = b;
    in.size = size;
    pstrwrapb(&in.text, a, size, size);
    pstrwrapb(&in.other, b, size, size);
    if (pstrnewb(&in.owned, a, size, NULL))
        return 1;

    double ours = measure(bench->run, &in, budget);
    double base = measure(bench->base, &in, budget);
    pstrfree(&in.owned);

    char label[32];
    format_size(label, sizeof(label), size);
    printf(
        "%-18s %-8s %8s %12.1f %9.2f %12.1f %9.2f %7.2fx\n",
        bench->name,
        bench->baseline,
        label,
        ours,
        (double)size / ours,
        base,
        (double)size / base,
        base / ours
    );
    return 0;
}

static const char *vector_paths(void) {
#if (defined(__x86_64__) || defined(__i386__))                   \
    && (defined(__GNUC__) || defined(__clang__))                 \
    && !defined(PSTRING_NO_DISPATCH) && !defined(PSTRING_NO_SSE)
    return "chosen for the CPU when loaded";
#elif defined(__AVX2__) && !defined(PSTRING_NO_AVX)
    return "AVX2";
#elif defined(__SSSE3__) && !defined(PSTRING_NO_SSE)
    return "SSSE3";
#elif defined(__SSE2__) && !defined(PSTRING_NO_SSE)
    return "SSE2";
#elif defined(__aarch64__) && defined(__ARM_NEON) && !defined(PSTRING_NO_NEON)
    return "NEON";
#else
    return "none";
#endif
}

static int selected(const char *name, char **filters, int count) {
    if (count == 0)
        return 1;
    for (int i = 0; i < count; i++)
        if (strstr(name, filters[i]))
            return 1;
    return 0;
}

int main(int argc, char **argv) {
    double budget = 0.1;
    char **filters = argv + 1;
    int count = argc - 1;

    if (count >= 2 && strcmp(argv[1], "--time") == 0) {
        budget = atof(argv[2]);
        if (budget <= 0) {
            fprintf(stderr, "--time needs a positive number of seconds\n");
            return 2;
        }
        filters += 2;
        count -= 2;
    }

    char *a = malloc(MAX_SIZE + 1);
    char *b = malloc(MAX_SIZE + 1);
    if (!a || !b) {
        fprintf(stderr, "out of memory\n");
        return 1;
    }

    printf("vector paths: %s\n", vector_paths());
#ifndef NDEBUG
    printf("warning: assertions are enabled, use a release build\n");
#endif
    printf(
        "%-18s %-8s %8s %12s %9s %12s %9s %8s\n",
        "function",
        "baseline",
        "size",
        "ns/call",
        "GB/s",
        "base ns",
        "base GB/s",
        "speedup"
    );

    int failed = 0;
    for (size_t i = 0; i < sizeof(benches) / sizeof(benches[0]); i++) {
        if (!selected(benches[i].name, filters, count))
            continue;
        for (size_t j = 0; j < SIZES; j++)
            failed |= bench_case(&benches[i], sizes[j], a, b, budget);
    }

    free(a);
    free(b);
    return failed;
}
