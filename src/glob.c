/*  pstring - fully-featured string library for C

    Copyright 2025-2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include <pstring/core.h>
#include <pstring/format.h>
#include <pstring/glob.h>
#include <pstring/transform.h>
#include <pstring/unicode.h>

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <allocator.h>
#include <allocator_std.h>

#include <cpolyfill/ctype.h>
#include <cpolyfill/dirent.h>
#include <cpolyfill/fs.h>
#include <cpolyfill/platform.h>

#define PSTR_ARRAY_DEFAULT_ALLOCATOR NULL
#include "array.h"

/* Reads the character at `*chr`, which must be before `end`. Bytes that are
   not valid UTF-8 are separate characters, different from all others. */
static uint32_t next_char(const char **chr, const char *end) {
    const char *start = *chr;
    uint32_t code;

    if (!pstr__read_code(chr, end, &code)) {
        *chr = start + 1;
        return 0x110000 + (unsigned char)*start;
    }

    return code;
}

/* The character with the opposite case, or `c` if it's not an ASCII letter. */
static uint32_t flip_case(uint32_t c) {
    return (c | 0x20) >= 'a' && (c | 0x20) <= 'z' ? c ^ 0x20 : c;
}

static int match_class(const char *name, size_t length, uint32_t c) {
    static const struct {
        const char *name;
        bool (*test)(int c);
    } classes[] = {
        { "alnum", pf_isalnum }, { "alpha", pf_isalpha },
        { "blank", pf_isblank }, { "cntrl", pf_iscntrl },
        { "digit", pf_isdigit }, { "graph", pf_isgraph },
        { "lower", pf_islower }, { "print", pf_isprint },
        { "punct", pf_ispunct }, { "space", pf_isspace },
        { "upper", pf_isupper }, { "xdigit", pf_isxdigit },
    };

    if (c >= 0x80)
        return 0;

    for (size_t i = 0; i < sizeof(classes) / sizeof(classes[0]); i++)
        if (strlen(classes[i].name) == length
            && 0 == memcmp(classes[i].name, name, length))
            return classes[i].test((int)c);

    return 0;
}

/* Returns the end of a class such as `[:alpha:]` that starts at `p`. */
static const char *class_end(const char *p, const char *end) {
    if (end - p < 4 || p[0] != '[' || p[1] != ':')
        return NULL;

    for (const char *c = p + 2; end - c >= 2; c++) {
        if (c[0] == ':' && c[1] == ']')
            return c + 2;
        if (*c < 'a' || *c > 'z')
            break;
    }

    return NULL;
}

/* Returns the `]` that closes the set which starts at `set`. */
static const char *set_end(const char *set, const char *end) {
    const char *p = set;

    while (p < end) {
        const char *next = class_end(p, end);
        if (next)
            p = next;
        else if (*p == ']' && p > set) /* literal if it's the first one */
            return p;
        else
            p++;
    }

    return NULL;
}

static int match_set(const char *set, const char *end, uint32_t c) {
    while (set < end) {
        const char *next = class_end(set, end);

        if (next) {
            if (match_class(set + 2, (size_t)(next - set) - 4, c))
                return 1;
            set = next;
            continue;
        }

        uint32_t low = next_char(&set, end);
        uint32_t high = low;

        if (end - set >= 2 && *set == '-') {
            set++;
            high = next_char(&set, end);
        }

        if (low <= high ? c >= low && c <= high : c >= high && c <= low)
            return 1;
    }

    return 0;
}

/* Matches the character `c` with the part of the pattern at `*p`, which is
   not a `*`, and moves `*p` after it. */
static int match_char(const char **p, const char *end, uint32_t c, int flags) {
    uint32_t other = flags & PSTRGLOB_NOCASE ? flip_case(c) : c;

    if (**p == '?') {
        (*p)++;
        return 1;
    }

    if (**p == '[') {
        const char *set = *p + 1;
        int negate = set < end && (*set == '!' || *set == '^');
        set += negate;

        /* without an end, it's a literal bracket */
        const char *close = set_end(set, end);
        if (close) {
            *p = close + 1;
            return (match_set(set, close, c) || match_set(set, close, other))
                != negate;
        }
    }

    if (**p == '\\' && !(flags & PSTRGLOB_NOESCAPE) && end - *p >= 2)
        (*p)++;

    uint32_t expected = next_char(p, end);
    return expected == c || expected == other;
}

