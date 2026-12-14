/* RustV-SDL C variadic interface. SPDX-License-Identifier: Zlib */

#include "SDL_internal.h"
#include <stdarg.h>
_Static_assert(sizeof(va_list) == 24 && _Alignof(va_list) == 8, "Unexpected SysV argument list");
#include "rv_contract.h"
RV_CHECK_CALL(SDL_sscanf, int, (const char *, const char *, ...));
RV_CHECK_CALL(SDL_snprintf, int, (char *, size_t, const char *, ...));
RV_CHECK_CALL(SDL_swprintf, int, (wchar_t *, size_t, const wchar_t *, ...));
RV_CHECK_CALL(SDL_asprintf, int, (char **, const char *, ...));

#ifndef RUSTV_NATIVE_VARIADIC
extern int RustV_v_SDL_sscanf(const char *, const char *, void *);

int SDL_sscanf_REAL(const char *text, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    int result = RustV_v_SDL_sscanf(text, fmt, &args);
    va_end(args);
    return result;
}

extern int RustV_v_SDL_snprintf(char *, size_t, const char *, void *);

int SDL_snprintf_REAL(char *text, size_t maxlen, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    int result = RustV_v_SDL_snprintf(text, maxlen, fmt, &args);
    va_end(args);
    return result;
}

extern int RustV_v_SDL_swprintf(wchar_t *, size_t, const wchar_t *, void *);

int SDL_swprintf_REAL(wchar_t *text, size_t maxlen, const wchar_t *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    int result = RustV_v_SDL_swprintf(text, maxlen, fmt, &args);
    va_end(args);
    return result;
}

extern int RustV_v_SDL_asprintf(char **, const char *, void *);

int SDL_asprintf_REAL(char **strp, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    int result = RustV_v_SDL_asprintf(strp, fmt, &args);
    va_end(args);
    return result;
}
#endif
