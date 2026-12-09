#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Предраг Јовановић
# SPDX-License-Identifier: Apache-2.0
"""Generates the Unicode property tables used by src/unicode/unicode_text.c.

Usage: tools/unicode.py UCD_DIR

UCD_DIR must contain UnicodeData.txt, DerivedCoreProperties.txt, PropList.txt,
EastAsianWidth.txt, GraphemeBreakProperty.txt, GraphemeBreakTest.txt and
emoji-data.txt of one Unicode version, all directly inside of it. They can be
found in https://www.unicode.org/Public/17.0.0/ucd/ and its `auxiliary` and
`emoji` directories.

Writes src/unicode/unicode_table.h and test/unicode_data.h, which are committed, so
building pstring doesn't require Python or the Unicode data.
"""

import sys
from pathlib import Path

from casing import HEADER, ROOT, array, fnv1a, read_version, rows, span

COUNT = 0x110000

# Layout of a property word. The low bits hold the grapheme cluster break
# property, as an index in BREAKS.
BREAKS = (
    "Other", "CR", "LF", "Control", "Extend", "ZWJ", "Regional_Indicator",
    "Prepend", "SpacingMark", "L", "V", "T", "LV", "LVT",
)  # fmt: skip
BREAK_MASK = 0x0F
WIDTH_SHIFT = 4  # 2 bits
CONJUNCT = {"Consonant": 1 << 6, "Extend": 2 << 6, "Linker": 3 << 6}
PICTOGRAPHIC, EMOJI = 1 << 8, 1 << 9
ALPHA, DIGIT, SPACE, PUNCT = 1 << 10, 1 << 11, 1 << 12, 1 << 13


def members(path, name, column=1):
    out = set()
    for row in rows(path):
        if row[column] == name:
            out.update(span(row[0]))
    return out


def load(ucd):
    """Returns the property word of every code point."""
    category = {}
    for row in rows(ucd / "UnicodeData.txt"):
        if row[1].endswith(("First>", "Last>")):
            assert row[2] in ("Lo", "Co", "Cs")  # not used below
        category[int(row[0], 16)] = row[2]

    core = ucd / "DerivedCoreProperties.txt"
    alphabetic = members(core, "Alphabetic")
    spaces = members(ucd / "PropList.txt", "White_Space")
    visible = members(ucd / "PropList.txt", "Prepended_Concatenation_Mark")
    visible.add(0xAD)  # soft hyphen

    words = [0] * COUNT

    wide = set()
    for row in rows(ucd / "EastAsianWidth.txt"):
        if row[1] in ("W", "F"):
            wide.update(span(row[0]))

    for code in range(COUNT):
        kind = category.get(code, "Cn")
        width = 2 if code in wide else 1
        if kind in ("Cc", "Mn", "Me", "Zl", "Zp"):
            width = 0
        elif kind == "Cf" and code not in visible:
            width = 0
        elif 0x1160 <= code <= 0x11FF or 0xD7B0 <= code <= 0xD7FF:
            width = 0  # Hangul vowels and finals join the previous syllable
        elif code in (0x3164, 0xFFA0):
            width = 0  # invisible Hangul fillers
        words[code] |= width << WIDTH_SHIFT

        if code in alphabetic:
            words[code] |= ALPHA
        elif kind[0] in "PS":
            words[code] |= PUNCT
        if kind == "Nd":
            words[code] |= DIGIT
        if code in spaces:
            words[code] |= SPACE

    for row in rows(ucd / "GraphemeBreakProperty.txt"):
        for code in span(row[0]):
            words[code] |= BREAKS.index(row[1])

    for row in rows(core):
        if row[1] == "InCB":
            for code in span(row[0]):
                words[code] |= CONJUNCT[row[2]]

    for code in members(ucd / "emoji-data.txt", "Extended_Pictographic"):
        words[code] |= PICTOGRAPHIC
    for code in members(ucd / "emoji-data.txt", "Emoji"):
        words[code] |= EMOJI

    return words


def split(values, shift):
    """Splits `values` in unique blocks, returning their indices and items."""
    blocks, index = {}, []
    for at in range(0, len(values), 1 << shift):
        block = tuple(values[at : at + (1 << shift)])
        index.append(blocks.setdefault(block, len(blocks)))
    return index, [value for block in blocks for value in block]


