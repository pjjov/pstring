/*  pstring - fully-featured string library for C

    Copyright 2025-2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#ifndef PSTRING_WORDEXP_H
#define PSTRING_WORDEXP_H

/** Module: Customizable word expansion inspired by <wordexp.h>.

    Expands a string into words, like a POSIX shell does with the arguments of
    a command:

    ```c
    pstrarray_t words = { 0 };
    int rc = pstrexpand(
        &words, PSTR("~/src *.{c,h} \"$NAME\" $((1 + 2))"), 0, NULL
    );
    if (rc == PSTRING_OK)
        pstrarray_free(&words);
    ```

    These steps are done in order:

    1. braces, `{a,b}` and `{1..3}` (see `pstrbrace`),
    2. tildes, variables, commands and arithmetic: `~user`, `$NAME`, `${NAME}`,
       `$(command)`, `` `command` ``, `$((1 + 2))`, `$$` and `$?`,
    3. splitting into words at the characters from the `IFS` variable,
    4. filenames, `*.c` (see `pstrglob`). If there are no matches, the word is
       left as it is.

    Nothing is expanded inside of single quotes, and only the second step is
    done inside of double quotes. `\` quotes a single character. To quote any
    string, see `pstrenc_shell`.

    `${...}` supports `${NAME:-word}`, `${NAME:=word}` (which doesn't assign
    anything), `${NAME:+word}`, `${NAME:?word}`, `${#NAME}` (in characters,
    where each byte that is not valid UTF-8 counts as one),
    `${NAME#pattern}`, `${NAME##pattern}`, `${NAME%pattern}` and
    `${NAME%%pattern}`. Nothing is expanded inside of `word` and `pattern`.

    > Commands are only run with `PSTREXPAND_CMD`, which must not be used for
    > strings from an untrusted source. Even without it, they can read
    > environment variables and list files.

    This module can be excluded from the library with the `shell` build option.
    In that case, `PSTRING_NO_SHELL` is defined and nothing below is available.
*/

#ifndef PSTR_API
    #define PSTR_API
#endif

#ifndef PSTRING_NO_SHELL

