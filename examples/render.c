/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

/* Renders a Mustache template with the values of a JSON, TOML or XML document.
   A partial such as {{>item.html}} is a file next to the template.

       ./render TEMPLATE FILE            # ./render page.html config.toml
       ./render TEMPLATE FILE ENCODING   # "" writes values as they are

   Values are encoded as HTML unless there is an ENCODING. Link with
   pstring-template.

   Shows: pstrtmpl_compile, pstrtmpl_render, loading and keeping partials and
   error messages.
*/

#include <pstring/object.h>
#include <pstring/pstring.h>
#include <pstring/template.h>

#include <cpolyfill/io.h>

#include <stdio.h>
#include <string.h>

#define MAX_PARTIALS 16

/* The callback runs for every use of a partial, so they are compiled once. */
struct partials {
    pstring_t directory; /* with the last slash */
    pstring_t names[MAX_PARTIALS];
    pstrtmpl_t *items[MAX_PARTIALS];
    int count;
};

static pstrtmpl_t *load_template(const pstring_t *path) {
    pstring_t src = { 0 };
    pstrtmpl_t *result = NULL;

    if (pstrreadall(&src, pstrbuf(path)))
        pstrerrorf("render: cannot read %P\n", path);
    else if (!(result = pstrtmpl_compile(&src, NULL)))
        pstrerrorf("render: %P: %s\n", path, pstrtmpl_last_error());

    pstrfree(&src);
    return result;
}

static int find_partial(
    const pstrtmpl_t **out, const pstring_t *name, void *user
) {
    struct partials *p = user;
    pstring_t path = { 0 };
    int i = 0;

    while (i < p->count && !pstrequal(&p->names[i], name))
        i++;

    if (i == p->count) {
        if (i == MAX_PARTIALS)
            return PSTRING_ERANGE;

        int rc = pstrfmt(&path, "%P%P", &p->directory, name)
            || pstrdup(&p->names[i], name, NULL);
        if (!rc)
            p->items[i] = load_template(&path);
        pstrfree(&path);

        /* counted even if loading it failed, so that the name is freed */
        p->count++;
    }

    *out = p->items[i];
    return *out ? PSTRING_OK : PSTRING_EIO;
}

int main(int argc, char **argv) {
    struct partials partials = { 0 };
    pstrtmpl_options_t options = { 0 };
    pstrtmpl_t *page = NULL;
    pstrobj_t *data = NULL;
    pstring_t path;
    pf_stream_t out;
    int rc = 1;

    if (argc != 3 && argc != 4) {
        fprintf(stderr, "usage: %s TEMPLATE FILE [ENCODING]\n", argv[0]);
        return 2;
    }

    pstrwrap(&path, argv[1], 0, 0);
    const char *slash = strrchr(argv[1], '/');
    if (slash)
        pstrrange(&partials.directory, &path, NULL, slash + 1);

    options.partial = find_partial;
    options.user = &partials;
    if (argc == 4)
        options.encoding = argv[3];

    const char *dot = strrchr(argv[2], '.');
    data = pstrobj_from_path(dot ? dot + 1 : "json", argv[2], NULL);
    if (!data)
        fprintf(stderr, "render: cannot load %s\n", argv[2]);

    if (data && (page = load_template(&path))
        && !pf_stream_from_file(&out, stdout, false)) {
        rc = pstrtmpl_render(page, data, &options, &out);
        if (rc)
            fprintf(stderr, "render: %s\n", pstrtmpl_last_error());
        pf_stream_close(&out);
    }

    for (int i = 0; i < partials.count; i++) {
        pstrfree(&partials.names[i]);
        pstrtmpl_free(partials.items[i]);
    }
    pstrtmpl_free(page);
    pstrobj_free(data);
    return rc ? 1 : 0;
}