def table(version, words):
    unique = {}
    values = [unique.setdefault(word, len(unique)) for word in words]
    assert len(unique) <= 0x100

    best = None
    for low in range(3, 9):
        middle, stage3 = split(values, low)
        for high in range(3, 9):
            stage1, stage2 = split(middle, high)
            if max(stage1) > 0xFF:
                continue
            wide = 1 + (max(stage2) > 0xFF)
            size = len(stage1) + wide * len(stage2) + len(stage3)
            if best is None or size < best[0]:
                best = size, low, high, wide, stage1, stage2, stage3
    size, low, high, wide, stage1, stage2, stage3 = best

    def enum(name, items):
        body = "".join(f"    {key} = {value},\n" for key, value in items)
        return f"enum {name} {{\n{body}}};\n"

    names = [f"BREAK_{name.upper()}" for name in BREAKS]
    out = [
        HEADER.format(tool="unicode.py", version=version),
        "#ifndef PSTRING_UNICODE_TABLE_H\n#define PSTRING_UNICODE_TABLE_H\n",
        "#include <stdint.h>\n\n/* clang-format off */\n",
        "/* Grapheme cluster break property, in `UNICODE_BREAK` bits. */",
        enum("unicode_break", [(name, i) for i, name in enumerate(names)]),
        enum(
            "unicode_bits",
            [
                ("UNICODE_BREAK", f"0x{BREAK_MASK:X}"),
                ("UNICODE_WIDTH_SHIFT", WIDTH_SHIFT),
                ("UNICODE_WIDTH", f"0x{3 << WIDTH_SHIFT:X}"),
                ("UNICODE_CONJUNCT", f"0x{3 << 6:X}"),
                *(
                    (f"CONJUNCT_{name.upper()}", f"0x{value:X}")
                    for name, value in CONJUNCT.items()
                ),
                ("UNICODE_PICTOGRAPHIC", f"0x{PICTOGRAPHIC:X}"),
                ("UNICODE_EMOJI", f"0x{EMOJI:X}"),
                ("UNICODE_ALPHA", f"0x{ALPHA:X}"),
                ("UNICODE_DIGIT", f"0x{DIGIT:X}"),
                ("UNICODE_SPACE", f"0x{SPACE:X}"),
                ("UNICODE_PUNCT", f"0x{PUNCT:X}"),
            ],
        ),
        f"#define UNICODE_LOW {low}\n#define UNICODE_HIGH {high}\n",
        array("uint16_t", "unicode_words", list(unique)),
        array("uint8_t", "unicode_stage1", stage1),
        array(f"uint{8 * wide}_t", "unicode_stage2", stage2),
        array("uint8_t", "unicode_stage3", stage3),
        "/* clang-format on */\n\n#endif /* PSTRING_UNICODE_TABLE_H */\n",
    ]
    print(
        f"Unicode {version}: {len(unique)} property words, "
        f"{size + 2 * len(unique)} bytes"
    )
    return "\n".join(out)


def digest(words):
    """Hash of the properties in the public API, see test_unicode_classes."""
    data = bytearray()
    for code, word in enumerate(words):
        if not 0xD800 <= code <= 0xDFFF:
            data.append((word >> WIDTH_SHIFT & 3) | (word >> 10 & 15) << 2)
    return fnv1a(data)


def tests(ucd):
    """Converts GraphemeBreakTest.txt to C strings, where every cluster is
    followed by a '|'. The file itself doesn't use that character."""
    out = []
    for row in rows(ucd / "GraphemeBreakTest.txt"):
        text = ""
        for item in row[0].split()[1:]:
            if item == "÷":
                text += "|"
            elif item != "×":
                assert item != "007C"
                text += chr(int(item, 16))
        # octal escapes have a fixed length, unlike hexadecimal ones
        data = "".join(f"\\{byte:03o}" for byte in text.encode())
        out.append(f'    "{data}",')
    return "\n".join(out)


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)

    ucd = Path(sys.argv[1])
    version = read_version(
        ucd,
        "DerivedCoreProperties",
        "PropList",
        "EastAsianWidth",
        "GraphemeBreakProperty",
        "GraphemeBreakTest",
    )
    words = load(ucd)
    (ROOT / "src/unicode/unicode_table.h").write_text(
        table(version, words), encoding="utf-8"
    )
    (ROOT / "test/unicode_data.h").write_text(
        HEADER.format(tool="unicode.py", version=version)
        + "\n/* clang-format off */\n"
        + "\n/* Hash of the width and classes of all code points. */\n"
        + f"#define UNICODE_HASH 0x{digest(words):016X}ull\n"
        + "\n/* GraphemeBreakTest.txt, with a '|' after each cluster. */\n"
        + f"static const char *const g_clusters[] = {{\n{tests(ucd)}\n}};\n"
        + "\n/* clang-format on */\n",
        encoding="utf-8",
    )


if __name__ == "__main__":
    main()
