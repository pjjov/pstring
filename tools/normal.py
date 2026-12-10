#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Предраг Јовановић
# SPDX-License-Identifier: Apache-2.0
"""Generates the normalization tables used by src/unicode/normal.c.

Usage: tools/normal.py UCD_DIR

UCD_DIR must contain UnicodeData.txt, DerivedNormalizationProps.txt and
NormalizationTest.txt of one Unicode version, for example from
https://www.unicode.org/Public/17.0.0/ucd/

Writes src/unicode/normal_table.h and test/normal_data.h, which are committed,
so building pstring doesn't require Python or the Unicode data.
"""

import sys
from pathlib import Path

from casing import HEADER, ROOT, array, codes, fnv1a, read_version, rows, span
from unicode import COUNT, split

# Hangul syllables are decomposed and composed by an algorithm instead.
HANGUL_FIRST, HANGUL_COUNT = 0xAC00, 11172

# Layout of a property word.
CCC = 0xFF
NFD_NO, NFC_NO, NFC_MAYBE, BOUNDARY = 1 << 8, 1 << 9, 1 << 10, 1 << 11
LENGTH_SHIFT, OFFSET_SHIFT = 12, 16  # 4 and 16 bits


def load(ucd):
    """Returns the combining classes, the canonical decompositions, the
    primary composites and the quick check values."""
    ccc, mapping = {}, {}
    for row in rows(ucd / "UnicodeData.txt"):
        code = int(row[0], 16)
        if row[1].endswith(("First>", "Last>")):
            assert row[3] == "0" and not row[5]
        if row[3] != "0":
            ccc[code] = int(row[3])
        if row[5] and not row[5].startswith("<"):
            mapping[code] = codes(row[5])

    excluded, quick = set(), {}
    for row in rows(ucd / "DerivedNormalizationProps.txt"):
        if row[1] == "Full_Composition_Exclusion":
            excluded.update(span(row[0]))
        elif row[1] in ("NFD_QC", "NFC_QC"):
            for code in span(row[0]):
                quick[row[1], code] = row[2]

    def decompose(code):
        if code not in mapping:
            return (code,)
        return sum((decompose(part) for part in mapping[code]), ())

    full = {code: decompose(code) for code in mapping}
    pairs = {
        to: code
        for code, to in mapping.items()
        if code not in excluded and len(to) == 2
    }
    # normal.c only composes with a starter
    assert all(ccc.get(first, 0) == 0 for first, _ in pairs)
    return ccc, full, pairs, quick


def words(ccc, full, pairs, quick):
    """Returns the property word of every code point and the decompositions,
    in UTF-8."""
    seconds = {second for _, second in pairs}
    data, offsets = bytearray(), {}
    out = [0] * COUNT

    for code in range(COUNT):
        word = ccc.get(code, 0)
        if quick.get(("NFD_QC", code)) == "N":
            word |= NFD_NO
        nfc = quick.get(("NFC_QC", code))
        if nfc == "N":
            word |= NFC_NO
        elif nfc == "M":
            word |= NFC_MAYBE
        # normal.c only composes with a code point that is "Maybe"
        assert code not in seconds or nfc == "M", hex(code)

        to = full.get(code, (code,))
        if (
            ccc.get(code, 0) == 0
            and ccc.get(to[0], 0) == 0
            and quick.get(("NFC_QC", to[0])) != "M"
        ):
            word |= BOUNDARY

        if code in full:
            assert not HANGUL_FIRST <= code < HANGUL_FIRST + HANGUL_COUNT
            text = "".join(map(chr, to)).encode()
            if text not in offsets:
                offsets[text] = len(data)
                data += text
            assert len(text) < 16 and offsets[text] < 1 << 16
            word |= len(text) << LENGTH_SHIFT | offsets[text] << OFFSET_SHIFT
        out[code] = word

    return out, bytes(data)


