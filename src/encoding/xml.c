/*  pstring - fully-featured string library for C

    Copyright 2025-2026 Предраг Јовановић
    SPDX-FileCopyrightText: 2025-2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0
*/

#include "common.h"

int pstrenc_xml(pstring_t *dst, const pstring_t *src) {
    if (!dst || !src)
        return PSTRTHROW_EINVAL;

    if (pstrreserve(dst, pstrlen(src)))
        return PSTRTHROW_ENOMEM;

    pstring_t search;
    pstrslice(&search, src, 0, pstrlen(src));

    const char *match, *prev = pstrbuf(src);
    const char *end = pstrend(src);
    size_t i = 0;

    while ((match = pstrpbrk(&search, "<>&\"'"))) {
        if (pstrreserve(dst, i + match - prev + 6))
            return THROW_RESTORE(dst, PSTRTHROW_ENOMEM);

        char *out = pstrend(dst);
        memcpy(&out[i], prev, match - prev);
        i += match - prev;

        switch (*match) {
            /* clang-format off */
        case '<':  memcpy(&out[i], "&lt;", 4);   i += 4; break;
        case '>':  memcpy(&out[i], "&gt;", 4);   i += 4; break;
        case '&':  memcpy(&out[i], "&amp;", 5);  i += 5; break;
        case '"':  memcpy(&out[i], "&quot;", 6); i += 6; break;
        case '\'': memcpy(&out[i], "&#39;", 5);  i += 5; break;
            /* clang-format on */
        }

        prev = match + 1;
        pstrrange(&search, NULL, prev, end);
    }

    /* the characters before could have taken up the space for the rest */
    if (pstrreserve(dst, i + (end - prev)))
        return THROW_RESTORE(dst, PSTRTHROW_ENOMEM);

    memcpy(&pstrend(dst)[i], prev, end - prev);
    pstr__setlen(dst, pstrlen(dst) + i + (end - prev));
    return PSTRING_OK;
}

/* Decodes a character reference, `#` followed by decimal digits or `x` and
   hexadecimal digits. Returns the length written to `out`. */
static int decode_xml_number(char *out, const pstring_t *entity) {
    size_t len = pstrlen(entity);
    size_t i = 1;
    uint32_t base = 10, code = 0;

    if (len > 1 && (pstrget(entity, 1) == 'x' || pstrget(entity, 1) == 'X')) {
        base = 16;
        i = 2;
    }

    if (i >= len)
        return PSTRING_EDECODE;

    for (; i < len; i++) {
        char c = pstrget(entity, i);
        uint32_t digit = (uint32_t)(base == 16 ? hex2num(c) : dec2num(c));

        if (digit >= base)
            return PSTRING_EDECODE;

        code = code * base + digit;

        if (code > 0x10FFFF)
            return PSTRING_EDECODE;
    }

    if (code == 0 || (code >= 0xD800 && code <= 0xDFFF))
        return PSTRING_EDECODE;

    return (int)(pstr_write_utf8(out, code) - out);
}

typedef struct entity_t {
    char name[9];
    uint16_t code;
} entity_t;

#define ENTITY_COUNT(table) (sizeof(table) / sizeof(table[0]))

/* Both tables are sorted by name. */
static const entity_t xml_entities[] = {
    { "amp", '&' }, { "apos", '\'' }, { "gt", '>' },
    { "lt", '<' },  { "quot", '"' },
};

