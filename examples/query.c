/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

/* Reads a JSON, TOML or XML document into a tree of dynamic objects. Without
   other arguments, prints every value with its JSON Pointer, one per line, so
   the output can be searched with grep. With pointers, prints the values they
   point to; with -t, converts the document to another format.

       ./query FILE                  # /listeners/1/port = 443
       ./query FILE POINTER...       # ./query config.toml /admins/0
       ./query FILE -t FORMAT        # ./query config.toml -t json

   The format of FILE comes from its extension. Link with pstring-serde.

   Shows: pstrobj_from_path, pstrobj_query, walking a tree, building JSON
   Pointers and saving objects.
*/

#include <pstring/object.h>
#include <pstring/pstring.h>

#include <cpolyfill/io.h>

#include <stdio.h>
#include <string.h>

/* Prints the leaves below obj. path holds the pointer of obj, and is restored
   before returning. */
static int walk(const pstrobj_t *obj, pstring_t *path) {
    size_t length = pstrlen(path);
    size_t index = 0;
    int rc = PSTRING_OK;

    if (obj->type != PSTROBJ_LIST && obj->type != PSTROBJ_DICT) {
        pstring_t value = { 0 };

        /* Leaves are printed as JSON, which saves TOML dates as strings. */
        rc = pstrobj_to_buffer(obj, "json", &value)
            || pstrprintf("%P = %P\n", path, &value);
        pstrfree(&value);
        return rc;
    }

    if (obj->child == NULL)
        return pstrprintf(
            "%P = %s\n", path, obj->type == PSTROBJ_LIST ? "[]" : "{}"
        );

    /* Children are linked in order. Dict items have keys, in which a pointer
       escapes "~" as "~0" and "/" as "~1". */
    for (const pstrobj_t *child = obj->child; !rc && child;
         child = child->next, index++) {
        if (obj->type == PSTROBJ_DICT) {
            pstring_t key = { 0 };
            rc = pstrcat(&key, child->key)
                || pstrrepl(&key, PSTR("~"), PSTR("~0"), 0)
                || pstrrepl(&key, PSTR("/"), PSTR("~1"), 0)
                || pstrfmt(path, "/%P", &key);
            pstrfree(&key);
        } else {
            rc = pstrfmt(path, "/%Us", index);
        }

        if (!rc)
            rc = walk(child, path);
        pstrcut(path, 0, length);
    }
    return rc;
}

static int print_value(const pstrobj_t *obj, pf_stream_t *out) {
    /* Strings are printed without quotes, everything else as JSON. */
    int rc = obj->type == PSTROBJ_STRING
        ? pf_stream_putp(out, obj->as.string)
        : pstrobj_save_json_pretty(obj, out, 2);

    if (!rc && pf_stream_putc(out, '\n') < 0)
        rc = PSTRING_EIO;
    return rc;
}

static const char *format_of(const char *path) {
    const char *dot = strrchr(path, '.');
    return dot ? dot + 1 : "json";
}

int main(int argc, char **argv) {
    pf_stream_t out;
    pstrobj_t *root;
    int rc = PSTRING_OK;

    if (argc < 2) {
        fprintf(stderr, "usage: %s FILE [-t FORMAT | POINTER...]\n", argv[0]);
        return 2;
    }

    root = pstrobj_from_path(format_of(argv[1]), argv[1], NULL);
    if (!root) {
        fprintf(stderr, "query: cannot load %s\n", argv[1]);
        return 1;
    }
    if (pf_stream_from_file(&out, stdout, false)) {
        pstrobj_free(root);
        return 1;
    }

    if (argc == 2) {
        pstring_t path = { 0 };
        rc = walk(root, &path);
        pstrfree(&path);
    } else if (strcmp(argv[2], "-t") == 0 && argc == 4) {
        rc = pstrobj_to_stream(root, argv[3], &out);
        if (!rc && pf_stream_putc(&out, '\n') < 0)
            rc = PSTRING_EIO;
    } else {
        for (int i = 2; !rc && i < argc; i++) {
            const pstrobj_t *found = pstrobj_query(root, argv[i]);

            if (found)
                rc = print_value(found, &out);
            else {
                fprintf(stderr, "query: %s: not found\n", argv[i]);
                rc = PSTRING_ENOENT;
            }
        }
    }

    pf_stream_close(&out);
    pstrobj_free(root);
    if (rc && rc != PSTRING_ENOENT)
        fprintf(stderr, "query: error %d\n", rc);
    return rc ? 1 : 0;
}
