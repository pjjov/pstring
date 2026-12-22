# SPDX-FileCopyrightText: 2026 Предраг Јовановић
# SPDX-License-Identifier: Apache-2.0

# Run with: ./build-fuzz/fuzz/fuzz-encoding -max_total_time=60 corpus/

fuzz_targets = ['datetime', 'encoding', 'pack', 'text']
fuzz_deps = [
    pstring_dep,
    cpolyfill_dep,
    allocator_dep,
]

if get_option('shell')
    fuzz_targets += 'expand'
endif

if get_option('serde')
    fuzz_targets += ['object', 'toml']
    fuzz_deps += pstring_serde_dep
endif

if get_option('serde') and get_option('template')
    fuzz_targets += 'template'
    fuzz_deps += pstring_template_dep
endif

foreach name : fuzz_targets
    executable(
        'fuzz-' + name,
        sources: name + '.c',
        c_args: ['-fsanitize=fuzzer'],
        link_args: ['-fsanitize=fuzzer'],
        dependencies: fuzz_deps,
        install: false,
    )
endforeach
