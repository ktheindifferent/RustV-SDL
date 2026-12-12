// RustV-SDL, an independent port based on SDL 3.4.14.
// Original SDL copyright (C) 1997-2026 Sam Lantinga <slouken@libsdl.org>.
// SPDX-License-Identifier: Zlib
// See ../LICENSE.txt.

float SDL_sRGBtoLinear(float v)
{
    return rv_sdl_srgb_to_linear(v);
}

float SDL_sRGBfromLinear(float v)
{
    return rv_sdl_srgb_from_linear(v);
}

float SDL_PQtoNits(float v)
{
    return rv_sdl_pq_to_nits(v);
}

float SDL_PQfromNits(float v)
{
    return rv_sdl_pq_from_nits(v);
}

void SDL_ConvertColorPrimaries(float *r, float *g, float *b, const float *matrix)
{
    const RustV_View transform = { (const Uint8 *)matrix, 9 * sizeof(float) };
    const rv_SdlTriple input = { *r, *g, *b };
    const rv_SdlTriple output = rv_sdl_primaries(input, transform);
    *r = output.p_red;
    *g = output.p_green;
    *b = output.p_blue;
}
