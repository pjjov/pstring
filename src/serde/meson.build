# Copyright 2025-2026 Предраг Јовановић
# SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
# SPDX-License-Identifier: Apache-2.0

subdir('format')

serde_lib = library(
    'pstring-serde',
    sources: serde_format_src + files(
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
