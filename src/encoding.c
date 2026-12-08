/*  pstring - fully-featured string library for C

    SPDX-FileCopyrightText: 2026 Предраг Јовановић
    SPDX-License-Identifier: Apache-2.0

    Copyright 2026 Предраг Јовановић

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

    http://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
    See the License for the specific language governing permissions and
    limitations under the License.
*/

#include <pstring/core.h>
#include <pstring/encoding.h>

#include <string.h>

#define MAX_ENCODINGS 32

typedef struct encoding {
    const char *name;
    pstrenc_fn *enc;
    pstrenc_fn *dec;
} encoding_t;

static const encoding_t builtin[] = {
    { "base32", pstrenc_base32, pstrdec_base32 },
    { "base64", pstrenc_base64, pstrdec_base64 },
    { "base64url", pstrenc_base64url, pstrdec_base64url },
    { "base64url-nopad", pstrenc_base64url_nopad, pstrdec_base64url_nopad },
    { "cstring", pstrenc_cstring, pstrdec_cstring },
    { "hex", pstrenc_hex, pstrdec_hex },
    { "html", pstrenc_html, pstrdec_html },
    { "json", pstrenc_json, pstrdec_json },
    { "shell", pstrenc_shell, pstrdec_shell },
    { "url", pstrenc_url, pstrdec_url },
    { "xml", pstrenc_xml, pstrdec_xml },
};

static encoding_t registered[MAX_ENCODINGS];
static size_t nregistered;

static const encoding_t *find_encoding(const char *name) {
    for (size_t i = 0; i < nregistered; i++)
        if (0 == strcmp(name, registered[i].name))
            return &registered[i];

    for (size_t i = 0; i < sizeof(builtin) / sizeof(builtin[0]); i++)
        if (0 == strcmp(name, builtin[i].name))
            return &builtin[i];

    return NULL;
}

int pstrenc_register(const char *name, pstrenc_fn *enc, pstrenc_fn *dec) {
    if (!name || !*name || (!enc && !dec))
        return PSTRTHROW_EINVAL;

    size_t i = 0;
    while (i < nregistered && 0 != strcmp(name, registered[i].name))
        i++;

    if (i == MAX_ENCODINGS)
        return PSTRTHROW(PSTRING_ENOMEM, "too many encodings");

    registered[i] = (encoding_t) { name, enc, dec };
    if (i == nregistered)
        nregistered++;

    return PSTRING_OK;
}

int pstrenc(pstring_t *dst, const pstring_t *src, const char *enc) {
    if (!dst || !src || !enc)
        return PSTRTHROW_EINVAL;

    const encoding_t *found = find_encoding(enc);
    return found && found->enc ? found->enc(dst, src) : PSTRTHROW_ENOSYS;
}

int pstrdec(pstring_t *dst, const pstring_t *src, const char *enc) {
    if (!dst || !src || !enc)
        return PSTRTHROW_EINVAL;

    const encoding_t *found = find_encoding(enc);
    return found && found->dec ? found->dec(dst, src) : PSTRTHROW_ENOSYS;
}