/* Only the last `*` has to be tried with more characters: if what comes after
   it matches anywhere, it also matches with the shortest text for the ones
   before. The time is at most the product of both lengths. */
static int glob_match_here(
    const char *p, const char *pend, const char *s, const char *send, int flags
) {
    const char *star = NULL; /* pattern after the last `*` */
    const char *retry = NULL;

    while (s < send) {
        if (p < pend && *p == '*') {
            star = ++p;
            retry = s;
            continue;
        }

        if (p < pend) {
            const char *nextP = p, *nextS = s;
            uint32_t c = next_char(&nextS, send);

            if (match_char(&nextP, pend, c, flags)) {
                p = nextP;
                s = nextS;
                continue;
            }
        }

        if (!star)
            return PSTRING_FALSE;
        if (star == pend)
            return PSTRING_TRUE;

        next_char(&retry, send);
        s = retry;
        p = star;
    }

    while (p < pend && *p == '*')
        p++;

    return p == pend ? PSTRING_TRUE : PSTRING_FALSE;
}

int pstrglob_match(const char *pattern, const pstring_t *name, int flags) {
    if (!pattern || !name)
        return PSTRTHROW_EINVAL;

    const char *p = pattern;
    const char *pend = pattern + strlen(pattern);
    const char *s = pstrbuf(name);
    const char *send = pstrend(name);

    if (!(flags & PSTRGLOB_PERIOD) && s < send && *s == '.') {
        /* a leading wildcard in the pattern must not match a dotfile,
           matching the historical shell convention; an explicit leading
           '.' in the pattern is unaffected since it matches literally */
        if (p < pend && (*p == '*' || *p == '?' || *p == '['))
            return PSTRING_FALSE;
    }

    return glob_match_here(p, pend, s, send, flags);
}

/* ---- filesystem walking ------------------------------------------ */

#define MAX_PATH_LENGTH 4096

typedef PSTR_ARRAY(pstring_t) pstrglob_words_t;

static void free_words(pstrglob_words_t *words) {
    for (size_t i = 0; i < PSTR_ARRAY_LEN(words); i++)
        pstrfree(PSTR_ARRAY_SLOT(words, i));
    PSTR_ARRAY_FREE(words);
}

static int is_separator(char c) {
#if PF_OS_WINDOWS
    return c == '/' || c == '\\';
#else
    return c == '/';
#endif
}

/** Whether joining `prefix` with another path component needs an
    inserted separator. Root prefixes ("/" on POSIX, "C:\\" on Windows)
    already end in a separator, so joining "/" + "/" + "tmp" (as a naive
    `prefix[0] ? "/" : ""` check would, since `prefix[0]` is true for a
    root of just "/") produced a "//tmp" that happened to still resolve
    correctly on POSIX but is still wrong output, and is not guaranteed
    to resolve on every platform. */
static int needs_separator(const char *prefix) {
    size_t len = strlen(prefix);
    return len > 0 && !is_separator(prefix[len - 1]);
}

/* Checks if a component can't be used as a name without listing files. */
static int has_wildcard(const char *s, size_t len, int flags) {
    for (size_t i = 0; i < len; i++) {
        if (s[i] == '*' || s[i] == '?' || s[i] == '[')
            return 1;
        if ((flags & PSTRGLOB_NOCASE) && pf_isalpha((unsigned char)s[i]))
            return 1;
    }
    return 0;
}

/* Removes the escapes of a component without wildcards. */
static void unescape(char *component, int flags) {
    if (flags & PSTRGLOB_NOESCAPE)
        return;

    char *out = component;
    for (const char *p = component; *p; p++) {
        if (*p == '\\' && p[1])
            p++;
        *out++ = *p;
    }
    *out = '\0';
}

