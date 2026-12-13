// RustV-SDL, an independent port based on SDL 3.4.14.
// Original SDL copyright (C) 1997-2026 Sam Lantinga <slouken@libsdl.org>.
// SPDX-License-Identifier: Zlib
// See ../LICENSE.txt.

#include "rustv_sdl.h"

// Raw C strings do not carry a size. Establish a readable window at
// the boundary, including when the caller supplied no terminator.
static RustV_View TextView(const char *text, size_t maxlen)
{
    const size_t size = maxlen == SIZE_MAX ? SDL_strlen(text) : SDL_strnlen(text, maxlen);
    const RustV_View view = { (const Uint8 *)text, size };
    return view;
}

static RustV_View WideView(const wchar_t *text, size_t maxlen)
{
    const size_t size = maxlen == SIZE_MAX ? SDL_wcslen(text) : SDL_wcsnlen(text, maxlen);
    const RustV_View view = { (const Uint8 *)text, size * sizeof(wchar_t) };
    return view;
}

static RustV_Buffer TextBuffer(void *data, size_t size)
{
    const RustV_Buffer buffer = { (Uint8 *)data, size };
    return buffer;
}

char *SDL_UCS4ToUTF8(Uint32 codepoint, char *dst)
{
    if (!dst) {
        return NULL;
    }
    return dst + rv_sdl_ucs4_to_utf8(codepoint, TextBuffer(dst, 4));
}

int SDL_CaseFoldUnicode(Uint32 from, Uint32 *to)
{
    const rv_SdlFold fold = rv_sdl_case_fold(from);
    to[0] = (Uint32)fold.p_first;
    if (fold.p_second) {
        to[1] = (Uint32)fold.p_second;
        if (fold.p_third) {
            to[2] = (Uint32)fold.p_third;
            return 3;
        }
        return 2;
    }
    return 1;
}

Uint32 SDL_StepUTF8(const char **pstr, size_t *pslen)
{
    const size_t limit = pslen && *pslen < 4 ? *pslen : 4;
    const rv_SdlRune rune = rv_sdl_utf8_next(TextView(*pstr, limit));
    if (rune.p_bytes) {
        *pstr += rune.p_bytes;
        if (pslen) {
            *pslen -= (size_t)rune.p_bytes;
        }
    }
    return (Uint32)rune.p_code;
}

Uint32 SDL_StepBackUTF8(const char *start, const char **pstr)
{
    if (!pstr || *pstr <= start) {
        return 0;
    }
    const RustV_View text = { (const Uint8 *)start, (size_t)(*pstr - start) };
    const rv_SdlRune rune = rv_sdl_utf8_back(text);
    *pstr -= rune.p_bytes;
    return (Uint32)rune.p_code;
}

size_t SDL_utf8strlen(const char *text)
{
    return (size_t)rv_sdl_utf8_length(TextView(text, SIZE_MAX));
}

size_t SDL_utf8strnlen(const char *text, size_t size)
{
    return (size_t)rv_sdl_utf8_length(TextView(text, size));
}

size_t SDL_utf8strlcpy(char *dst, const char *src, size_t size)
{
    if (!size) {
        return 0;
    }
    return (size_t)rv_sdl_text_copy(TextBuffer(dst, size), TextView(src, SIZE_MAX), 1, true);
}

size_t SDL_strlcpy(char *dst, const char *src, size_t size)
{
    return (size_t)rv_sdl_text_copy(TextBuffer(dst, size), TextView(src, SIZE_MAX), 1, false);
}

size_t SDL_wcslcpy(wchar_t *dst, const wchar_t *src, size_t size)
{
    return (size_t)rv_sdl_text_copy(TextBuffer(dst, size * sizeof(*dst)), WideView(src, SIZE_MAX), sizeof(*dst), false);
}

size_t SDL_strlcat(char *dst, const char *src, size_t size)
{
    const size_t used = size ? SDL_strnlen(dst, size) : 0;
    return used + (used < size ? SDL_strlcpy(dst + used, src, size - used) : SDL_strlen(src));
}

size_t SDL_wcslcat(wchar_t *dst, const wchar_t *src, size_t size)
{
    const size_t used = size ? SDL_wcsnlen(dst, size) : 0;
    return used + (used < size ? SDL_wcslcpy(dst + used, src, size - used) : SDL_wcslen(src));
}

static void *TextDup(RustV_View text, size_t width)
{
    if (text.size > SIZE_MAX - width) {
        return NULL;
    }
    const size_t size = (size_t)text.size + width;
    void *copy = SDL_malloc(size);
    if (copy) {
        rv_sdl_text_copy(TextBuffer(copy, size), text, width, false);
    }
    return copy;
}

char *SDL_strdup(const char *text)
{
    return (char *)TextDup(TextView(text, SIZE_MAX), 1);
}

char *SDL_strndup(const char *text, size_t maxlen)
{
    return (char *)TextDup(TextView(text, maxlen), 1);
}

wchar_t *SDL_wcsdup(const wchar_t *text)
{
    return (wchar_t *)TextDup(WideView(text, SIZE_MAX), sizeof(*text));
}

char *SDL_strrev(char *text)
{
    rv_sdl_text_reverse(TextBuffer(text, SDL_strlen(text)));
    return text;
}

