/* RustV-SDL variadic ABI for the debug text formatter. See ../LICENSE.txt. */
#include "SDL_internal.h"
#include <stdarg.h>
_Static_assert(sizeof(va_list) == 24 && _Alignof(va_list) == 8, "Unexpected SysV argument list");
#include "rv_contract.h"
RV_CHECK_CALL(SDL_RenderDebugTextFormat, bool, (SDL_Renderer *, float, float, const char *, ...));

#ifndef RUSTV_NATIVE_VARIADIC
extern bool RustV_RenderDebugTextV(SDL_Renderer *, float, float, const char *, void *);
const char *RustV_NextString(void *args)
{
    return va_arg(*(va_list *)args, const char *);
}

bool SDL_RenderDebugTextFormat(SDL_Renderer *renderer, float x, float y, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    bool result = RustV_RenderDebugTextV(renderer, x, y, fmt, &ap);
    va_end(ap);
    return result;
}
#endif
