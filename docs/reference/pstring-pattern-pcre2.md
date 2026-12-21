# PCRE2 engine for pattern matching

Adapter for `<pstring/pattern.h>`, using the 8-bit PCRE2 library.

This is a single header with no link-time dependency on pstring besides
the public API. Include it in the translation unit which initializes your
application (and link against PCRE2 yourself), then register the engine:

    #include <pstring/pattern/pcre2.h>

    pstrexpr_register_pcre2(NULL);   // "pcre/.../", and "re/.../"

    pstrmatch("pcre/(?<year>\\d{4})-\\d\\d/", PSTR("on 2026-03"), &caps);

Flags:

    i  caseless              m  multiline (^ and $ match at lines)
    s  dot matches newline   x  extended (ignore whitespace)
    u  UTF-8 and Unicode properties (\d, \w, ...)
    U  ungreedy by default   A  anchored at the start offset
    D  `$` matches only at the very end
    n  no automatic captures J  allow duplicate group names

Unless `PSTREXPR_PCRE2_NO_JIT` is defined, patterns are JIT compiled when
PCRE2 supports it. Named groups are available in replacements: `${year}`.
A match data block is allocated on every search; this is where a
thread-local cache could be added if profiling shows it's needed.

- [`pstrexpr_pcre2_vt`](#pstrexpr_pcre2_vt) — The vtable, in case you want to register it under a different name.
- [`pstrexpr_register_pcre2`](#pstrexpr_register_pcre2) — Registers PCRE2 under `prefix`, "pcre" if it's `NULL`.

<a id="pstrexpr_pcre2_vt"></a>

## `pstrexpr_pcre2_vt`

```c
static const struct pstrexpr_vt pstrexpr_pcre2_vt;
```

The vtable, in case you want to register it under a different name.

<a id="pstrexpr_register_pcre2"></a>

## `pstrexpr_register_pcre2`

```c
PSTR_INLINE int pstrexpr_register_pcre2(const char *prefix);
```

Registers PCRE2 under `prefix`, "pcre" if it's `NULL`.

**Errors**

see `pstrexpr_register`.