char *SDL_strupr(char *text)
{
    rv_sdl_text_ascii(TextBuffer(text, SDL_strlen(text)), true);
    return text;
}

char *SDL_strlwr(char *text)
{
    rv_sdl_text_ascii(TextBuffer(text, SDL_strlen(text)), false);
    return text;
}

static char *TextCharacter(const char *text, int c, bool reverse)
{
    const RustV_View view = TextView(text, SIZE_MAX);
    const Uint64 pos = rv_sdl_text_character(view, (Uint8)c, reverse);
    return pos <= view.size ? (char *)text + pos : NULL;
}

char *SDL_strchr(const char *text, int c)
{
    return TextCharacter(text, c, false);
}

char *SDL_strrchr(const char *text, int c)
{
    return TextCharacter(text, c, true);
}

char *SDL_strpbrk(const char *text, const char *set)
{
    const RustV_View view = TextView(text, SIZE_MAX);
    const Uint64 pos = rv_sdl_text_break(view, TextView(set, SIZE_MAX));
    return pos < view.size ? (char *)text + pos : NULL;
}

char *SDL_strnstr(const char *text, const char *key, size_t maxlen)
{
    const RustV_View view = TextView(text, maxlen);
    const Uint64 pos = rv_sdl_text_find(view, TextView(key, SIZE_MAX), 1);
    return pos <= view.size ? (char *)text + pos : NULL;
}

char *SDL_strstr(const char *text, const char *key)
{
    return SDL_strnstr(text, key, SIZE_MAX);
}

wchar_t *SDL_wcsnstr(const wchar_t *text, const wchar_t *key, size_t maxlen)
{
    const RustV_View view = WideView(text, maxlen);
    const Uint64 pos = rv_sdl_text_find(view, WideView(key, SIZE_MAX), sizeof(*text));
    return pos <= view.size ? (wchar_t *)text + pos / sizeof(*text) : NULL;
}

wchar_t *SDL_wcsstr(const wchar_t *text, const wchar_t *key)
{
    return SDL_wcsnstr(text, key, SIZE_MAX);
}

char *SDL_strcasestr(const char *text, const char *key)
{
    const RustV_View view = TextView(text, SIZE_MAX);
    const RustV_View needle = TextView(key, SIZE_MAX);
    const Uint64 pos = rv_sdl_text_case_find(view, needle);
    return pos < view.size || !needle.size ? (char *)text + pos : NULL;
}

int SDL_strncmp(const char *a, const char *b, size_t size)
{
    return (int)rv_sdl_text_compare(TextView(a, size), TextView(b, size), 1, false);
}

int SDL_strcmp(const char *a, const char *b)
{
    return SDL_strncmp(a, b, SIZE_MAX);
}

int SDL_wcsncmp(const wchar_t *a, const wchar_t *b, size_t size)
{
    return (int)rv_sdl_text_compare(WideView(a, size), WideView(b, size), sizeof(*a), (wchar_t)-1 < 0);
}

int SDL_wcscmp(const wchar_t *a, const wchar_t *b)
{
    return SDL_wcsncmp(a, b, SIZE_MAX);
}

int SDL_strncasecmp(const char *a, const char *b, size_t size)
{
    return (int)rv_sdl_text_case_compare(TextView(a, size), TextView(b, size), 1);
}

int SDL_strcasecmp(const char *a, const char *b)
{
    return SDL_strncasecmp(a, b, SIZE_MAX);
}

int SDL_wcsncasecmp(const wchar_t *a, const wchar_t *b, size_t size)
{
    return (int)rv_sdl_text_case_compare(WideView(a, size), WideView(b, size), sizeof(*a));
}

int SDL_wcscasecmp(const wchar_t *a, const wchar_t *b)
{
    return SDL_wcsncasecmp(a, b, SIZE_MAX);
}

// SDL's integer APIs take no capacity. Use scratch space sized for the
// largest binary representation, including sign and terminator.
static char *TextInteger(Uint64 magnitude, bool negative, char *dst, int radix)
{
    char temp[66];
    const Uint64 length = rv_sdl_text_integer(TextBuffer(temp, sizeof(temp)), magnitude, negative, (Uint64)radix);
    if (length) {
        SDL_memcpy(dst, temp, (size_t)length + 1);
    } else {
        *dst = 0;
    }
    return dst;
}

char *SDL_lltoa(long long value, char *dst, int radix)
{
    const Uint64 magnitude = value < 0 ? 0 - (Uint64)value : (Uint64)value;
    return TextInteger(magnitude, value < 0, dst, radix);
}

char *SDL_ulltoa(unsigned long long value, char *dst, int radix)
{
    return TextInteger(value, false, dst, radix);
}

char *SDL_itoa(int value, char *dst, int radix)
{
    return SDL_lltoa(value, dst, radix);
}

char *SDL_uitoa(unsigned int value, char *dst, int radix)
{
    return SDL_ulltoa(value, dst, radix);
}

char *SDL_ltoa(long value, char *dst, int radix)
{
    return SDL_lltoa(value, dst, radix);
}

char *SDL_ultoa(unsigned long value, char *dst, int radix)
{
    return SDL_ulltoa(value, dst, radix);
}