/* Adds the path `dir/name` to `out`. */
static int add_path(
    const char *dir,
    const char *name,
    int flags,
    allocator_t *alloc,
    pstrglob_words_t *out
) {
    char full[MAX_PATH_LENGTH];
    int n = snprintf(
        full, sizeof(full), "%s%s%s", dir, needs_separator(dir) ? "/" : "", name
    );
    if (n < 0 || (size_t)n >= sizeof(full))
        return PSTRTHROW(PSTRING_ENOMEM, NULL);

    if ((flags & PSTRGLOB_MARK) && needs_separator(full) && pf_is_dir(full)
        && n + 1 < (int)sizeof(full)) {
        full[n++] = '/';
        full[n] = '\0';
    }

    pstring_t item;
    if (pstrnew(&item, full, 0, alloc))
        return PSTRTHROW(PSTRING_ENOMEM, NULL);
    if (PSTR_ARRAY_PUSH(out, &item, 1)) {
        pstrfree(&item);
        return PSTRTHROW(PSTRING_ENOMEM, NULL);
    }

    return PSTRING_OK;
}

static int glob_cmp(const void *a, const void *b);

/** Lists the immediate children of `dir` (an allocator-owned,
    null-terminated path; "" means the current directory) whose name
    matches `pattern`, appending `dir/name` (or just `name` for an empty
    `dir`) to `out`. */
static int glob_list_dir(
    const char *dir,
    const char *pattern,
    int flags,
    allocator_t *alloc,
    pstrglob_words_t *out
) {
    struct pf_dirent *entry;
    pf_dir_t *dp;
    int rc = PSTRING_OK;

    if (!(dp = pf_opendir(dir[0] ? dir : ".")))
        return PSTRING_OK;

    while (!rc && (entry = pf_readdir(dp))) {
        if (0 == strcmp(entry->d_name, ".") || 0 == strcmp(entry->d_name, ".."))
            continue;

        pstring_t name;
        pstrwrap(&name, entry->d_name, 0, 0);

        if (pstrglob_match(pattern, &name, flags) == PSTRING_TRUE)
            rc = add_path(dir, entry->d_name, flags, alloc, out);
    }

    pf_closedir(dp);

    if (!rc && !(flags & PSTRGLOB_NOSORT) && PSTR_ARRAY_LEN(out) > 1)
        qsort(
            PSTR_ARRAY_GET(out, 0),
            PSTR_ARRAY_LEN(out),
            sizeof(pstring_t),
            glob_cmp
        );

    return rc;
}

static int glob_cmp(const void *a, const void *b) {
    return pstrcmp((const pstring_t *)a, (const pstring_t *)b);
}

/** Hands the (owned) contents of `words` over to `dst`, following the
    same rule `pstrglob` and `pstrbrace` both document: if `dst` is a
    fresh, zeroed array, it just takes ownership of `words`'s backing
    storage directly; otherwise (the caller is accumulating results
    across several calls) the items are moved to the end of it and
    `words`'s own backing storage is freed. Always consumes `words`. */
static int merge_words_into(
    pstrarray_t *dst, pstrglob_words_t *words, allocator_t *alloc
) {
    size_t added = PSTR_ARRAY_LEN(words);
    pstring_t *slots = PSTR_ARRAY_GET(words, 0);

    if (dst->items == NULL && dst->length == 0 && dst->capacity == 0) {
        dst->items = slots;
        dst->length = added;
        dst->capacity = PSTR_ARRAY_CAP(words);
        dst->allocator = alloc;
        return PSTRING_OK;
    }

    int rc = pstrarray_reserve(dst, added);
    if (rc) {
        free_words(words);
        return rc;
    }

    memcpy(&dst->items[dst->length], slots, added * sizeof(pstring_t));
    dst->length += added;

    deallocate(alloc, slots, PSTR_ARRAY_CAP(words) * sizeof(pstring_t));
    return PSTRING_OK;
}

/** Recursively expands one `/`-separated component of the pattern at a
    time. `prefix` accumulates the literal directories already resolved
    ("src" while matching the "*" component in a pattern like
    "src" + "*" + ".c"). Non-wildcard
    components are consumed directly without touching the filesystem
    unless they're the final component -- this both avoids unnecessary
    `readdir` calls and lets a pattern with no wildcards at all fall
    through to a plain existence check. */
static int glob_walk(
    const char *prefix,
    const char *pat,
    size_t patlen,
    int flags,
    allocator_t *alloc,
    pstrglob_words_t *out
);

