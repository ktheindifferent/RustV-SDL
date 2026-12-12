// RustV-SDL, an independent port based on SDL 3.4.14.
// Original SDL copyright (C) 1997-2026 Sam Lantinga <slouken@libsdl.org>.
// SPDX-License-Identifier: Zlib
// See ../LICENSE.txt.

// SDL checks bounds, locks the surfaces and selects a matching format
// before either of these routines runs.
#include "rustv_sdl.h"

static bool RustV_Stretch(SDL_Surface *src, const SDL_Rect *s, SDL_Surface *dst, const SDL_Rect *d, bool linear)
{
    if (s->w <= 0 || s->h <= 0 || d->w <= 0 || d->h <= 0) {
        return true;
    }
    const int stride = SDL_BYTESPERPIXEL(dst->format);
    // SDL's generic nearest fallback moves single bytes at the format's origin.
    const int bytes = (stride > 0 && stride <= 4) ? stride : 1;
    if (src->pitch <= 0 || dst->pitch <= 0 || !src->pixels || !dst->pixels ||
        (Uint64)s->w * bytes > (Uint64)src->pitch || (Uint64)d->w * bytes > (Uint64)dst->pitch) {
        return SDL_SetError("Invalid surface storage");
    }
    const rv_SdlPlane from = { s->w, s->h, src->pitch };
    const rv_SdlPlane to = { d->w, d->h, dst->pitch };
    const RustV_View input = {
        (const Uint8 *)src->pixels + (size_t)s->y * src->pitch + (size_t)s->x * stride,
        (Uint64)(s->h - 1) * src->pitch + (Uint64)s->w * bytes
    };
    const RustV_Buffer output = {
        (Uint8 *)dst->pixels + (size_t)d->y * dst->pitch + (size_t)d->x * stride,
        (Uint64)(d->h - 1) * dst->pitch + (Uint64)d->w * bytes
    };
    const uintptr_t a = (uintptr_t)input.data;
    const uintptr_t b = (uintptr_t)output.data;
    const bool independent = (a < b) ? b - a >= input.size : a - b >= output.size;
    if (!linear) {
        return rv_sdl_nearest(input, from, output, to, bytes, independent);
    }
    bool precise = false;
#ifdef SDL_SSE2_INTRINSICS
    precise = SDL_HasSSE2();
#endif
#ifdef SDL_NEON_INTRINSICS
    precise = precise || SDL_HasNEON();
#endif
    return rv_sdl_bilinear(input, from, output, to, precise, independent);
}

static bool SDL_StretchSurfaceUncheckedLinear(SDL_Surface *src, const SDL_Rect *s, SDL_Surface *dst, const SDL_Rect *d)
{
    return RustV_Stretch(src, s, dst, d, true);
}

static bool SDL_StretchSurfaceUncheckedNearest(SDL_Surface *src, const SDL_Rect *s, SDL_Surface *dst, const SDL_Rect *d)
{
    return RustV_Stretch(src, s, dst, d, false);
}
