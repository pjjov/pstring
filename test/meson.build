# Copyright 2025-2026 Предраг Јовановић
# SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
# SPDX-License-Identifier: Apache-2.0

# The adapters are header-only: the library never links against these,
# they are only needed to test the adapters themselves.

# Compared with the version in <pstring/core.h>.
test_args = ['-DPSTRING_TEST_VERSION="@0@"'.format(meson.project_version())]

test_deps = [
    pstring_dep,
    cpolyfill_dep,
    allocator_dep,
]

if get_option('serde')
    test_args += '-DPSTRING_TEST_SERDE'
    test_deps += pstring_serde_dep
endif

if get_option('serde') and get_option('template')
    test_args += '-DPSTRING_TEST_TEMPLATE'
    test_deps += pstring_template_dep
endif

pcre2_dep = dependency(
    'libpcre2-8',
    required: false,
)

if pcre2_dep.found() and get_option('pattern')
    test_args += '-DPSTRING_TEST_PCRE2'
    test_deps += pcre2_dep
endif

onig_dep = dependency(
    'oniguruma',
    required: get_option('test_onig'),
)

if onig_dep.found() and get_option('pattern')
    test_args += '-DPSTRING_TEST_ONIG'
    test_deps += onig_dep
endif

test_src = files(
    'encoding.c',
    'format.c',
    'io.c',
    'main.c',
    'pack.c',
    'pstring.c',
    'unicode.c',
)

if get_option('unicode_tables')
    test_src += files('casing.c')
endif

if get_option('shell')
    test_src += files(
        'eval.c',
        'glob.c',
        'wordexp.c',
    )
endif

if get_option('pattern')
    test_src += files('pattern.c')
endif

if get_option('serde')
    test_src += files(
        'object.c',
        'serde.c',
        'toml.c',
    )
endif

if get_option('serde') and get_option('template')
    test_src += files('template.c')
endif

tests = executable(
    'pstring-test',
    sources: test_src,
    c_args: test_args,
    dependencies: test_deps,
    install: false,
)

test(
    'pstring',
    tests,
    args: ['--tap'],
    protocol: 'tap',
)

# Every header has to compile on its own, without compiler extensions.
fs = import('fs')
header_src = []

foreach header : headers
    name = fs.name(header)
    header_src += configure_file(
        input: 'header.c.in',
        output: 'header-' + fs.replace_suffix(name, '.c'),
        configuration: { 'HEADER': name },
    )
endforeach

static_library(
    'pstring-test-headers',
    sources: header_src,
    dependencies: pstring_dep,
    override_options: ['c_std=c11', 'warning_level=3'],
    build_by_default: true,
    install: false,
)

# The headers can also be used from C++11, adapters included.
if add_languages('cpp', native: false, required: false)
    cplusplus_args = []

    if (
        get_option('pattern')
        and cc.has_header('regex.h')
        and not onig_dep.found()
    )
        cplusplus_args += '-DPSTRING_TEST_POSIX'
    endif

    test(
        'c++',
        executable(
            'pstring-test-cplusplus',
            sources: 'cplusplus.cpp',
            cpp_args: test_args + cplusplus_args,
            dependencies: test_deps,
            override_options: ['cpp_std=c++11', 'warning_level=3'],
            install: false,
        ),
    )
endif
