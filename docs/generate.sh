#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Предраг Јовановић
# SPDX-License-Identifier: Apache-2.0
#
# Regenerates docs/reference/*.md and docs/manual/*.3 from the public headers.
# Set NANODOC to use a nanodoc that is not in PATH.

set -euo pipefail
shopt -s globstar

cd "$(dirname "${BASH_SOURCE[0]}")/.."

nanodoc=${NANODOC:-nanodoc}

# Manual pages show only major.minor, so patch releases leave them unchanged.
version=$(sed -nE "s/^ *version: '([0-9]+\.[0-9]+).*/\1/p" meson.build)
if [[ -z $version ]]; then
    echo "$0: cannot read the project version from meson.build" >&2
    exit 1
fi

mkdir -p docs/reference docs/manual

for header in include/pstring/**/*.h; do
    # pstring/pattern/posix.h -> pstring-pattern-posix
    name=${header#include/}
    name=${name%.h}
    name=${name//\//-}

    # The umbrella header has no documentation of its own.
    [[ $name == pstring-pstring ]] && continue

    echo "$name"
    "$nanodoc" -k docs/nanodoc.keywords -f md \
        -o "docs/reference/$name.md" "$header"
    "$nanodoc" -k docs/nanodoc.keywords -f man --synopsis \
        --include-dir=include --man-name="$name" \
        --man-source="pstring $version" --man-manual="pstring manual" \
        -o "docs/manual/$name.3" "$header"
done
