<!--
SPDX-FileCopyrightText: 2026 Предраг Јовановић
SPDX-License-Identifier: Apache-2.0
-->

# AGENTS.md

Guidance for coding agents working on **pstring**, a string library for C
built with Meson. To *use* pstring from other code, see [SKILL.md](SKILL.md).

## Layout

| Path | Contents |
| ---- | -------- |
| `include/pstring/*.h` | Public headers, one per module (`core`, `search`, `transform`, `casing`, `unicode`, `format`, `encoding`, `io`, `pack`, `object`, `serde`, `template`, `eval`, `glob`, `wordexp`, `pattern`); `pstring.h` includes them all, except for `object`, `serde` and `template`. |
| `include/pstring/pattern/*.h` | Header-only regex adapters (`posix`, `pcre2`, `onig`). The library never links these engines. |
| `src/*.c` | One file per module, plus `global.c` (exceptions), `simd.c` (SSE2/SSSE3/AVX2/NEON paths) and `charset.c` (sets of UTF-8 characters, for the `spn`, `pbrk`, `tok` and `strip` functions). |
| `src/format/` | The `format` module: `format.c`, `datetime.c` and `number.c` (number parsing, declared in `format.h`). |
| `src/wordexp/` | The `eval`, `glob` and `wordexp` modules. `handler.c` has `pstrexpand_default_cb`, and `words.h` the word list they share. |
| `src/serde/` | The `pstring-serde` library, with its own `meson.build`. It can use `pstring`, but not the other way around. |
| `src/template/` | The `pstring-template` library, with its own `meson.build`. It can use `pstring` and `pstring-serde`, but not the other way around. |
| `src/encoding/`, `src/serde/format/` | The `encoding` module with its encoders and decoders, and the JSON/XML/TOML formats (`backend.h` declares them for `serde.c` and `object.c`). |
| `src/stream.h` | Private stream helpers, never installed (see "cpolyfill" below). |
| `src/utf8.h` | Private helpers that split text into UTF-8 characters without the Unicode tables: a byte that is not part of a valid sequence is a character of its own. |
| `src/unicode/` | The `unicode` module (`unicode.c` without Unicode tables, `unicode_text.c` and `normal.c` with them) and `casing.c`. |
| `src/unicode/casing_table.h`, `test/casing_hash.h` | Generated from the Unicode Character Database by `tools/casing.py`. Do not edit. |
| `src/unicode/unicode_table.h`, `test/unicode_data.h` | The same, by `tools/unicode.py`. |
| `src/unicode/normal_table.h`, `test/normal_data.h` | The same, by `tools/normal.py`. Use one Unicode version for all three tools. |
| `test/*.c` | One test file per module; `test/main.c` registers the suites. |
| `examples/*.c`, `examples/data/` | Example programs and their input files. Each is built when the modules it uses are (`-Dexamples=false` skips them all) and runs as a test in the `examples` suite. |
| `fuzz/*.c` | One libFuzzer target per file, built with `-Dfuzz=true`. |
| `bench/simd.c` | Benchmarks of the functions in `simd.c`, built with `-Dbenchmarks=true`. |
| `docs/reference/*.md`, `docs/manual/*.3` | Generated from the header doc comments by `nanodoc`. |
| `subprojects/*.wrap` | Dependencies: `cpolyfill` (required), `allocator_t` (required), `xxhash` (optional). |

## Build and test

```sh
meson setup build
meson compile -C build
meson test -C build                       # all suites, TAP
./build/test/pstring-test --list          # suites and tests
./build/test/pstring-test 'glob:*brace*'  # select with suite:test wildcards
```

- Every test runs in its own child process by default. Pass `--no-isolate`
  to keep them in one process, for example to get leak reports from
  sanitizers:
  ```sh
  meson setup build-asan -Db_sanitize=address,undefined -Dbuildtype=debug
  meson compile -C build-asan
  ./build-asan/test/pstring-test --no-isolate
  ```
- Also check a release build (`-Dbuildtype=release -Db_ndebug=true`) when you
  touch code guarded by `NDEBUG`.
- `-Dtest_onig=enabled` tests the Oniguruma adapter. It replaces the POSIX
  adapter test, because Oniguruma exports its own `regcomp`/`regexec`.
