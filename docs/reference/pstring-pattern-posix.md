# POSIX regex engine for pattern matching

Adapter for `<pstring/pattern.h>`, using extended regular expressions from
`<regex.h>`. It needs no third-party library on POSIX systems.

    #include <pstring/pattern/posix.h>

    pstrexpr_register_posix(NULL);   // "posix/.../", and "re/.../"

Flags:

    i  case-insensitive
    n  newline-sensitive (`.` and `[^x]` don't match newline,
       `^` and `$` match at lines)
    b  basic regular expressions (the default is extended)

The search uses `REG_STARTEND` when the C library provides it. Without it
the subject is copied before each search and is cut at the first NUL.
Look-behinds, `\b` and friends cannot see the text before the start offset
of a continued search (`iter`, `split` and `repl`) on such systems.

> Don't combine this adapter with Oniguruma (`onig.h`): libonig exports its
> own `regcomp` and `regexec`, which then replace the C library's.

Back-references and named groups are not part of POSIX, so replacements
cannot use `${name}`.

- [`pstrexpr_posix_vt`](#pstrexpr_posix_vt) — The vtable, in case you want to register it under a different name.
- [`pstrexpr_register_posix`](#pstrexpr_register_posix) — Registers POSIX regex under `prefix`, "posix" if it's `NULL`.

<a id="pstrexpr_posix_vt"></a>

## `pstrexpr_posix_vt`

```c
static const struct pstrexpr_vt pstrexpr_posix_vt;
```

The vtable, in case you want to register it under a different name.

<a id="pstrexpr_register_posix"></a>

## `pstrexpr_register_posix`

```c
PSTR_INLINE int pstrexpr_register_posix(const char *prefix);
```

Registers POSIX regex under `prefix`, "posix" if it's `NULL`.

**Errors**

see `pstrexpr_register`.