/* Checks if the first component of a pattern is `**`. */
static int is_recursive(const char *pat, size_t patlen, int flags) {
    return (flags & PSTRGLOB_RECURSIVE) && patlen >= 2 && pat[0] == '*'
        && pat[1] == '*' && (patlen == 2 || is_separator(pat[2]));
}

/** Expands a `**` component: matches `pat`, the rest of the pattern, inside of
    `prefix` and all directories below it. Without the rest, everything below
    `prefix` is added. Links to directories are not followed, since they can
    lead back to a directory that contains them. */
static int glob_walk_all(
    const char *prefix,
    const char *pat,
    size_t patlen,
    int isLast,
    int flags,
    allocator_t *alloc,
    pstrglob_words_t *out
) {
    int rc = isLast ? PSTRING_OK
                    : glob_walk(prefix, pat, patlen, flags, alloc, out);
    if (rc)
        return rc;

    pstrglob_words_t entries;
    PSTR_ARRAY_WITH_ALLOCATOR(&entries, alloc);
    rc = glob_list_dir(prefix, "*", flags & ~PSTRGLOB_MARK, alloc, &entries);

    for (size_t i = 0; !rc && i < PSTR_ARRAY_LEN(&entries); i++) {
        const char *path = pstrbuf(PSTR_ARRAY_SLOT(&entries, i));

        if (isLast)
            rc = add_path("", path, flags, alloc, out);
        if (!rc && pf_is_dir(path) && !pf_is_symlink(path))
            rc = glob_walk_all(path, pat, patlen, isLast, flags, alloc, out);
    }

    free_words(&entries);
    return rc;
}

static int glob_walk(
    const char *prefix,
    const char *pat,
    size_t patlen,
    int flags,
    allocator_t *alloc,
    pstrglob_words_t *out
) {
    if (is_recursive(pat, patlen, flags)) {
        /* `**` directly after another one doesn't change the result */
        int isLast = patlen == 2;
        while (!isLast && is_recursive(pat + 3, patlen - 3, flags)) {
            pat += 3;
            patlen -= 3;
            isLast = patlen == 2;
        }

        pat += isLast ? 2 : 3;
        patlen -= isLast ? 2 : 3;
        return glob_walk_all(prefix, pat, patlen, isLast, flags, alloc, out);
    }

    size_t i = 0;
    while (i < patlen && !is_separator(pat[i]))
        i++;

    char component[1024];
    if (i >= sizeof(component))
        return PSTRTHROW(PSTRING_ENOMEM, NULL);
    memcpy(component, pat, i);
    component[i] = '\0';

    int isLast = (i == patlen);
    const char *rest = pat + i + (isLast ? 0 : 1);
    size_t restlen = isLast ? 0 : patlen - i - 1;

    if (!has_wildcard(component, i, flags)) {
        unescape(component, flags);

        char joined[MAX_PATH_LENGTH];
        int n = snprintf(
            joined,
            sizeof(joined),
            "%s%s%s",
            prefix,
            needs_separator(prefix) ? "/" : "",
            component
        );
        if (n < 0 || (size_t)n >= sizeof(joined))
            return PSTRTHROW(PSTRING_ENOMEM, NULL);

        if (!isLast)
            return glob_walk(joined, rest, restlen, flags, alloc, out);

        return pf_exists(joined) ? add_path("", joined, flags, alloc, out)
                                 : PSTRING_OK;
    }

    if (isLast) {
        pstrglob_words_t matches;
        PSTR_ARRAY_WITH_ALLOCATOR(&matches, alloc);

        int rc = glob_list_dir(prefix, component, flags, alloc, &matches);
        size_t count = PSTR_ARRAY_LEN(&matches);

        if (!rc && count > 0
            && PSTR_ARRAY_PUSH(out, PSTR_ARRAY_GET(&matches, 0), count))
            rc = PSTRTHROW(PSTRING_ENOMEM, NULL);

        if (rc)
            free_words(&matches);
        else
            PSTR_ARRAY_FREE(&matches);
        return rc;
    }

    pstrglob_words_t matches;
    PSTR_ARRAY_WITH_ALLOCATOR(&matches, alloc);
    int rc = glob_list_dir(prefix, component, flags, alloc, &matches);

    for (size_t k = 0; !rc && k < PSTR_ARRAY_LEN(&matches); k++) {
        const char *dir = pstrbuf(PSTR_ARRAY_SLOT(&matches, k));
        rc = glob_walk(dir, rest, restlen, flags, alloc, out);
    }

    free_words(&matches);
    return rc;
}