- `-Dunicode_tables=false` leaves out `casing.c`, `normal.c` and
  `unicode_text.c`, and defines `PSTRING_NO_UNICODE_TABLES` for the library
  and its users. Check this build too when you touch either module. Other modules must not depend
  on their functions.
- `-Dshell=false` leaves out `src/wordexp/`, and
  `-Dpattern=false` leaves out `pattern.c`. They define `PSTRING_NO_SHELL` and
  `PSTRING_NO_PATTERN`. Other modules must not depend on them either.
- `-Dserde=false` leaves out the `pstring-serde` library. The private functions
  of `pstring` that it uses (`pstr__read_*`) have to be marked with `PSTR_API`.
  It also leaves out `pstring-template`, as does `-Dtemplate=false` alone.
- `-Dsso_extend=N` changes the layout of `pstring_t`. Check it (40, for
  example) when you touch `core.h` or code that depends on the size of inline
  strings.
- With GCC and Clang on x86, `simd.c` compiles the SSE2, SSSE3 and AVX2
  paths and picks one for the CPU at load time. When you touch it or
  `charset.c`, also test the paths this machine doesn't pick, with `-Dc_args=-DPSTRING_NO_AVX`,
  `-Dc_args="-DPSTRING_NO_AVX -DPSTRING_NO_SSSE3"`, `-Dc_args=-DPSTRING_NO_SSE`
  and `-Dc_args=-DPSTRING_NO_DISPATCH` (flags decide, as on other
  compilers), and compare the benchmarks
  before and after the change in a release build:
  ```sh
  meson setup build-bench -Dbenchmarks=true -Dbuildtype=release -Db_ndebug=true
  meson compile -C build-bench
  ./build-bench/bench/pstring-bench [--time SECONDS] [FILTER...]
  ```
- When you touch a parser, encoder or decoder, run its fuzzing target for a
  while. It needs clang, and saves the input of a crash in the working
  directory:
  ```sh
  CC=clang meson setup build-fuzz -Dfuzz=true -Db_lundef=false \
      -Db_sanitize=address,undefined -Dbuildtype=debugoptimized
  meson compile -C build-fuzz
  ./build-fuzz/fuzz/fuzz-object -max_total_time=60
  ```
- Optional dependencies (`libpcre2-8`, `xxhash`) are detected
  automatically. Their code paths compile only when they are found.

A change is done when the default build compiles without new warnings and
`meson test` passes.

## Code conventions

- **Format** with the repository's `.clang-format` (WebKit-based, 80
  columns). Run `clang-format -i` on the files you change.
- **License header:** every source file starts with the SPDX block used in
  the existing files (`SPDX-FileCopyrightText` and
  `SPDX-License-Identifier: Apache-2.0`).
- **Naming:**
  - Public functions are `pstr<verb>`.
  - A suffix names the argument kind: `s` C string plus length (0 =
    `strlen`), `c` one char, `b` buffer, `p` pattern. Examples: `pstrcat`,
    `pstrcats`, `pstrcatc`, `pstrcatb`, `pstrsplitp`. In `pstrprefixp` and
    `pstrsuffixp`, `p` is a `pstring_t *`, as the plain names take C strings.
  - Module prefixes are `pstrenc_`/`pstrdec_`, `pstrobj_`, `pserde_`,
    `pstrtmpl_`, `pstrexpr_` and `pstrglob_`.
  - Internal symbols use a double underscore (`pstr__setlen`,
    `pstr__read_int64`). File-local helpers are `static`.
- **Declarations** in public headers use `PSTR_API`, or `PSTR_INLINE` for
  inline helpers, and sit inside the `extern "C"` block. Only `PSTR_API`
  functions are exported, so leave it out for internal ones.
- **Headers** must compile on their own in strict C11, and in C++11 (cast
  `void *`, no compound literals). `meson test` checks both.
