/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

/* Counts the words of UTF-8 text and prints the most frequent ones in aligned
   columns. Words are compared without case, in any script.

       ./wordfreq [-n COUNT] [FILE...]
       ./wordfreq -n 5 examples/data/languages.txt

   Shows: pstrreader_t, stepping through codepoints, case folding, lists of
   strings and padding by terminal width.
*/

#include <pstring/pstring.h>

#include <cpolyfill/io.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct entry {
    const pstring_t *word;
    size_t count;
} entry;

/* Adds a case-folded copy of the bytes from start to end to words. */
static int add_word(pstrarray_t *words, const char *start, const char *end) {
    pstring_t word = { 0 };
    int rc = pstrnewb(&word, start, end - start, NULL) || pstrcasefold(&word)
        || pstrarray_push(words, &word); /* takes ownership on success */

    if (rc)
        pstrfree(&word);
    return rc;
}

/* A word is a run of letters and digits. Everything else separates words. */
static int split_words(pstrarray_t *words, const pstring_t *line) {
    pstring_t chr = { 0 };
    const char *start = NULL;
    uint32_t code;
    int rc = PSTRING_OK;

    /* chr becomes a slice of line, one codepoint at a time. */
    while (!rc && pstrnextcode(&chr, line, &code) == PSTRING_OK) {
        int inside = pstrcode_isalnum(code);

        if (inside && !start)
            start = pstrbuf(&chr);
        else if (!inside && start) {
            rc = add_word(words, start, pstrbuf(&chr));
            start = NULL;
        }
    }

    if (!rc && start)
        rc = add_word(words, start, pstrend(line));
    return rc;
}

static int read_words(pstrarray_t *words, pf_stream_t *stream) {
    pstrreader_t reader;
    pstring_t line;
    int rc = pstrreader_init(&reader, stream, 1 << 20, NULL);

    /* Each line is a slice of the reader's buffer, valid until the next
       call. split_words copies what it keeps. */
    while (!rc && (rc = pstrreader_getline(&reader, &line)) == PSTRING_OK)
        rc = split_words(words, &line);

    pstrreader_free(&reader);
    return rc == PSTRING_ENOENT ? PSTRING_OK : rc;
}

static int read_path(pstrarray_t *words, const char *path) {
    pf_stream_t stream;
    int rc = pf_stream_fopen(&stream, path, "rb");

    if (rc) {
        fprintf(stderr, "wordfreq: cannot open %s\n", path);
        return rc;
    }

    rc = read_words(words, &stream);
    pf_stream_close(&stream);
    return rc;
}

static int by_count(const void *left, const void *right) {
    const entry *a = left;
    const entry *b = right;

    if (a->count != b->count)
        return a->count < b->count ? 1 : -1;
    return pstrnatcmp(a->word, b->word);
}

/* Prints a right-aligned rank, the word padded to width columns and its
   count. Padding counts columns, so "日本語" takes 6 and "ä" 1. */
static int print_table(const entry *entries, size_t count) {
    pstring_t cell = { 0 };
    size_t width = strlen("word");
    int rc = PSTRING_OK;

    for (size_t i = 0; i < count; i++) {
        size_t w = pstrwidth(entries[i].word);
        width = w > width ? w : width;
    }

    rc = pstrcats(&cell, "word", 0) || pstrrpad(&cell, width, ' ')
        || pstrprintf("   #  %P  count\n", &cell);

    for (size_t i = 0; !rc && i < count; i++) {
        pstrclear(&cell);
        rc = pstrcat(&cell, entries[i].word) || pstrrpad(&cell, width, ' ')
            || pstrprintf("%4Us  %P  %5Us\n", i + 1, &cell, entries[i].count);
    }

    pstrfree(&cell);
    return rc;
}

int main(int argc, char **argv) {
    pstrarray_t words = { 0 };
    entry *entries = NULL;
    size_t top = 10;
    size_t unique = 0;
    int first = 1;
    int rc = PSTRING_OK;

    if (argc > 2 && strcmp(argv[1], "-n") == 0) {
        top = strtoul(argv[2], NULL, 10);
        first = 3;
    }

    if (first == argc) {
        pf_stream_t in;
        rc = pf_stream_from_file(&in, stdin, false);
        if (!rc) {
            rc = read_words(&words, &in);
            pf_stream_close(&in);
        }
    }
    for (int i = first; !rc && i < argc; i++)
        rc = read_path(&words, argv[i]);

    /* Equal words are next to each other once the list is sorted. */
    if (!rc)
        rc = pstrarray_sort(&words, NULL);
    if (!rc && words.length > 0) {
        entries = malloc(words.length * sizeof(*entries));
        if (!entries)
            rc = PSTRING_ENOMEM;
    }

    for (size_t i = 0; !rc && i < words.length; i++) {
        if (unique > 0 && pstrequal(entries[unique - 1].word, &words.items[i]))
            entries[unique - 1].count++;
        else
            entries[unique++] = (entry) { &words.items[i], 1 };
    }

    if (!rc) {
        qsort(entries, unique, sizeof(*entries), by_count);
        rc = pstrprintf("%Us words, %Us different\n\n", words.length, unique)
            || print_table(entries, unique < top ? unique : top);
    }

    free(entries);
    pstrarray_free(&words);

    if (rc)
        fprintf(stderr, "wordfreq: error %d\n", rc);
    return rc ? 1 : 0;
}