def table(version, props, data, pairs):
    unique = {}
    values = [unique.setdefault(word, len(unique)) for word in props]
    assert len(unique) <= 0x10000

    best = None
    for low in range(3, 9):
        middle, stage3 = split(values, low)
        for high in range(3, 9):
            stage1, stage2 = split(middle, high)
            if max(stage1) > 0xFF:
                continue
            wide = 1 + (max(stage2) > 0xFF)
            size = len(stage1) + wide * len(stage2) + 2 * len(stage3)
            if best is None or size < best[0]:
                best = size, low, high, wide, stage1, stage2, stage3
    size, low, high, wide, stage1, stage2, stage3 = best

    composites = sorted(
        (first << 42) | (second << 21) | to
        for (first, second), to in pairs.items()
    )
    bits = [
        ("NORMAL_CCC", f"0x{CCC:X}"),
        ("NORMAL_NFD_NO", f"0x{NFD_NO:X}"),
        ("NORMAL_NFC_NO", f"0x{NFC_NO:X}"),
        ("NORMAL_NFC_MAYBE", f"0x{NFC_MAYBE:X}"),
        ("NORMAL_BOUNDARY", f"0x{BOUNDARY:X}"),
        ("NORMAL_LENGTH_SHIFT", LENGTH_SHIFT),
        ("NORMAL_LENGTH", f"0x{15 << LENGTH_SHIFT:X}"),
        ("NORMAL_OFFSET_SHIFT", OFFSET_SHIFT),
    ]
    body = "".join(f"    {key} = {value},\n" for key, value in bits)
    escaped = "".join(f"\\{byte:03o}" for byte in data)
    lines = [escaped[at : at + 72] for at in range(0, len(escaped), 72)]
    strings = "".join(f'    "{line}"\n' for line in lines)
    out = [
        HEADER.format(tool="normal.py", version=version),
        "#ifndef PSTRING_NORMAL_TABLE_H\n#define PSTRING_NORMAL_TABLE_H\n",
        "#include <stdint.h>\n\n/* clang-format off */\n",
        "/* Bits of a property word. The low byte is the canonical combining\n"
        "   class. A boundary is a starter that nothing before it changes. The\n"
        "   decomposition is in `normal_data`, in UTF-8. */",
        f"enum normal_bits {{\n{body}}};\n",
        f"#define NORMAL_LOW {low}\n#define NORMAL_HIGH {high}\n",
        array("uint32_t", "normal_words", list(unique)),
        array("uint8_t", "normal_stage1", stage1),
        array(f"uint{8 * wide}_t", "normal_stage2", stage2),
        array("uint16_t", "normal_stage3", stage3),
        "/* Full canonical decompositions, in UTF-8. */",
        f"static const char normal_data[{len(data) + 1}] =\n{strings};\n",
        "/* Primary composites, as first << 42 | second << 21 | composite. */",
        array("uint64_t", "normal_pairs", composites),
        "/* clang-format on */\n\n#endif /* PSTRING_NORMAL_TABLE_H */\n",
    ]
    print(
        f"Unicode {version}: {len(unique)} property words, {len(pairs)} "
        f"composites, {size + 4 * len(unique) + len(data) + 8 * len(pairs)} "
        "bytes"
    )
    return "\n".join(out)


def c_string(text):
    """Escapes everything but printable ASCII in `text`, so that the tests
    don't depend on the normalization of this file. Universal character names
    can't be used below U+00A0, so those are octal escapes, which have a fixed
    length, unlike hexadecimal ones."""
    out = ""
    for char in text:
        code = ord(char)
        if 0x20 <= code < 0x7F and char not in "\\\"?":
            out += char
        elif code < 0xA0:
            out += f"\\{code:03o}"
        else:
            out += f"\\u{code:04X}" if code <= 0xFFFF else f"\\U{code:08X}"
    return f'"{out}"'


def tests(ucd):
    """Returns the hash of the forms of every code point, and the other tests
    from NormalizationTest.txt as C strings: the source, NFC and NFD."""
    single, lines, part = {}, [], None
    for line in (ucd / "NormalizationTest.txt").read_text().splitlines():
        if line.startswith("@Part"):
            part = line.split()[0]
            continue
        line = line.split("#")[0].strip()
        if not line:
            continue
        source, nfc, nfd = ("".join(map(chr, codes(field)))
                            for field in line.split(";")[:3])
        if part == "@Part1":
            assert len(source) == 1
            single[ord(source)] = nfc, nfd
        else:
            lines.append(
                f"    {{ {c_string(source)}, {c_string(nfc)}, "
                f"{c_string(nfd)} }},"
            )

    data = bytearray()
    for code in range(COUNT):
        if not 0xD800 <= code <= 0xDFFF:
            nfc, nfd = single.get(code, (chr(code), chr(code)))
            data += nfc.encode() + b"\xFF" + nfd.encode() + b"\xFF"
    return fnv1a(data), "\n".join(lines)


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)

    ucd = Path(sys.argv[1])
    version = read_version(ucd, "DerivedNormalizationProps", "NormalizationTest")
    ccc, full, pairs, quick = load(ucd)
    props, data = words(ccc, full, pairs, quick)
    (ROOT / "src/unicode/normal_table.h").write_text(
        table(version, props, data, pairs), encoding="utf-8"
    )

    digest, lines = tests(ucd)
    (ROOT / "test/normal_data.h").write_text(
        HEADER.format(tool="normal.py", version=version)
        + "\n/* clang-format off */\n"
        + "\n/* Hash of NFC and NFD of every code point, each followed by a\n"
        + "   0xFF byte. */\n"
        + f"#define NORMAL_HASH 0x{digest:016X}ull\n"
        + "\n/* The other parts of NormalizationTest.txt. */\n"
        + "static const struct {\n    const char *source, *nfc, *nfd;\n} "
        + f"g_normal[] = {{\n{lines}\n}};\n"
        + "\n/* clang-format on */\n",
        encoding="utf-8",
    )


if __name__ == "__main__":
    main()