/* With more than one `**`, the same path can be found in different ways. */
static void remove_duplicates(pstrglob_words_t *words) {
    size_t count = PSTR_ARRAY_LEN(words);
    size_t kept = 1;

    if (count < 2)
        return;

    pstring_t *items = PSTR_ARRAY_GET(words, 0);
    qsort(items, count, sizeof(pstring_t), glob_cmp);

    for (size_t i = 1; i < count; i++) {
        if (pstrequal(&items[i], &items[kept - 1]))
            pstrfree(&items[i]);
        else
            items[kept++] = items[i];
    }

    (void)PSTR_ARRAY_SETLEN(words, kept);
}

int pstrglob(
    pstrarray_t *dst, const pstring_t *pattern, int flags, allocator_t *alloc
) {
    if (!dst || !pattern)
        return PSTRTHROW_EINVAL;

    if (!alloc)
        alloc = &standard_allocator;

    char pat[4096];
    /* `pstrterms` returns either the original buffer (already
       terminated) or `pat` (freshly copied) -- it must not be assumed
       to always populate `pat` itself, or an already-terminated
       pattern silently glob-matches against garbage stack contents. */
    const char *patstr = pstrterms((pstring_t *)pattern, pat, sizeof(pat));
    if (!patstr)
        return PSTRTHROW_ENOMEM;

    pstrglob_words_t words;
    PSTR_ARRAY_WITH_ALLOCATOR(&words, alloc);

    /* an absolute path's leading '/' is not itself a pattern component */
    const char *start = patstr;
    char root[2] = { 0, 0 };
    if (is_separator(patstr[0])) {
        root[0] = patstr[0];
        start = patstr + 1;
    }

    int rc = glob_walk(root, start, strlen(start), flags, alloc, &words);

    if (!rc && (flags & PSTRGLOB_RECURSIVE))
        remove_duplicates(&words);

    if (!rc && PSTR_ARRAY_LEN(&words) == 0) {
        if (flags & PSTRGLOB_NOCHECK) {
            pstring_t item;
            if (pstrdup(&item, pattern, alloc)
                || PSTR_ARRAY_PUSH(&words, &item, 1))
                rc = PSTRTHROW(PSTRING_ENOMEM, NULL);
        } else {
            rc = PSTRING_ENOENT;
        }
    }

    if (rc) {
        free_words(&words);
        return rc;
    }

    return merge_words_into(dst, &words, alloc);
}

/* ---- brace expansion ---------------------------------------------- */

typedef struct {
    const char *start;
    const char *end;
} brace_span_t;

typedef PSTR_ARRAY(brace_span_t) brace_spans_t;

/** Copies [start,end) to `dst`, unescaping only the three characters
    that are meaningful to brace syntax (`{`, `}`, `,`); every other
    backslash is left untouched for whatever expansion stage runs
    next. */
static int brace_copy_literal(
    pstring_t *dst, const char *start, const char *end
) {
    int rc = PSTRING_OK;

    for (const char *p = start; !rc && p < end; p++) {
        if (*p == '\\' && p + 1 < end
            && (p[1] == '{' || p[1] == '}' || p[1] == ',')) {
            rc = pstrcatc(dst, p[1]);
            p++;
        } else {
            rc = pstrcatc(dst, *p);
        }
    }

    return rc;
}

/** Finds the `}` matching the `{` just before `open`, honoring nested
    `{...}` pairs and backslash escapes, and reports via `*hasComma`
    whether a `,` appears at this pair's own top nesting level (a
    comma inside a nested pair doesn't count). Returns NULL if there is
    no matching close. */
static const char *brace_find_close(
    const char *open, const char *end, int *hasComma
) {
    int depth = 1;
    *hasComma = 0;

    for (const char *p = open; p < end; p++) {
        if (*p == '\\' && p + 1 < end) {
            p++;
            continue;
        }

        if (*p == '{') {
            depth++;
        } else if (*p == '}') {
            if (--depth == 0)
                return p;
        } else if (*p == ',' && depth == 1) {
            *hasComma = 1;
        }
    }

    return NULL;
}

