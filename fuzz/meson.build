# SPDX-FileCopyrightText: 2026 Предраг Јовановић
# SPDX-License-Identifier: Apache-2.0

# Run with: ./build-fuzz/fuzz/fuzz-encoding -max_total_time=60 corpus/

foreach name : ['encoding', 'expand', 'object', 'text']
    executable(
        'fuzz-' + name,
        sources: name + '.c',
        c_args: ['-fsanitize=fuzzer'],
        link_args: ['-fsanitize=fuzzer'],
        dependencies: [
            pstring_dep,
            cpolyfill_dep,
            allocator_dep,
        ],
        install: false,
    )
endforeach
