# Pattern matching with pluggable engines.

This module doesn't implement any pattern matching algorithm itself.
Instead, it provides a common interface on top of which existing libraries
(PCRE2, POSIX regex, Oniguruma, ...) are plugged in at runtime, using
thin adapters (see `<pstring/pattern/pcre2.h>` and friends). The library
never links against any of them: the application includes the adapter
it needs and registers it during initialization.

    #include <pstring/pattern.h>
    #include <pstring/pattern/pcre2.h>

    pstrexpr_register_pcre2(NULL); // registers "pcre" (and "re")

    pstrarray_t caps = { 0 };
    if (pstrmatch("pcre/(\\w+)@(\\w+)/i", str, &caps) == PSTRING_TRUE)
        ...
    pstrarray_free(&caps);

### PATTERN SYNTAX

Patterns are strings with the following layout, inspired by PCRE/PHP:

    <prefix><delimiter><body><delimiter><flags>

    "pcre/[a-z]+\\d/im"     engine "pcre", body `[a-z]+\d`, flags "im"
    "lua:%d+:"              engine "lua",  body `%d+`,      no flags
    "re{a{2,3}}x"           brackets nest, so no escaping is needed
    "/foo/i"                empty prefix, same as "re/foo/i"

- `prefix` is the name an engine was registered with (letters, digits and
  underscores). If it's empty, the generic prefix "re" is used.