- **Errors:**
  - Functions return `int`: `PSTRING_OK` (0) or a negative `PSTRING_E*`
    code (negated POSIX errno, the same values as cpolyfill's `PF_E*`).
  - At the public API boundary, report failures with `PSTRTHROW_E*` or
    `PSTRTHROW(code, msg)`. These raise a cpolyfill exception if the caller
    has a `PF_TRY` block, and otherwise return the code.
  - Functions returning pointers use `PSTRTHROW_NULL(code)`.
  - Predicates return `PSTRING_TRUE`/`PSTRING_FALSE`.
- **NULL checks:** public functions check pointer arguments and return
  `EINVAL`. Inline accessors skip the check under `PSTRING_SKIP_NULL_CHECKS`.
- **Memory:** use the `allocator_t` API (`allocate`, `reallocate`,
  `deallocate`), not `malloc` and `free`. `NULL` or `&standard_allocator`
  is the default. Never free a slice: check `pstrowned` and
  `pstrallocator`.
- **Doc comments:** put `/** ... */` directly before the declaration. End
  with an `Errors: EINVAL, ENOMEM.` line and use fenced ```` ```c ```` blocks
  for examples. nanodoc turns them into the reference docs.

## Documentation

`docs/reference/` and `docs/manual/` are generated from the headers by
`docs/generate.sh`, which runs `nanodoc` with keywords from
`docs/nanodoc.keywords`.

Agents must not regenerate these pages or edit them by hand. When you change
a doc comment or a public signature, keep the header doc comments up to date
and tell the user which pages need regenerating.

## Adding things

- **Source file:** add it to the `files(...)` list in `src/meson.build`, or
  to the `meson.build` of its subdirectory (`src/encoding/`, `src/format/`,
  `src/unicode/`, `src/wordexp/`, `src/serde/`, `src/serde/format/` or
  `src/template/`).
- **Public header:** add it to `headers` in the root `meson.build`,
  include it from `include/pstring/pstring.h` (unless it belongs to
  `pstring-serde` or `pstring-template`), and add its man page to
  `install_man`. Also link its reference page from `README.md`.
- **Test:**
  - Write `int test_<module>_<name>(int seed, int rep)`, returning 0. Check
    with `PF_ASSERT_ALWAYS*` from `<cpolyfill/assert.h>`, which is never
    compiled out.
  - List it in the module's `const pf_test_t suite_<module>[]` as
    `{ fn, "/pstring/<module>/<name>" }`, ending with `{ 0 }`.
  - A new suite also goes into `test/main.c` and `test/meson.build`.

## cpolyfill 2.x

pstring depends on cpolyfill 2.x, a compiled library (not header-only):

- Include `<cpolyfill/<name>.h>` and call the `pf_`-prefixed names. Never
  rely on standard names such as `opendir`, `popen`, `mtx_lock` or
  `atomic_*`: cpolyfill provides those only on opt-in.
- The 1.x `PF_ARRAY` was removed. Use `pstrarray_t` for lists of strings
  (set its `allocator` to use an arena), and a fixed-size array or a
  scan of the input for anything else.
- **Streams:**
  - `pf_stream_printf` returns the number of bytes written. Use
    `pstr__stream_printf` from `src/stream.h` where 0 or an error is
    expected.
  - `pf_stream_write` may write only part of the data, so use
    `pf_stream_write_all`.
  - `pf_stream_read` returns a signed count, negative on error.
  - `pf_stream_seek` returns the new position.
- A `pf_stream_pstring` stream allocates its state and must be released
  with `pf_stream_close`.
- Threads and atomics: `pf_mtx_*`, `pf_call_once`, `PF_ATOMIC(T)`, gated on
  `PF_HAS_ATOMICS` and `PF_HAS_THREADS`.

## Commits and versions

- Use Conventional Commits, as in the history: `feat(pattern): ...`,
  `fix: ...`, `build: ...`, `docs: ...`, `test(scope): ...`, `refactor: ...`,
  `chore: ...`. Mark breaking changes with `!` (`feat(dictionary)!: ...`).
- The version lives in the root `meson.build` (`project(... version: ...)`) and
  in the `PSTRING_VERSION_*` macros of `core.h`, which a test compares. Its
  major part is the soversion. It is bumped in its own `chore: bump version to X.Y[.Z]` commit.
- Exclude message bodies and co-author tags.
- Commit only when asked. Do not commit build directories, `subprojects/*/`
  or `compile_commands.json` (see `.gitignore`).