/* The entities of HTML 4 and `apos`, with the codepoints from HTML 5. */
/* clang-format off */
static const entity_t html_entities[] = {
    { "AElig", 0xc6 }, { "Aacute", 0xc1 }, { "Acirc", 0xc2 },
    { "Agrave", 0xc0 }, { "Alpha", 0x391 }, { "Aring", 0xc5 },
    { "Atilde", 0xc3 }, { "Auml", 0xc4 }, { "Beta", 0x392 }, { "Ccedil", 0xc7 },
    { "Chi", 0x3a7 }, { "Dagger", 0x2021 }, { "Delta", 0x394 }, { "ETH", 0xd0 },
    { "Eacute", 0xc9 }, { "Ecirc", 0xca }, { "Egrave", 0xc8 },
    { "Epsilon", 0x395 }, { "Eta", 0x397 }, { "Euml", 0xcb },
    { "Gamma", 0x393 }, { "Iacute", 0xcd }, { "Icirc", 0xce },
    { "Igrave", 0xcc }, { "Iota", 0x399 }, { "Iuml", 0xcf }, { "Kappa", 0x39a },
    { "Lambda", 0x39b }, { "Mu", 0x39c }, { "Ntilde", 0xd1 }, { "Nu", 0x39d },
    { "OElig", 0x152 }, { "Oacute", 0xd3 }, { "Ocirc", 0xd4 },
    { "Ograve", 0xd2 }, { "Omega", 0x3a9 }, { "Omicron", 0x39f },
    { "Oslash", 0xd8 }, { "Otilde", 0xd5 }, { "Ouml", 0xd6 }, { "Phi", 0x3a6 },
    { "Pi", 0x3a0 }, { "Prime", 0x2033 }, { "Psi", 0x3a8 }, { "Rho", 0x3a1 },
    { "Scaron", 0x160 }, { "Sigma", 0x3a3 }, { "THORN", 0xde },
    { "Tau", 0x3a4 }, { "Theta", 0x398 }, { "Uacute", 0xda }, { "Ucirc", 0xdb },
    { "Ugrave", 0xd9 }, { "Upsilon", 0x3a5 }, { "Uuml", 0xdc }, { "Xi", 0x39e },
    { "Yacute", 0xdd }, { "Yuml", 0x178 }, { "Zeta", 0x396 },
    { "aacute", 0xe1 }, { "acirc", 0xe2 }, { "acute", 0xb4 }, { "aelig", 0xe6 },
    { "agrave", 0xe0 }, { "alefsym", 0x2135 }, { "alpha", 0x3b1 },
    { "amp", 0x26 }, { "and", 0x2227 }, { "ang", 0x2220 }, { "apos", 0x27 },
    { "aring", 0xe5 }, { "asymp", 0x2248 }, { "atilde", 0xe3 },
    { "auml", 0xe4 }, { "bdquo", 0x201e }, { "beta", 0x3b2 },
    { "brvbar", 0xa6 }, { "bull", 0x2022 }, { "cap", 0x2229 },
    { "ccedil", 0xe7 }, { "cedil", 0xb8 }, { "cent", 0xa2 }, { "chi", 0x3c7 },
    { "circ", 0x2c6 }, { "clubs", 0x2663 }, { "cong", 0x2245 },
    { "copy", 0xa9 }, { "crarr", 0x21b5 }, { "cup", 0x222a },
    { "curren", 0xa4 }, { "dArr", 0x21d3 }, { "dagger", 0x2020 },
    { "darr", 0x2193 }, { "deg", 0xb0 }, { "delta", 0x3b4 },
    { "diams", 0x2666 }, { "divide", 0xf7 }, { "eacute", 0xe9 },
    { "ecirc", 0xea }, { "egrave", 0xe8 }, { "empty", 0x2205 },
    { "emsp", 0x2003 }, { "ensp", 0x2002 }, { "epsilon", 0x3b5 },
    { "equiv", 0x2261 }, { "eta", 0x3b7 }, { "eth", 0xf0 }, { "euml", 0xeb },
    { "euro", 0x20ac }, { "exist", 0x2203 }, { "fnof", 0x192 },
    { "forall", 0x2200 }, { "frac12", 0xbd }, { "frac14", 0xbc },
    { "frac34", 0xbe }, { "frasl", 0x2044 }, { "gamma", 0x3b3 },
    { "ge", 0x2265 }, { "gt", 0x3e }, { "hArr", 0x21d4 }, { "harr", 0x2194 },
    { "hearts", 0x2665 }, { "hellip", 0x2026 }, { "iacute", 0xed },
    { "icirc", 0xee }, { "iexcl", 0xa1 }, { "igrave", 0xec },
    { "image", 0x2111 }, { "infin", 0x221e }, { "int", 0x222b },
    { "iota", 0x3b9 }, { "iquest", 0xbf }, { "isin", 0x2208 }, { "iuml", 0xef },
    { "kappa", 0x3ba }, { "lArr", 0x21d0 }, { "lambda", 0x3bb },
    { "lang", 0x27e8 }, { "laquo", 0xab }, { "larr", 0x2190 },
    { "lceil", 0x2308 }, { "ldquo", 0x201c }, { "le", 0x2264 },
    { "lfloor", 0x230a }, { "lowast", 0x2217 }, { "loz", 0x25ca },
    { "lrm", 0x200e }, { "lsaquo", 0x2039 }, { "lsquo", 0x2018 },
    { "lt", 0x3c }, { "macr", 0xaf }, { "mdash", 0x2014 }, { "micro", 0xb5 },
    { "middot", 0xb7 }, { "minus", 0x2212 }, { "mu", 0x3bc },
    { "nabla", 0x2207 }, { "nbsp", 0xa0 }, { "ndash", 0x2013 },
    { "ne", 0x2260 }, { "ni", 0x220b }, { "not", 0xac }, { "notin", 0x2209 },
    { "nsub", 0x2284 }, { "ntilde", 0xf1 }, { "nu", 0x3bd }, { "oacute", 0xf3 },
    { "ocirc", 0xf4 }, { "oelig", 0x153 }, { "ograve", 0xf2 },
    { "oline", 0x203e }, { "omega", 0x3c9 }, { "omicron", 0x3bf },
    { "oplus", 0x2295 }, { "or", 0x2228 }, { "ordf", 0xaa }, { "ordm", 0xba },
    { "oslash", 0xf8 }, { "otilde", 0xf5 }, { "otimes", 0x2297 },
    { "ouml", 0xf6 }, { "para", 0xb6 }, { "part", 0x2202 },
    { "permil", 0x2030 }, { "perp", 0x22a5 }, { "phi", 0x3c6 }, { "pi", 0x3c0 },
    { "piv", 0x3d6 }, { "plusmn", 0xb1 }, { "pound", 0xa3 },
    { "prime", 0x2032 }, { "prod", 0x220f }, { "prop", 0x221d },
    { "psi", 0x3c8 }, { "quot", 0x22 }, { "rArr", 0x21d2 }, { "radic", 0x221a },
    { "rang", 0x27e9 }, { "raquo", 0xbb }, { "rarr", 0x2192 },
    { "rceil", 0x2309 }, { "rdquo", 0x201d }, { "real", 0x211c },
    { "reg", 0xae }, { "rfloor", 0x230b }, { "rho", 0x3c1 }, { "rlm", 0x200f },
    { "rsaquo", 0x203a }, { "rsquo", 0x2019 }, { "sbquo", 0x201a },
    { "scaron", 0x161 }, { "sdot", 0x22c5 }, { "sect", 0xa7 }, { "shy", 0xad },
    { "sigma", 0x3c3 }, { "sigmaf", 0x3c2 }, { "sim", 0x223c },
    { "spades", 0x2660 }, { "sub", 0x2282 }, { "sube", 0x2286 },
    { "sum", 0x2211 }, { "sup", 0x2283 }, { "sup1", 0xb9 }, { "sup2", 0xb2 },
    { "sup3", 0xb3 }, { "supe", 0x2287 }, { "szlig", 0xdf }, { "tau", 0x3c4 },
    { "there4", 0x2234 }, { "theta", 0x3b8 }, { "thetasym", 0x3d1 },
    { "thinsp", 0x2009 }, { "thorn", 0xfe }, { "tilde", 0x2dc },
    { "times", 0xd7 }, { "trade", 0x2122 }, { "uArr", 0x21d1 },
    { "uacute", 0xfa }, { "uarr", 0x2191 }, { "ucirc", 0xfb },
    { "ugrave", 0xf9 }, { "uml", 0xa8 }, { "upsih", 0x3d2 },
    { "upsilon", 0x3c5 }, { "uuml", 0xfc }, { "weierp", 0x2118 },
    { "xi", 0x3be }, { "yacute", 0xfd }, { "yen", 0xa5 }, { "yuml", 0xff },
    { "zeta", 0x3b6 }, { "zwj", 0x200d }, { "zwnj", 0x200c },
};
/* clang-format on */

