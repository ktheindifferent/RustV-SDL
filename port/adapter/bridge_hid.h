/* RustV-SDL C variadic interface. SPDX-License-Identifier: Zlib */

#include "SDL_internal.h"
#include <stdarg.h>
_Static_assert(sizeof(va_list) == 24 && _Alignof(va_list) == 8, "Unexpected SysV argument list");

#ifndef RUSTV_NATIVE_VARIADIC
extern void RustV_v_register_global_error_format(const char *, void *);

void RustV_register_global_error_format(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    RustV_v_register_global_error_format(format, &args);
    va_end(args);
}

extern void RustV_v_register_device_error_format(void *, const char *, void *);

void RustV_register_device_error_format(void *dev, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    RustV_v_register_device_error_format(dev, format, &args);
    va_end(args);
}
#endif
