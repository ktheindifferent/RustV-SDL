/* RustV-SDL variadic ABI for the public SDL3 entry points.
   SPDX-License-Identifier: Zlib */
#include <SDL3/SDL.h>
#include <stdarg.h>

_Static_assert(sizeof(va_list) == 24 && _Alignof(va_list) == 8, "Unexpected SysV argument list");
_Static_assert(SDL_LOG_CATEGORY_APPLICATION == 0 && SDL_LOG_PRIORITY_TRACE == 1 &&
               SDL_LOG_PRIORITY_VERBOSE == 2 && SDL_LOG_PRIORITY_DEBUG == 3 &&
               SDL_LOG_PRIORITY_INFO == 4 && SDL_LOG_PRIORITY_WARN == 5 &&
               SDL_LOG_PRIORITY_ERROR == 6 && SDL_LOG_PRIORITY_CRITICAL == 7,
               "Unexpected SDL log priorities");

#ifndef RUSTV_NATIVE_VARIADIC
#define FORWARD(type, target, ...) do { \
    va_list args; \
    va_start(args, fmt); \
    type result = target(__VA_ARGS__, fmt, args); \
    va_end(args); \
    return result; \
} while (0)

size_t SDLCALL SDL_IOprintf(SDL_IOStream *stream, const char *fmt, ...)
{
    FORWARD(size_t, SDL_IOvprintf, stream);
}

int SDLCALL SDL_snprintf(char *dst, size_t capacity, const char *fmt, ...)
{
    FORWARD(int, SDL_vsnprintf, dst, capacity);
}

int SDLCALL SDL_swprintf(wchar_t *dst, size_t capacity, const wchar_t *fmt, ...)
{
    FORWARD(int, SDL_vswprintf, dst, capacity);
}

int SDLCALL SDL_sscanf(const char *text, const char *fmt, ...)
{
    FORWARD(int, SDL_vsscanf, text);
}

int SDLCALL SDL_asprintf(char **dst, const char *fmt, ...)
{
    FORWARD(int, SDL_vasprintf, dst);
}

#define LOG(category, priority) do { \
    va_list args; \
    va_start(args, fmt); \
    SDL_LogMessageV(category, priority, fmt, args); \
    va_end(args); \
} while (0)

void SDLCALL SDL_Log(const char *fmt, ...)
{
    LOG(SDL_LOG_CATEGORY_APPLICATION, SDL_LOG_PRIORITY_INFO);
}

void SDLCALL SDL_LogMessage(int category, SDL_LogPriority priority, const char *fmt, ...)
{
    LOG(category, priority);
}

#define LOG_LEVEL(name, level) \
    void SDLCALL SDL_Log##name(int category, const char *fmt, ...) \
    { \
        LOG(category, SDL_LOG_PRIORITY_##level); \
    }

LOG_LEVEL(Trace, TRACE)
LOG_LEVEL(Verbose, VERBOSE)
LOG_LEVEL(Debug, DEBUG)
LOG_LEVEL(Info, INFO)
LOG_LEVEL(Warn, WARN)
LOG_LEVEL(Error, ERROR)
LOG_LEVEL(Critical, CRITICAL)

/* The formatter uses a fresh va_list if the stack buffer was too small. */
extern bool RustV_DynamicFormat(bool, SDL_Renderer *, float, float, const char *, void *, void *);

#define FORMAT(render, target, x, y) do { \
    va_list args, second; \
    va_start(args, fmt); \
    va_copy(second, args); \
    bool result = RustV_DynamicFormat(render, target, x, y, fmt, &args, &second); \
    va_end(second); \
    va_end(args); \
    return result; \
} while (0)

bool SDLCALL SDL_SetError(const char *fmt, ...)
{
    FORMAT(false, NULL, 0.0f, 0.0f);
}

bool SDLCALL SDL_RenderDebugTextFormat(SDL_Renderer *renderer, float x, float y, const char *fmt, ...)
{
    FORMAT(true, renderer, x, y);
}
#endif