/* Decodes the entity between `&` and `;`. Returns the length written to
   `out`, or EDECODE for an unknown entity. The result is never longer than the
   entity with its `&` and `;`. */
static int decode_entity(
    char *out, const pstring_t *entity, const entity_t *table, size_t count
) {
    if (pstrlen(entity) > 0 && pstrget(entity, 0) == '#')
        return decode_xml_number(out, entity);

    size_t low = 0, high = count;
    while (low < high) {
        size_t mid = low + (high - low) / 2;
        int order = pstrcmps(entity, table[mid].name, 0);

        if (order == 0)
            return (int)(pstr_write_utf8(out, table[mid].code) - out);
        if (order < 0)
            high = mid;
        else
            low = mid + 1;
    }

    return PSTRING_EDECODE;
}

static int decode_text(
    pstring_t *dst, const pstring_t *src, const entity_t *table, size_t count
) {
    if (!dst || !src)
        return PSTRTHROW_EINVAL;

    if (pstrreserve(dst, pstrlen(src)))
        return PSTRTHROW_ENOMEM;

    pstring_t search;
    pstrslice(&search, src, 0, pstrlen(src));

    const char *amp, *semi;
    const char *prev = pstrbuf(src);
    const char *end = pstrend(src);
    size_t i = 0;
    int shift;

    while ((amp = pstrchr(&search, '&'))) {
        if (pstrreserve(dst, i + amp - prev + 6))
            return THROW_RESTORE(dst, PSTRTHROW_ENOMEM);

        /* copy unescaped chunk */
        char *out = pstrend(dst);
        memcpy(&out[i], prev, amp - prev);
        i += amp - prev;

        /* find semicolon */
        pstrrange(&search, NULL, amp, end);
        if (!(semi = pstrchr(&search, ';')))
            return THROW_RESTORE(dst, PSTRTHROW_EDECODE);

        /* decode character entity */
        pstrrange(&search, NULL, amp + 1, semi);
        if ((shift = decode_entity(&out[i], &search, table, count)) < 0)
            return THROW_RESTORE(dst, PSTRTHROW_EDECODE);

        i += (size_t)shift;
        prev = semi + 1;
        pstrrange(&search, NULL, prev, end);
    }

    memcpy(&pstrend(dst)[i], prev, end - prev);
    pstr__setlen(dst, pstrlen(dst) + i + (end - prev));
    return PSTRING_OK;
}

int pstrdec_xml(pstring_t *dst, const pstring_t *src) {
    return decode_text(dst, src, xml_entities, ENTITY_COUNT(xml_entities));
}

int pstrdec_html(pstring_t *dst, const pstring_t *src) {
    return decode_text(dst, src, html_entities, ENTITY_COUNT(html_entities));
}
