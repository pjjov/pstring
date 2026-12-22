# Copyright 2025-2026 Предраг Јовановић
# SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
# SPDX-License-Identifier: Apache-2.0

project(
    'pstring',
    'c',
    version: '2.1.0',
)

subdir('src')

headers = files(
    'include/pstring/casing.h',
    'include/pstring/core.h',
    'include/pstring/encoding.h',
    'include/pstring/eval.h',
    'include/pstring/format.h',
    'include/pstring/glob.h',
    'include/pstring/io.h',
    'include/pstring/pack.h',
    'include/pstring/pattern.h',
    'include/pstring/pstring.h',
    'include/pstring/search.h',
    'include/pstring/transform.h',
    'include/pstring/unicode.h',
    'include/pstring/wordexp.h',
)

if get_option('serde')
    headers += files(
        'include/pstring/object.h',
        'include/pstring/serde.h',
    )

    install_man(
        'docs/manual/pstring-object.3',
        'docs/manual/pstring-serde.3',
    )
endif

if get_option('serde') and get_option('template')
    headers += files('include/pstring/template.h')

    install_man('docs/manual/pstring-template.3')
endif

install_headers(
    headers,
    subdir: 'pstring',
)

if get_option('pattern')
    install_headers(
        'include/pstring/pattern/onig.h',
        'include/pstring/pattern/pcre2.h',
        'include/pstring/pattern/posix.h',
        subdir: 'pstring/pattern',
    )
endif

install_man(
    'docs/manual/pstring-casing.3',
    'docs/manual/pstring-core.3',
    'docs/manual/pstring-encoding.3',
    'docs/manual/pstring-eval.3',
    'docs/manual/pstring-format.3',
    'docs/manual/pstring-glob.3',
    'docs/manual/pstring-io.3',
    'docs/manual/pstring-pack.3',
    'docs/manual/pstring-pattern-onig.3',
    'docs/manual/pstring-pattern-pcre2.3',
    'docs/manual/pstring-pattern-posix.3',
    'docs/manual/pstring-pattern.3',
    'docs/manual/pstring-search.3',
    'docs/manual/pstring-transform.3',
    'docs/manual/pstring-unicode.3',
    'docs/manual/pstring-wordexp.3',
)

if not meson.is_subproject()
    subdir('test')

    if get_option('fuzz')
        subdir('fuzz')
    endif

    if get_option('benchmarks')
        subdir('bench')
    endif

    if get_option('examples')
        subdir('examples')
    endif
endif
