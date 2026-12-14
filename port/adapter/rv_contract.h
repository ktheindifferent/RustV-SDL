/* Compile both sides of each RustV interface against the same SDL ABI.
   SPDX-License-Identifier: Zlib */
#pragma once
#include "SDL_internal.h"
#include <stddef.h>

#define RV_CHECK_RECORD(record, bytes, alignment) \
    _Static_assert(sizeof(record) == (bytes), "Unexpected size of " #record); \
    _Static_assert(_Alignof(record) == (alignment), "Unexpected alignment of " #record)
#define RV_CHECK_OFFSET(record, member, bytes) \
    _Static_assert(offsetof(record, member) == (bytes), "Unexpected offset of " #record "." #member)
#define RV_CHECK_CALL(name, result, params) \
    _Static_assert(_Generic(&(name), result (SDLCALL *) params: 1, default: 0), \
                   "Unexpected signature of " #name)
