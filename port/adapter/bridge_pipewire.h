/* RustV-SDL C variadic interface. SPDX-License-Identifier: Zlib */

#include "SDL_internal.h"
#include <stdarg.h>
#include <spa/pod/builder.h>
#include <spa/pod/parser.h>

int RustV_PodAdd(struct spa_pod_builder *builder, ...)
{
    va_list ap;
    va_start(ap, builder);
    int result = spa_pod_builder_addv(builder, ap);
    va_end(ap);
    return result;
}

int RustV_PodGet(struct spa_pod_parser *parser, ...)
{
    va_list ap;
    va_start(ap, parser);
    int result = spa_pod_parser_getv(parser, ap);
    va_end(ap);
    return result;
}