/** Splits [start,end) (a brace pair's contents) into its top-level
    comma-separated segments, honoring nested `{...}` pairs and
    backslash escapes the same way `brace_find_close` does. */
static int brace_split(
    const char *start, const char *end, brace_spans_t *segs
) {
    int depth = 0;
    const char *segStart = start;

    for (const char *p = start; p < end; p++) {
        if (*p == '\\' && p + 1 < end) {
            p++;
            continue;
        }

        if (*p == '{') {
            depth++;
        } else if (*p == '}') {
            depth--;
        } else if (*p == ',' && depth == 0) {
            brace_span_t span = { segStart, p };
            if (PSTR_ARRAY_PUSH(segs, &span, 1))
                return PSTRTHROW_ENOMEM;
            segStart = p + 1;
        }
    }

    brace_span_t span = { segStart, end };
    return PSTR_ARRAY_PUSH(segs, &span, 1) ? PSTRTHROW_ENOMEM : PSTRING_OK;
}

#define MAX_RANGE 65536
#define MAX_BRACE_DEPTH 256
#define MAX_NUMBER_WIDTH 32

/** The contents of a range such as `{01..10..3}`. */
typedef struct {
    int64_t first;
    int64_t last;
    uint64_t step;
    int width; /* including the sign */
    bool zeros;
    bool letters;
} brace_range_t;

static bool range_number(
    const char **p, const char *end, int64_t *value, brace_range_t *range
) {
    const char *start = *p;
    if (pstr__read_int64(value, p, end, 10) || *p - start > MAX_NUMBER_WIDTH)
        return false;

    const char *digits = start + (*start == '-' || *start == '+');
    if (*digits == '0' && *p - digits > 1)
        range->zeros = true;
    if (*p - start > range->width)
        range->width = (int)(*p - start);
    return true;
}

static bool range_dots(const char **p, const char *end) {
    if (end - *p < 3 || (*p)[0] != '.' || (*p)[1] != '.')
        return false;
    *p += 2;
    return true;
}

/** Reads the range in [p,end), the text between two braces. Anything that's
    not entirely a range is not one, and its braces are literal. */
static bool brace_read_range(
    brace_range_t *range, const char *p, const char *end
) {
    *range = (brace_range_t) { .step = 1 };

    if (end - p >= 4 && pf_isalpha((unsigned char)p[0]) && p[1] == '.'
        && p[2] == '.' && pf_isalpha((unsigned char)p[3])) {
        range->letters = true;
        range->first = p[0];
        range->last = p[3];
        p += 4;
    } else if (
        !range_number(&p, end, &range->first, range) || !range_dots(&p, end)
        || !range_number(&p, end, &range->last, range)
    ) {
        return false;
    }

    if (p < end) {
        int64_t step;
        if (!range_dots(&p, end) || pstr__read_int64(&step, &p, end, 10)
            || p != end)
            return false;

        /* only the order of both ends decides the direction */
        range->step = step < 0 ? 0 - (uint64_t)step : (uint64_t)step;
        if (range->step == 0)
            range->step = 1;
    }

    return true;
}

static int brace_push(pstrglob_words_t *out, pstring_t *item, int rc) {
    if (!rc && PSTR_ARRAY_PUSH(out, item, 1))
        rc = PSTRTHROW_ENOMEM;
    if (rc)
        pstrfree(item);
    return rc;
}

static int brace_expand_numbers(
    const brace_range_t *range, pstrglob_words_t *out
) {
    bool down = range->last < range->first;
    uint64_t first = (uint64_t)range->first;
    uint64_t last = (uint64_t)range->last;
    uint64_t count = (down ? first - last : last - first) / range->step;

    if (count >= MAX_RANGE)
        return PSTRTHROW(PSTRING_ERANGE, "brace range is too large");

    int rc = PSTRING_OK;
    for (uint64_t i = 0; !rc && i <= count; i++) {
        uint64_t offset = i * range->step;
        long long value = (int64_t)(down ? first - offset : first + offset);
        char text[MAX_NUMBER_WIDTH + 1];

        if (range->letters)
            snprintf(text, sizeof(text), "%c", (int)value);
        else
            snprintf(
                text,
                sizeof(text),
                "%0*lld",
                range->zeros ? range->width : 1,
                value
            );

        pstring_t item = { 0 };
        rc = brace_push(out, &item, pstrcats(&item, text, 0));
    }

    return rc;
}