- `delimiter` is any printable ASCII character that isn't alphanumeric,
  whitespace, `_`, `\` or the engine's escape character. The opening
  brackets `(`, `[`, `{` and `<` are closed by their counterparts.
- `body` is handed to the engine verbatim. To include the closing
  delimiter in it, prefix it with the engine's escape character (`\` for
  most engines, `%` for Lua). The escape sequence is NOT removed, so
  engines must accept an escaped punctuation character as a literal.
- `flags` is whatever follows the closing delimiter. Its meaning is
  defined by the engine, but single letters are the convention (`i`, `m`,
  `s`, `x`, `u`, ...). Unknown flags should be rejected by the engine.

The generic prefix "re" is bound to the first registered engine that is
marked as `PSTREXPR_REGEX`. It can be rebound using [`pstrexpr_alias`](#pstrexpr_alias).

### CAPTURES

Operations that report captures fill a `pstrarray_t`. Item `0` is the
whole match, items `1..n` are capture groups. Items are slices of the
searched string, so they don't need to be freed individually and are only
valid while that string is alive and unmoved (watch out for SSO strings).
The array itself may be freed with `pstrarray_free`.

A group that didn't take part in the match is a zeroed `pstring_t`, which
can be told apart from an empty match using [`pstrexpr_isset`](#pstrexpr_isset).

The array may be a zeroed `pstrarray_t` (it is allocated on demand, using
its allocator or the standard one), or an array with a user supplied
buffer, in which case `PSTRING_ERANGE` is returned if it's too small.
Old items are discarded without being freed.

### EMPTY MATCHES

Operations that find all matches (`iter`, `split`, `repl`) continue after
an empty match by skipping one character (a whole UTF-8 sequence if the
engine reports `PSTREXPR_UTF8`). A non-empty match may follow an empty
one at the next position, as in Python 3.7+ and JavaScript.

### THREAD SAFETY

The registry and the pattern cache are protected by a mutex, and compiled
patterns are reference counted, so all functions can be called from
multiple threads. A compiled `pstrexpr_t` may be shared between threads
provided the engine's `exec` is reentrant, which holds for all bundled
adapters.

Locking and counting are built on cpolyfill's `<cpolyfill/threads.h>` and
`<cpolyfill/atomic.h>`, which work on POSIX and Windows threads. Where the
compiler has no atomics the counts are guarded by the same mutex. Define
`PSTREXPR_SINGLE_THREADED` when building pstring to drop all locking.

This module can be excluded from the library with the `pattern` build option.
In that case, `PSTRING_NO_PATTERN` is defined and nothing below is available.

- [`PSTREXPR_CACHE_SIZE`](#pstrexpr_cache_size) — Number of compiled patterns kept by the cached variants (LRU eviction).
- [`PSTREXPR_NOSPAN`](#pstrexpr_nospan) — Value of `start` and `end` of an unset (non-participating) group.
- [`pstrexpr_flag`](#pstrexpr_flag) — Engine properties, set in `pstrexpr_vt.flags`.
- [`pstrexpr_prop`](#pstrexpr_prop) — Properties of a compiled pattern, set by `pstrexpr_vt.compile`.
- [`pstrexpr_span_t`](#pstrexpr_span_t) — Byte range `[start, end)` inside the searched string.
- [`PSTREXPR_MESSAGE_SIZE`](#pstrexpr_message_size) — Size of the message buffers of `struct pstrexpr_info` and `pstrexpr_error_t`, terminating null included.
- [`pstrexpr_info`](#pstrexpr_info) — Information about a pattern, reported by `pstrexpr_vt.compile`.
- [`pstrexpr_error_t`](#pstrexpr_error_t) — Why a pattern failed to compile, reported by `pstrexpr_compile_error`.
- [`pstriterp_fn`](#pstriterp_fn) — Callback for `pstriterp` and `pstrexpr_iter`.
- [`pstrreplp_fn`](#pstrreplp_fn) — Callback for `pstrreplp_with` and `pstrexpr_repl_with`.
- [`pstrexpr_vt`](#pstrexpr_vt) — Pattern matching engine vtable.
- [`pstrexpr_register`](#pstrexpr_register) — Registers an engine under the name `prefix`.
- [`pstrexpr_alias`](#pstrexpr_alias) — Makes `alias` an alternative name of the engine registered as `prefix`, replacing a previous alias with that name.
- [`pstrexpr_cache_clear`](#pstrexpr_cache_clear) — Drops all patterns held by the cache of `pstrmatch` and friends.
- [`pstrexpr_isset`](#pstrexpr_isset) — Checks if the capture `group` took part in the match.
- [`pstrmatch`](#pstrmatch) — Searches `src` for the first match of `pattern`.
- [`pstrsplitp`](#pstrsplitp) — Splits `src` on every match of `pattern`, storing the pieces (slices of `src`) in `parts`.
- [`pstrreplp`](#pstrreplp) — Replaces at most `max` matches of `pattern` in `str` with `repl` (`0` means all of them).
- [`pstrreplp_with`](#pstrreplp_with) — Like `pstrreplp`, but `fn` appends the replacement of each match, so it can be computed (see `pstrreplp_fn`).
- [`pstriterp`](#pstriterp) — Calls `iter` for every match of `pattern` in `src`, until it asks to stop.
- [`pstrexpr_compile`](#pstrexpr_compile) — Compiles `pattern` and stores it in `out`, which must be released with `pstrexpr_free`.
- [`pstrexpr_compile_error`](#pstrexpr_compile_error) — Like `pstrexpr_compile`, but it never throws: on failure the error is described in `error` (optional) instead, which is meant for reporting mistakes in patterns that come from users or configuration files.
- [`pstrexpr_free`](#pstrexpr_free) — Releases a pattern created by `pstrexpr_compile`.
- [`pstrexpr_groups`](#pstrexpr_groups) — Returns the number of capture groups, not counting the whole match.
- [`pstrexpr_group`](#pstrexpr_group) — Returns the index of the capture group called `name`, or `PSTRING_ENOENT` if there is none or the engine has no named groups.
- [`pstrexpr_match`](#pstrexpr_match) — Variants of `pstrmatch`, `pstrsplitp`, `pstrreplp`, `pstrreplp_with` and `pstriterp` which take a precompiled pattern.
- [`pstrexpr_match_at`](#pstrexpr_match_at) — Like `pstrexpr_match`, but the search begins at byte `start` of `src`.
- [`pstrexpr_escape`](#pstrexpr_escape) — Appends `text` to `out`, escaped so that the engine registered as `prefix` (the generic one if `NULL` or empty) matches it literally.
- [`pstrexpr_quote`](#pstrexpr_quote) — Appends a complete pattern to `out` that matches `text` literally, including the prefix, a delimiter which is guaranteed not to occur in the body, and the given `flags` (optional).

<a id="pstrexpr_cache_size"></a>

## `PSTREXPR_CACHE_SIZE`

```c
#define PSTREXPR_CACHE_SIZE 32
```

Number of compiled patterns kept by the cached variants (LRU eviction).

<a id="pstrexpr_nospan"></a>

## `PSTREXPR_NOSPAN`

```c
#define PSTREXPR_NOSPAN ((size_t)-1)
```

Value of `start` and `end` of an unset (non-participating) group.

<a id="pstrexpr_flag"></a>

## `pstrexpr_flag`

```c
enum pstrexpr_flag {
    PSTREXPR_REGEX = 1,
};
```

Engine properties, set in `pstrexpr_vt.flags`.

**Values**

- `PSTREXPR_REGEX` — The engine is a regular expression flavour. The first one registered
  becomes the target of the generic prefix "re".

<a id="pstrexpr_prop"></a>

## `pstrexpr_prop`

```c
enum pstrexpr_prop {
    PSTREXPR_UTF8 = 1,
};
```

Properties of a compiled pattern, set by `pstrexpr_vt.compile`.

**Values**

- `PSTREXPR_UTF8` — The pattern operates on UTF-8 code points, not bytes, so empty matches
  are skipped by whole characters.

<a id="pstrexpr_span_t"></a>

## `pstrexpr_span_t`

```c
typedef struct pstrexpr_span {
    size_t start;
    size_t end;
} pstrexpr_span_t;
```

Byte range `[start, end)` inside the searched string.

<a id="pstrexpr_message_size"></a>

## `PSTREXPR_MESSAGE_SIZE`

```c
#define PSTREXPR_MESSAGE_SIZE 128
```

Size of the message buffers of `struct pstrexpr_info` and
[`pstrexpr_error_t`](#pstrexpr_error_t), terminating null included.

<a id="pstrexpr_info"></a>

## `pstrexpr_info`

```c
struct pstrexpr_info {
    size_t groups;
    unsigned props;
    char message[PSTREXPR_MESSAGE_SIZE];
    size_t offset;
};
```

Information about a pattern, reported by `pstrexpr_vt.compile`.

**Members**

- `groups` — Number of capture groups, not counting the whole match (group 0).
- `props` — Bitmask of `enum pstrexpr_prop`.
- `message` — On failure, a null-terminated description of the error, without the
  engine name. Starts empty.
- `offset` — On failure, the byte offset of the error in the pattern body, or
  [`PSTREXPR_NOSPAN`](#pstrexpr_nospan) (the initial value) if it's unknown. A bad flag
  number `i` is at `pstrlen(pattern) + 1 + i`, past the delimiter.

<a id="pstrexpr_error_t"></a>

## `pstrexpr_error_t`

```c
typedef struct pstrexpr_error {
    char message[PSTREXPR_MESSAGE_SIZE];
    size_t offset;
} pstrexpr_error_t;
```

Why a pattern failed to compile, reported by [`pstrexpr_compile_error`](#pstrexpr_compile_error).

**Members**

- `message` — Null-terminated description, empty if there is none.
- `offset` — Byte offset of the error in the whole pattern string (prefix and
  delimiters included), or [`PSTREXPR_NOSPAN`](#pstrexpr_nospan) if it's unknown.

<a id="pstriterp_fn"></a>

## `pstriterp_fn`

```c
typedef int(pstriterp_fn)(const pstrarray_t *groups, size_t index, void *user);
```

Callback for [`pstriterp`](#pstriterp) and [`pstrexpr_iter`](#pstrexpr_match_at). `groups` holds the captures
of the match number `index` (see CAPTURES). The array and its items are
only valid during the call.

Returns `0` to continue, a positive value to stop iterating, or
a negative `pstring_error` to abort with that error.

<a id="pstrreplp_fn"></a>

## `pstrreplp_fn`

```c
typedef int(pstrreplp_fn)(
    pstring_t *out, const pstrarray_t *groups, size_t index, void *user
);
```

Callback for [`pstrreplp_with`](#pstrreplp_with) and [`pstrexpr_repl_with`](#pstrexpr_match_at). It appends the
replacement of the match number `index` to `out`, which holds the result
so far and must not be changed otherwise. `groups` holds the captures
(see CAPTURES); they are slices of the original string, valid during the
call.

Returns `0` to continue, a positive value to stop after this match
(the rest of the string is kept), or a negative `pstring_error` to
abort with that error, leaving the string untouched.

<a id="pstrexpr_vt"></a>

## `pstrexpr_vt`

```c
struct pstrexpr_vt {
    const char *name;

    unsigned flags;

    int escape;

    int (*compile)(
        void **prog,
        struct pstrexpr_info *info,
        const pstring_t *pattern,
        const pstring_t *flags,
        allocator_t *alloc,
        void *user
    );

    void (*destroy)(void *prog, allocator_t *alloc, void *user);

    int (*exec)(
        void *prog,
        const char *subject,
        size_t length,
        size_t start,
        pstrexpr_span_t *spans,
        size_t nspans,
        void *user
    );

    int (*group)(void *prog, const pstring_t *name, void *user);

    int (*quote)(pstring_t *out, const pstring_t *text, void *user);
};
```

Pattern matching engine vtable.

The vtable and `user` must outlive every pattern compiled with them
(static storage is the usual choice). Strings handed to the callbacks
are not null-terminated; use `pstrterm` if you need that.
All callbacks should return `PSTRING_*` error codes.

**Members**

- `name` — Human-readable name, optional.
- `flags` — Bitmask of `enum pstrexpr_flag`.
- `escape` — Character used to escape the delimiter inside patterns, `\` if zero.
  This must be a printable ASCII character that isn't alphanumeric.
- `compile` — Compiles `pattern` using `flags` and stores the engine's handle in
  `prog`. The number of capture groups and the pattern's properties
  must be stored in `info`. If possible, memory should be taken from
  `alloc`, which is never `NULL`.

  For a malformed pattern or flags, describe the error in
  `info->message` and `info->offset` and return `PSTRING_EINVAL`
  without throwing: the library throws it, unless the caller asked
  for the error with [`pstrexpr_compile_error`](#pstrexpr_compile_error).

  Returns `PSTRING_OK`, `PSTRING_EINVAL` or `PSTRING_ENOMEM`.
- `destroy` — Releases a handle created by `compile`.
- `exec` — Searches `subject` for the first match starting at or after byte
  `start`. Anchors and look-behinds must still see the whole subject.

  On a match, exactly `nspans` (the number of groups plus one) elements
  of `spans` must be filled, using [`PSTREXPR_NOSPAN`](#pstrexpr_nospan) for unset groups.

  Returns `PSTRING_TRUE`, `PSTRING_FALSE` if there is no match or
  a negative error (e.g. a match limit was hit).
  Must be callable concurrently for the same `prog`.
- `group` — Optional. Resolves the name of a capture group (as used in `${name}`
  replacement references) to its index.

  Returns the index or `PSTRING_ENOENT`.
- `quote` — Optional. Appends `text` to `out`, escaped so that the engine
  matches it literally, escaping only what is necessary (for engines
  where escaping a harmless character changes its meaning, such as
  `\<` in GNU regex). A generic escape that precedes every punctuation
  character with `escape` is used if this is `NULL`.

<a id="pstrexpr_register"></a>

## `pstrexpr_register`

```c
int pstrexpr_register(
    const char *prefix, const struct pstrexpr_vt *vtable, void *user
);
```

Registers an engine under the name `prefix`. If the engine is marked
`PSTREXPR_REGEX` and the prefix "re" is not taken, "re" will refer to it.

The same prefix can't be registered twice, except for "re" when it's only
an alias. Registration is meant to happen during initialization. There is
room for 16 names, aliases included.

**Errors**

EINVAL, EEXIST, ERANGE (no room for another name).

<a id="pstrexpr_alias"></a>

## `pstrexpr_alias`

```c
int pstrexpr_alias(const char *alias, const char *prefix);
```

Makes `alias` an alternative name of the engine registered as `prefix`,
replacing a previous alias with that name. This can be used to select
which engine the generic prefix "re" refers to.

for another name).

**Errors**

EINVAL, ENOENT, EEXIST (`alias` is a real engine), ERANGE (no room

<a id="pstrexpr_cache_clear"></a>

## `pstrexpr_cache_clear`

```c
void pstrexpr_cache_clear(void);
```

Drops all patterns held by the cache of [`pstrmatch`](#pstrmatch) and friends.

<a id="pstrexpr_isset"></a>

## `pstrexpr_isset`

```c
PSTR_INLINE int pstrexpr_isset(const pstring_t *group);
```

Checks if the capture `group` took part in the match.

<a id="pstrmatch"></a>

## `pstrmatch`

```c
int pstrmatch(
    const char *pattern, const pstring_t *src, pstrarray_t *captures
);
```

Searches `src` for the first match of `pattern`. If `captures` is not
`NULL`, it receives the groups (see CAPTURES), or is emptied if there
is no match.

Returns `PSTRING_TRUE`, `PSTRING_FALSE` or a negative error:
EINVAL (malformed pattern or arguments), ENOENT (unknown engine),
ENOMEM, ERANGE, and any error reported by the engine.

<a id="pstrsplitp"></a>

## `pstrsplitp`

```c
int pstrsplitp(
    const char *pattern,
    const pstring_t *src,
    pstrarray_t *parts,
    size_t maxSplit
);
```

Splits `src` on every match of `pattern`, storing the pieces (slices of
`src`) in `parts`. At most `maxSplit` splits are done (`0` means no
limit), so there are at most `maxSplit + 1` pieces. Capture groups are
not included. Empty matches at the very start or end are ignored.

Returns the number of pieces (at least one) or a negative error.

<a id="pstrreplp"></a>

## `pstrreplp`

```c
int pstrreplp(
    const char *pattern, const char *repl, pstring_t *str, size_t max
);
```

Replaces at most `max` matches of `pattern` in `str` with `repl`
(`0` means all of them). The string must be owned (not a slice) and is
left untouched on failure.

The replacement may contain references to groups: `$0` (whole match) to
`$9`, `${12}`, `${name}` (if the engine supports it) and `$$` for a
literal `$`. Groups that didn't take part in the match are empty.

Returns the number of replacements or a negative error.

<a id="pstrreplp_with"></a>

## `pstrreplp_with`

```c
int pstrreplp_with(
    const char *pattern,
    pstrreplp_fn *fn,
    void *user,
    pstring_t *str,
    size_t max
);
```

Like [`pstrreplp`](#pstrreplp), but `fn` appends the replacement of each match, so it
can be computed (see [`pstrreplp_fn`](#pstrreplp_fn)). At most `max` matches are replaced
(`0` means all of them). The string must be owned (not a slice) and is
left untouched on failure.

```c
static int mask(pstring_t *out, const pstrarray_t *groups, size_t index,
                void *user) {
    int rc = PSTRING_OK;
    for (size_t i = 0; !rc && i < pstrlen(&groups->items[0]); i++)
        rc = pstrcatc(out, '*');
    return rc;
}

pstrreplp_with("re/[0-9]{4,}/", mask, NULL, &str, 0);
```

Returns the number of replacements or a negative error.

<a id="pstriterp"></a>

## `pstriterp`

```c
int pstriterp(
    const char *pattern, const pstring_t *src, pstriterp_fn *iter, void *user
);
```

Calls `iter` for every match of `pattern` in `src`, until it asks
to stop. Returns the number of matches visited or a negative error.

<a id="pstrexpr_compile"></a>

## `pstrexpr_compile`

```c
int pstrexpr_compile(
    pstrexpr_t **out, const char *pattern, allocator_t *alloc
);
```

Compiles `pattern` and stores it in `out`, which must be released with
[`pstrexpr_free`](#pstrexpr_free). If `alloc` is `NULL`, the standard allocator is used.
The exception thrown for a malformed pattern carries the engine's
message and the offset of the error.

**Errors**

EINVAL, ENOENT, ENOMEM, and any error reported by the engine.

<a id="pstrexpr_compile_error"></a>

## `pstrexpr_compile_error`

```c
int pstrexpr_compile_error(
    pstrexpr_t **out,
    const char *pattern,
    allocator_t *alloc,
    pstrexpr_error_t *error
);
```

Like [`pstrexpr_compile`](#pstrexpr_compile), but it never throws: on failure the error is
described in `error` (optional) instead, which is meant for reporting
mistakes in patterns that come from users or configuration files.

```c
pstrexpr_error_t error;
if (pstrexpr_compile_error(&expr, "pcre/a(b/", NULL, &error))
    fprintf(stderr, "%s at offset %zu\n", error.message, error.offset);
```

any error reported by the engine.

**Errors**

EINVAL (malformed pattern), ENOENT (unknown engine), ENOMEM, and

<a id="pstrexpr_free"></a>

## `pstrexpr_free`

```c
void pstrexpr_free(pstrexpr_t *expr);
```

Releases a pattern created by [`pstrexpr_compile`](#pstrexpr_compile).

<a id="pstrexpr_groups"></a>

## `pstrexpr_groups`

```c
size_t pstrexpr_groups(const pstrexpr_t *expr);
```

Returns the number of capture groups, not counting the whole match.

<a id="pstrexpr_group"></a>

## `pstrexpr_group`

```c
int pstrexpr_group(const pstrexpr_t *expr, const char *name);
```

Returns the index of the capture group called `name`, or `PSTRING_ENOENT`
if there is none or the engine has no named groups. The index can be used
with the captures of a match:

```c
int year = pstrexpr_group(expr, "year");
if (year >= 0 && pstrexpr_match(expr, src, &caps) == PSTRING_TRUE)
    print(&caps.items[year]);
```

can't tell which one is meant), ENOENT.

**Errors**

EINVAL (also for a name shared by several groups, if the engine

<a id="pstrexpr_match"></a>

## `pstrexpr_match`

```c
int pstrexpr_match(
    const pstrexpr_t *expr, const pstring_t *src, pstrarray_t *captures
);
```

Variants of [`pstrmatch`](#pstrmatch), [`pstrsplitp`](#pstrsplitp), [`pstrreplp`](#pstrreplp), [`pstrreplp_with`](#pstrreplp_with) and
[`pstriterp`](#pstriterp) which take a precompiled pattern.

<a id="pstrexpr_match_at"></a>

## `pstrexpr_match_at`

```c
int pstrexpr_match_at(
    const pstrexpr_t *expr,
    const pstring_t *src,
    size_t start,
    pstrarray_t *captures
);
int pstrexpr_split(
    const pstrexpr_t *expr,
    const pstring_t *src,
    pstrarray_t *parts,
    size_t maxSplit
);
int pstrexpr_repl(
    const pstrexpr_t *expr, const char *repl, pstring_t *str, size_t max
);
int pstrexpr_repl_with(
    const pstrexpr_t *expr,
    pstrreplp_fn *fn,
    void *user,
    pstring_t *str,
    size_t max
);
int pstrexpr_iter(
    const pstrexpr_t *expr, const pstring_t *src, pstriterp_fn *iter, void *user
);
```

Like [`pstrexpr_match`](#pstrexpr_match), but the search begins at byte `start` of `src`.
The text before it is still visible to anchors and look-behinds, so
`^` doesn't match at `start` unless it's also the beginning of `src` (or
of a line, in multiline mode). For patterns that operate on UTF-8, `start`
should be at the beginning of a character.

Returns `PSTRING_TRUE`, `PSTRING_FALSE` or a negative error:
EINVAL (also for `start` past the end of `src`), ENOMEM, ERANGE, and any
error reported by the engine.

<a id="pstrexpr_escape"></a>

## `pstrexpr_escape`

```c
int pstrexpr_escape(
    pstring_t *out, const char *prefix, const pstring_t *text
);
```

Appends `text` to `out`, escaped so that the engine registered as
`prefix` (the generic one if `NULL` or empty) matches it literally. The
result is the body of a pattern: the delimiters and flags are not added.

Unless the engine has its own `quote` callback, every ASCII punctuation or
whitespace character is preceded by the engine's escape character, which
also protects the delimiter whatever it is. Engines with their own
callback only escape what they must, so the body is only safe inside a
delimiter that doesn't occur in it. Prefer [`pstrexpr_quote`](#pstrexpr_quote) for building
patterns from untrusted text.

**Errors**

EINVAL, ENOENT, ENOMEM.

<a id="pstrexpr_quote"></a>

## `pstrexpr_quote`

```c
int pstrexpr_quote(
    pstring_t *out, const char *prefix, const pstring_t *text, const char *flags
);
```

Appends a complete pattern to `out` that matches `text` literally,
including the prefix, a delimiter which is guaranteed not to occur in the
body, and the given `flags` (optional). The result is safe to use with the
functions above, no matter what `text` contains:

    pstring_t pat = { 0 };
    pstrexpr_quote(&pat, "pcre", user_input, "i");
    pstrmatch(pstrbuf(&pat), haystack, NULL);
    pstrfree(&pat);

On failure `out` is left as it was.

**Errors**

EINVAL, ENOENT, ENOMEM, ERANGE (no usable delimiter).

