/* RustV-SDL C variadic interface. SPDX-License-Identifier: Zlib */

#include "SDL_internal.h"
#include <stdarg.h>
_Static_assert(sizeof(va_list) == 24 && _Alignof(va_list) == 8, "Unexpected SysV argument list");
#include "rv_contract.h"
RV_CHECK_CALL(SDL_IOprintf, size_t, (SDL_IOStream *, const char *, ...));

#ifndef RUSTV_NATIVE_VARIADIC
extern size_t RustV_v_SDL_IOprintf(SDL_IOStream *, const char *, void *);

size_t SDL_IOprintf_REAL(SDL_IOStream *context, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    size_t result = RustV_v_SDL_IOprintf(context, fmt, &args);
    va_end(args);
    return result;
}
#endif