/** The recursive core of `pstrbrace`: expands every brace group found
    in [start,end), appending each resulting combination (as an owned
    string) to `out`.

    Scans left to right for the first unescaped `{` that starts a valid
    group: it has a matching `}` and either a top-level comma or a range
    between them. If none is found, the whole range is literal. Any other
    `{` is literal too, and the scan simply continues right after it --
    which is what lets an invalid outer pair like in `"{a{b,c}}"` still
    fall through to expanding the valid inner `{b,c}` pair, matching the
    common shell behavior for that case. When a valid pair is found,
    its top-level comma-separated segments are each expanded
    recursively (a segment may itself contain further groups), the
    text after the closing `}` is also expanded recursively (it may
    contain further groups too), and the final results are the cross
    product of (every segment's alternatives) with (every suffix
    alternative), each prefixed with the literal text before the
    opening `{`. */
static int brace_expand_range(
    const char *start,
    const char *end,
    allocator_t *alloc,
    pstrglob_words_t *out,
    int depth
) {
    const char *close = NULL;
    const char *p = start;
    brace_range_t range;
    int hasComma = 0;

    if (depth > MAX_BRACE_DEPTH)
        return PSTRTHROW(PSTRING_ERANGE, "too many brace groups");

    for (; p < end; p++) {
        if (*p == '\\' && p + 1 < end) {
            p++;
        } else if (*p == '{') {
            close = brace_find_close(p + 1, end, &hasComma);
            if (close && (hasComma || brace_read_range(&range, p + 1, close)))
                break;
            close = NULL;
        }
    }

    if (!close) {
        pstring_t item = { 0 };
        return brace_push(out, &item, brace_copy_literal(&item, start, end));
    }

    pstrglob_words_t alternatives, suffixes;
    PSTR_ARRAY_WITH_ALLOCATOR(&alternatives, alloc);
    PSTR_ARRAY_WITH_ALLOCATOR(&suffixes, alloc);
    int rc;

    if (hasComma) {
        brace_spans_t segs;
        PSTR_ARRAY_WITH_ALLOCATOR(&segs, alloc);
        rc = brace_split(p + 1, close, &segs);

        for (size_t i = 0; !rc && i < PSTR_ARRAY_LEN(&segs); i++) {
            brace_span_t *seg = PSTR_ARRAY_SLOT(&segs, i);
            rc = brace_expand_range(
                seg->start, seg->end, alloc, &alternatives, depth + 1
            );
        }

        PSTR_ARRAY_FREE(&segs); /* brace_span_t elements aren't owned */
    } else {
        rc = brace_expand_numbers(&range, &alternatives);
    }

    if (!rc)
        rc = brace_expand_range(close + 1, end, alloc, &suffixes, depth + 1);

    for (size_t i = 0; !rc && i < PSTR_ARRAY_LEN(&alternatives); i++) {
        for (size_t k = 0; !rc && k < PSTR_ARRAY_LEN(&suffixes); k++) {
            pstring_t item = { 0 };
            rc = brace_copy_literal(&item, start, p);
            if (!rc)
                rc = pstrcat(&item, PSTR_ARRAY_SLOT(&alternatives, i));
            if (!rc)
                rc = pstrcat(&item, PSTR_ARRAY_SLOT(&suffixes, k));
            rc = brace_push(out, &item, rc);
        }
    }

    free_words(&alternatives);
    free_words(&suffixes);
    return rc;
}

int pstrbrace(pstrarray_t *dst, const pstring_t *pattern, allocator_t *alloc) {
    if (!dst || !pattern)
        return PSTRTHROW_EINVAL;

    if (!alloc)
        alloc = &standard_allocator;

    pstrglob_words_t words;
    PSTR_ARRAY_WITH_ALLOCATOR(&words, alloc);

    int rc = brace_expand_range(
        pstrbuf(pattern), pstrend(pattern), alloc, &words, 0
    );

    if (rc) {
        free_words(&words);
        return rc;
    }

    return merge_words_into(dst, &words, alloc);
}
