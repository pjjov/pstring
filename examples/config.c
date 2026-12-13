/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

/* Loads a configuration file into C structs, validates it and saves it again,
   in the same or another format. One callback per struct describes its
   fields for loading, saving and freeing.

       ./config FILE [json|toml|xml]
       ./config examples/data/config.toml json
       ./config examples/data/broken.json      # reports every mistake

   The format of FILE comes from its extension. Link with pstring-serde.

   Shows: pserde_fn callbacks, defaults, enums, flags, arrays of structs,
   required keys, validation and error messages with JSON Pointers.
*/

#include <pstring/pstring.h>
#include <pstring/serde.h>

#include <cpolyfill/io.h>

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

enum scheme { HTTP, HTTPS };
enum log_flags { LOG_ERRORS = 1, LOG_REQUESTS = 2, LOG_DEBUG = 4 };

static const pstrenum_t schemes[] = {
    { "http", HTTP },
    { "https", HTTPS },
    { 0 },
};

static const pstrenum_t log_names[] = {
    { "errors", LOG_ERRORS },
    { "requests", LOG_REQUESTS },
    { "debug", LOG_DEBUG },
    { 0 },
};

struct listener {
    pstring_t host;
    int port;
    int scheme;
};

struct config {
    pstring_t name;
    double timeout;
    int log;
    struct listener *listeners;
    size_t nlisteners;
    pstring_t *admins;
    size_t nadmins;
};

static int listener_fields(pserde_t *s, void *value) {
    struct listener *v = value;

    /* While loading, the callback runs once per key and then once more at the
       end, where required keys and combinations of values are checked. */
    if (pserde_end(s)) {
        pserde_require(s, "port");
        if (!pserde_seen(s, "host"))
            v->host = PSTRWRAP("0.0.0.0");
        if (v->scheme == HTTP && v->port == 443)
            pserde_error(s, "port 443 needs scheme \"https\"");
        return 0;
    }

    /* Each field function takes the pending key if it is its own. */
    return pserde_pstring(s, "host", &v->host)
        || pserde_int_range(s, "port", 1, 65535, &v->port)
        || pserde_enum(s, "scheme", schemes, &v->scheme);
}

/* Items of a list are values without names, so an object in a list needs a
   value callback. Items of an array start zeroed, which is why the default
   host is set at the end of listener_fields. */
static int listener_item(pserde_t *s, void *item) {
    pserde_object(s, NULL, listener_fields, item);
    return 0;
}

static int config_fields(pserde_t *s, void *value) {
    struct config *c = value;

    if (pserde_end(s)) {
        if (c->timeout <= 0)
            pserde_error(s, "timeout must be positive");
        return 0;
    }

    return pserde_pstring(s, "name", &c->name)
        || pserde_double(s, "timeout", &c->timeout)
        || pserde_flags(s, "log", log_names, &c->log)
        || pserde_array(
               s,
               "listeners",
               (void **)&c->listeners,
               &c->nlisteners,
               sizeof(*c->listeners),
               listener_item
        )
        || pserde_array(
               s,
               "admins",
               (void **)&c->admins,
               &c->nadmins,
               sizeof(*c->admins),
               pserde_item_pstring
        )
        || pserde_skip(s, "legacy"); /* accepted and ignored */
}

/* "config.toml" -> "toml". */
static const char *format_of(const char *path) {
    const char *dot = strrchr(path, '.');
    return dot ? dot + 1 : "json";
}

static int load(struct config *cfg, const char *path) {
    pf_stream_t in;
    pserde_t s;
    int rc = pf_stream_fopen(&in, path, "rb");

    if (rc) {
        fprintf(stderr, "config: cannot open %s\n", path);
        return rc;
    }

    /* pserde_load_path would do, but a pserde_t has options: here, every
       mistake is printed, not only the first one. */
    rc = pserde_init(&s, format_of(path), PSERDE_LOAD, &in);
    if (!rc) {
        s.err = stderr;
        rc = pserde_run(&s, config_fields, cfg);
        pserde_free(&s);
    } else {
        fprintf(stderr, "config: %s\n", pserde_last_error());
    }

    pf_stream_close(&in);
    return rc;
}

static int summary(const struct config *cfg) {
    int rc = pstrprintf(
        "%P: timeout %gs, %Us admins\n", &cfg->name, cfg->timeout, cfg->nadmins
    );

    for (size_t i = 0; !rc && i < cfg->nlisteners; i++) {
        const struct listener *l = &cfg->listeners[i];
        rc = pstrprintf(
            "  listening on %s://%P:%d\n",
            schemes[l->scheme].name,
            &l->host,
            l->port
        );
    }
    return rc;
}

static int save(const struct config *cfg, const char *format) {
    pf_stream_t out;
    pserde_t s;
    int rc = pf_stream_from_file(&out, stdout, false);

    if (!rc) {
        rc = pserde_init(&s, format, PSERDE_SAVE, &out);
        if (!rc) {
            s.indent = 2;
            rc = pserde_run(&s, config_fields, (void *)cfg);
            pserde_free(&s);
        }
        if (!rc)
            rc = pf_stream_putc(&out, '\n') < 0 ? PSTRING_EIO : PSTRING_OK;
        pf_stream_close(&out);
    }
    return rc;
}

int main(int argc, char **argv) {
    /* Keys that are missing from the file keep these values. Slices like the
       name are replaced, never freed. */
    struct config cfg = {
        .name = PSTRWRAP("unnamed"),
        .timeout = 30,
        .log = LOG_ERRORS,
    };
    int rc;

    if (argc < 2 || argc > 3) {
        fprintf(stderr, "usage: %s FILE [json|toml|xml]\n", argv[0]);
        return 2;
    }

    rc = load(&cfg, argv[1]);
    if (!rc)
        rc = summary(&cfg) || save(&cfg, argc > 2 ? argv[2] : "json");

    /* Frees the strings and arrays that loading allocated. */
    pserde_release(config_fields, &cfg, NULL);
    return rc ? 1 : 0;
}
