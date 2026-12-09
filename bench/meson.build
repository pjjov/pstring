# SPDX-FileCopyrightText: 2026 Предраг Јовановић
# SPDX-License-Identifier: Apache-2.0

# Run with: meson test -C build --benchmark -v
# or ./build/bench/pstring-bench [--time SECONDS] [FILTER...]

bench_exe = executable(
    'pstring-bench',
    sources: 'simd.c',
    dependencies: [
        pstring_dep,
        cpolyfill_dep,
    ],
    install: false,
)

benchmark('simd', bench_exe, timeout: 600)
