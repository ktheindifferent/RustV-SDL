/* RustV-SDL C variadic interface. SPDX-License-Identifier: Zlib */

#include "SDL_internal.h"
#include <stdarg.h>
_Static_assert(sizeof(va_list) == 24 && _Alignof(va_list) == 8, "Unexpected SysV argument list");

#ifndef RUSTV_NATIVE_VARIADIC
extern bool RustV_v_SDL_DBus_CallMethodOnConnection(void *, void **, const char *, const char *, const char *, const char *, void *);

bool SDL_DBus_CallMethodOnConnection(void *conn, void **save_reply, const char *node, const char *path, const char *interface, const char *method, ...)
{
    va_list args;
    va_start(args, method);
    bool result = RustV_v_SDL_DBus_CallMethodOnConnection(conn, save_reply, node, path, interface, method, &args);
    va_end(args);
    return result;
}

extern bool RustV_v_SDL_DBus_CallMethod(void **, const char *, const char *, const char *, const char *, void *);

bool SDL_DBus_CallMethod(void **save_reply, const char *node, const char *path, const char *interface, const char *method, ...)
{
    va_list args;
    va_start(args, method);
    bool result = RustV_v_SDL_DBus_CallMethod(save_reply, node, path, interface, method, &args);
    va_end(args);
    return result;
}

extern bool RustV_v_SDL_DBus_CallVoidMethodOnConnection(void *, const char *, const char *, const char *, const char *, void *);

bool SDL_DBus_CallVoidMethodOnConnection(void *conn, const char *node, const char *path, const char *interface, const char *method, ...)
{
    va_list args;
    va_start(args, method);
    bool result = RustV_v_SDL_DBus_CallVoidMethodOnConnection(conn, node, path, interface, method, &args);
    va_end(args);
    return result;
}

extern bool RustV_v_SDL_DBus_CallVoidMethod(const char *, const char *, const char *, const char *, void *);

bool SDL_DBus_CallVoidMethod(const char *node, const char *path, const char *interface, const char *method, ...)
{
    va_list args;
    va_start(args, method);
    bool result = RustV_v_SDL_DBus_CallVoidMethod(node, path, interface, method, &args);
    va_end(args);
    return result;
}

int RustV_NextInt(void *values)
{
    return va_arg(*(va_list *)values, int);
}

void *RustV_NextPointer(void *values)
{
    return va_arg(*(va_list *)values, void *);
}
#endif
