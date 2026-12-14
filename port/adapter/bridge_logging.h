/* RustV-SDL C variadic interface. SPDX-License-Identifier: Zlib */

#include "SDL_internal.h"
#include <stdarg.h>
_Static_assert(sizeof(va_list) == 24 && _Alignof(va_list) == 8, "Unexpected SysV argument list");
#include "rv_contract.h"
RV_CHECK_CALL(SDL_SetError, bool, (const char *, ...));
RV_CHECK_CALL(SDL_LogMessage, void, (int, SDL_LogPriority, const char *, ...));

#ifndef RUSTV_NATIVE_VARIADIC
extern void RustV_v_SDL_Log(const char *, void *);

void SDL_Log_REAL(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    RustV_v_SDL_Log(fmt, &args);
    va_end(args);
}

extern void RustV_v_SDL_LogTrace(int, const char *, void *);

void SDL_LogTrace_REAL(int category, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    RustV_v_SDL_LogTrace(category, fmt, &args);
    va_end(args);
}

extern void RustV_v_SDL_LogVerbose(int, const char *, void *);

void SDL_LogVerbose_REAL(int category, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    RustV_v_SDL_LogVerbose(category, fmt, &args);
    va_end(args);
}

extern void RustV_v_SDL_LogDebug(int, const char *, void *);

void SDL_LogDebug_REAL(int category, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    RustV_v_SDL_LogDebug(category, fmt, &args);
    va_end(args);
}

extern void RustV_v_SDL_LogInfo(int, const char *, void *);

void SDL_LogInfo_REAL(int category, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    RustV_v_SDL_LogInfo(category, fmt, &args);
    va_end(args);
}

extern void RustV_v_SDL_LogWarn(int, const char *, void *);

void SDL_LogWarn_REAL(int category, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    RustV_v_SDL_LogWarn(category, fmt, &args);
    va_end(args);
}

extern void RustV_v_SDL_LogError(int, const char *, void *);

void SDL_LogError_REAL(int category, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    RustV_v_SDL_LogError(category, fmt, &args);
    va_end(args);
}

extern void RustV_v_SDL_LogCritical(int, const char *, void *);

void SDL_LogCritical_REAL(int category, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    RustV_v_SDL_LogCritical(category, fmt, &args);
    va_end(args);
}

extern void RustV_v_SDL_LogMessage(int, SDL_LogPriority, const char *, void *);

void SDL_LogMessage_REAL(int category, SDL_LogPriority priority, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    RustV_v_SDL_LogMessage(category, priority, fmt, &args);
    va_end(args);
}

extern bool RustV_v_SDL_SetError(const char *, void *);

bool SDL_SetError_REAL(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    bool result = RustV_v_SDL_SetError(fmt, &args);
    va_end(args);
    return result;
}

extern void RustV_v_debug_print(const char *, void *);

void RustV_debug_print(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    RustV_v_debug_print(fmt, &args);
    va_end(args);
}
#endif