#ifdef __cplusplus
extern "C" {
#endif

/* Forward declarations */
typedef struct pstring_t pstring_t;
typedef struct pstrarray_t pstrarray_t;

/** Kinds of expansions, passed to the callback as `kind`.

    Unless noted otherwise, `dst` is a `pstring_t *` that the result should be
    added to, and `src` is a `pstring_t *` slice with the text to expand, which
    is not null-terminated.
*/
enum pstrexpand_hook {
    /** Never used. */
    PSTREXPAND_NONE,
    /** `$NAME`: `src` is the name. */
    PSTREXPAND_NAMED,
    /** `${...}`: `src` is the text between the braces. */
    PSTREXPAND_BRACE,
    /** `$(...)`: `src` is the command. */
    PSTREXPAND_CMD_PAREN,
    /** `` `...` ``: `src` is the command, including any backslashes. */
    PSTREXPAND_CMD_TICK,
    /** `$((...))`: `src` is the expression. */
    PSTREXPAND_ARITHMETIC,
    /** `~` or `~user`: `src` is the name of the user, which can be empty. */
    PSTREXPAND_TILDE,
    /** `$?`: `src` is `NULL`. The default callback always adds `0`. */
    PSTREXPAND_STATUS,
    /** `$$`: `src` is `NULL`. */
    PSTREXPAND_PID,
    /** The characters that separate words: `src` is `NULL`. `dst` is empty and
        can also be replaced with a slice. Return `PSTRING_ENOENT` to use a
        space, tab and newline. */
    PSTREXPAND_IFS,
    /** A word with wildcards: `src` is a pattern for `pstrglob`, in which
        quoted wildcards and all backslashes are escaped. `dst` is a
        `pstrarray_t *`, to which the matching words are added as owned
        strings. If the callback adds nothing, the word is removed. */
    PSTREXPAND_GLOB,
    /** Pattern removal: `src` is a `pstrexpand_trim_t *`. It's never used for
        calling the callback, but `pstrexpand_default_cb` accepts it, to help
        with implementing `PSTREXPAND_BRACE`. */
    PSTREXPAND_TRIM,
};

/** Flags for the `pstrexpand` family of functions. They are also passed to the
    callback, which is responsible for `PSTREXPAND_UNDEF` and
    `PSTREXPAND_CMD`. */
enum pstrexpand_flags {
    /** Fail with `PSTREXPAND_BADVAL` if a variable is not set, instead of
        replacing it with an empty string. */
    PSTREXPAND_UNDEF = 0x1,
    /** Free the words that are already in `dst` before replacing them. */
    PSTREXPAND_REUSE = 0x2,
    /** Add words to the end of `dst`, keeping the ones that are already in it.
        This flag has priority over `PSTREXPAND_REUSE`. */
    PSTREXPAND_APPEND = 0x8,
    /** Run commands with the shell, instead of failing with
        `PSTREXPAND_CMDSUB`. */
    PSTREXPAND_CMD = 0x10,
};

/** Error codes of the default callback, which mirror <wordexp.h> codes. */
enum pstrexpand_error {
    /** Never returned: an unquoted `|`, `&`, `;`, `<`, `>` or newline gives
        `PSTRING_EINVAL`. */
    PSTREXPAND_BADCHAR = -200,
    /** A variable is not set (with `PSTREXPAND_UNDEF` or `${NAME:?word}`) or
        it's not a number in an arithmetic expression. */
    PSTREXPAND_BADVAL = -201,
    /** A command is not allowed (without `PSTREXPAND_CMD`) or can't be run. */
    PSTREXPAND_CMDSUB = -202,
    /** Invalid syntax of an arithmetic expression. */
    PSTREXPAND_SYNTAX = -203,
};

/** Payload passed as `src` to a callback invoked with kind ==
    `PSTREXPAND_TRIM`, used by the `${var#pattern}` family of
    parameter-expansion operators. `value` holds the variable's current
    value; `pattern` holds the (unexpanded) glob pattern text; `suffix`
    distinguishes `%`/`%%` (trim from the end) from `#`/`##` (trim from
    the start); `greedy` distinguishes the doubled `##`/`%%` form
    (longest match) from the single `#`/`%` form (shortest match). */
typedef struct pstrexpand_trim_t {
    const pstring_t *value;
    pstring_t *pattern;
    int suffix;
    int greedy;
} pstrexpand_trim_t;

/** Performs one expansion of the given `kind`, see `pstrexpand_hook` for the
    meaning of `dst` and `src`. Any result other than `PSTRING_OK` stops the
    expansion and is returned to the caller.

    ```c
    static int expand(void *dst, void *src, int flags, int kind, void *user) {
        if (kind == PSTREXPAND_NAMED)
            return lookup(user, src, dst); // own variables
        return pstrexpand_default_cb(dst, src, flags, kind, NULL);
    }
    ```
*/
typedef int(pstrexpand_fn)(
    void *dst, void *src, int flags, int kind, void *user
);

/** Expands `src` and stores the resulting words in `dst`, which should be
    freed with `pstrarray_free`.

    Without `PSTREXPAND_APPEND` and `PSTREXPAND_REUSE`, the previous contents of
    `dst` are overwritten without being freed. On error, `dst` is left
    unchanged.

    `cb` performs the expansions and receives `user`. For `pstrexpand`, it can be
    `NULL` to use `pstrexpand_default_cb`, and its `user` is always `NULL`.

    Errors: EINVAL (also for unclosed quotes and unquoted operators), ENOMEM,
    ERANGE, ENOSYS (unknown `${...}` operator), ENOENT (unknown user),
    `pstrexpand_error` codes, any error returned by `cb`.
*/
PSTR_API int pstrexpand(
    pstrarray_t *dst, const pstring_t *src, int flags, pstrexpand_fn *cb
);
PSTR_API int pstrexpand_with(
    pstrarray_t *dst,
    const pstring_t *src,
    int flags,
    pstrexpand_fn *cb,
    void *user
);

/** The default callback. Variables come from the environment of the process,
    and commands are run by the shell if `flags` has `PSTREXPAND_CMD`. `user` is
    ignored.
*/
PSTR_API int pstrexpand_default_cb(
    void *dst, void *src, int flags, int kind, void *user
);

#ifdef __cplusplus
}
#endif

#endif /* PSTRING_NO_SHELL */

#endif /* PSTRING_WORDEXP_H */