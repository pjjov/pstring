# SPDX-FileCopyrightText: 2026 Предраг Јовановић
# SPDX-License-Identifier: Apache-2.0

template_lib = library(
    'pstring-template',
    sources: files('template.c'),
    version: meson.project_version(),
    c_args: args + public_args,
    gnu_symbol_visibility: 'hidden',
    link_with: [lib, serde_lib],
    dependencies: [
        allocator_dep,
        cpolyfill_dep,
    ],
    include_directories: inc,
    install: true,
)

pstring_template_dep = declare_dependency(
    link_with: template_lib,
    dependencies: pstring_serde_dep,
)

meson.override_dependency('pstring-template', pstring_template_dep)

pkg.generate(
    template_lib,
    name: 'pstring-template',
    filebase: 'pstring-template',
    description: 'Text templates for pstring.',
    version: meson.project_version(),
    requires: ['pstring-serde = ' + meson.project_version()],
)
