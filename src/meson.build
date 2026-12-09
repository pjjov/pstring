# Copyright 2025-2026 Предраг Јовановић
# SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
# SPDX-License-Identifier: Apache-2.0

args = []

inc = include_directories('../include')

cc = meson.get_compiler('c')

allocator_dep = dependency(
    'allocator_t',
    required: not cc.has_header('allocator.h'),
)

cpolyfill_dep = dependency('cpolyfill')
xxhash_dep = dependency(
    'xxhash',
    'libxxhash',
    required: false,
)

if xxhash_dep.found()
    args += '-DPSTRING_USE_XXHASH'
endif

# Lets the fuzzer see which parts of the library an input reaches.
if get_option('fuzz')
    args += '-fsanitize=fuzzer-no-link'
endif

subdir('encoding')

src = encoding_src + files(
    'core.c',
    'datetime.c',
    'encoding.c',
    'format.c',
    'global.c',
    'io.c',
    'number.c',
    'search.c',
    'simd.c',
    'transform.c',
    'unicode.c',
)

# Users need the same definitions, to hide the functions that aren't built and
# to agree on the layout of pstring_t.
public_args = []

if get_option('sso_extend') > 0
    public_args += '-DPSTRING_SSO_EXTEND=@0@'.format(get_option('sso_extend'))
endif

if get_option('unicode_tables')
    src += files(
        'casing.c',
        'unicode_text.c',
    )
else
    public_args += '-DPSTRING_NO_UNICODE_TABLES'
endif

if get_option('shell')
    src += files(
        'eval.c',
        'glob.c',
        'wordexp.c',
    )
else
    public_args += '-DPSTRING_NO_SHELL'
endif

if get_option('pattern')
    src += files('pattern.c')
else
    public_args += '-DPSTRING_NO_PATTERN'
endif

# Only functions marked with PSTR_API are exported. Users don't need to define
# it: a function can be imported on Windows without dllimport.
if host_machine.system() in ['windows', 'cygwin']
    if get_option('default_library') != 'static'
        args += '-DPSTR_API=__declspec(dllexport)'
    endif
elif cc.has_function_attribute('visibility:default')
    args += '-DPSTR_API=__attribute__((visibility("default")))'
endif

# The soversion is the major version.
lib = library(
    'pstring',
    sources: src,
    version: meson.project_version(),
    c_args: args + public_args,
    gnu_symbol_visibility: 'hidden',
    dependencies: [
        allocator_dep,
        cpolyfill_dep,
        xxhash_dep,
    ],
    include_directories: inc,
    install: true,
)

pstring_dep = declare_dependency(
    link_with: lib,
    compile_args: public_args,
    dependencies: [cpolyfill_dep],
    include_directories: inc,
)

meson.override_dependency('pstring', pstring_dep)

# A wrap of allocator_t doesn't install a .pc file, and requiring one that doesn't
# exist would make pkg-config fail. Only pattern/posix.h includes its headers.
pkg_requires = ['cpolyfill']

if allocator_dep.type_name() == 'pkgconfig'
    pkg_requires += 'allocator_t'
endif

pkg = import('pkgconfig')
pkg.generate(
    lib,
    name: 'pstring',
    filebase: 'pstring',
    description: 'Fully-featured string library for C.',
    version: meson.project_version(),
    requires: pkg_requires,
    extra_cflags: ['-I${includedir}'] + public_args,
)

# A separate library, for programs that only need strings. It depends on
# pstring, which must not use any of its functions.
if get_option('serde')
    subdir('format')

    serde_lib = library(
        'pstring-serde',
        sources: format_src + files(
            'object.c',
            'serde.c',
        ),
        version: meson.project_version(),
        c_args: args + public_args,
        gnu_symbol_visibility: 'hidden',
        link_with: lib,
        dependencies: [
            allocator_dep,
            cpolyfill_dep,
        ],
        include_directories: inc,
        install: true,
    )

    pstring_serde_dep = declare_dependency(
        link_with: serde_lib,
        dependencies: pstring_dep,
    )

    meson.override_dependency('pstring-serde', pstring_serde_dep)

    # It uses private functions of pstring, so the versions have to match.
    pkg.generate(
        serde_lib,
        name: 'pstring-serde',
        filebase: 'pstring-serde',
        description: 'Dynamic objects and serialization for pstring.',
        version: meson.project_version(),
        requires: ['pstring = ' + meson.project_version()],
    )
endif
