// RustV-SDL, an independent port based on SDL 3.4.14.
// Original SDL copyright (C) 1997-2026 Sam Lantinga <slouken@libsdl.org>.
// SPDX-License-Identifier: Zlib
// See ../LICENSE.txt.

SDL_COMPILE_TIME_ASSERT(rv_color, sizeof(SDL_Color) == 4 && offsetof(SDL_Color, r) == 0 &&
                        offsetof(SDL_Color, g) == 1 && offsetof(SDL_Color, b) == 2 && offsetof(SDL_Color, a) == 3);

static RustV_View RustV_Colors(const SDL_Palette *palette)
{
    const RustV_View view = {
        palette ? (const Uint8 *)palette->colors : NULL,
        palette && palette->ncolors > 0 ? (Uint64)palette->ncolors * sizeof(SDL_Color) : 0
    };
    return view;
}

static Uint32 RustV_RGBA(Uint8 r, Uint8 g, Uint8 b, Uint8 a)
{
    return ((Uint32)r << 24) | ((Uint32)g << 16) | ((Uint32)b << 8) | a;
}

void SDL_DitherPalette(SDL_Palette *palette)
{
    const RustV_Buffer out = { (Uint8 *)palette->colors, RustV_Colors(palette).size };
    rv_sdl_dither(out);
}

static Uint8 SDL_FindColor(const SDL_Palette *palette, Uint8 r, Uint8 g, Uint8 b, Uint8 a)
{
    return (Uint8)rv_sdl_find_color(RustV_Colors(palette), RustV_RGBA(r, g, b, a));
}

void SDL_DetectPalette(const SDL_Palette *palette, bool *opaque, bool *has_alpha)
{
    const rv_SdlPaletteAlpha result = rv_sdl_detect_palette(RustV_Colors(palette));
    *opaque = result.p_opaque;
    *has_alpha = result.p_has_alpha;
}

bool SDL_IsSamePalette(const SDL_Palette *src, const SDL_Palette *dst)
{
    return src == dst || rv_sdl_same_palette(RustV_Colors(src), RustV_Colors(dst));
}

static Uint32 RustV_MapColor(const SDL_PixelFormatDetails *format, const SDL_Palette *palette,
                             Uint8 r, Uint8 g, Uint8 b, Uint8 a, bool alpha)
{
    CHECK_PARAM(!format) {
        SDL_InvalidParamError("format");
        return 0;
    }
    if (SDL_ISPIXELFORMAT_INDEXED(format->format)) {
        CHECK_PARAM(!palette) {
            SDL_InvalidParamError("palette");
            return 0;
        }
        return SDL_FindColor(palette, r, g, b, a);
    }
    return (Uint32)rv_sdl_pack(RustV_Format(format), RustV_RGBA(r, g, b, a), alpha);
}

Uint32 SDLCALL SDL_MapRGB(const SDL_PixelFormatDetails *format, const SDL_Palette *palette, Uint8 r, Uint8 g, Uint8 b)
{
    return RustV_MapColor(format, palette, r, g, b, SDL_ALPHA_OPAQUE, false);
}

Uint32 SDLCALL SDL_MapRGBA(const SDL_PixelFormatDetails *format, const SDL_Palette *palette, Uint8 r, Uint8 g, Uint8 b, Uint8 a)
{
    return RustV_MapColor(format, palette, r, g, b, a, true);
}

static void RustV_GetColor(Uint32 pixel, const SDL_PixelFormatDetails *format, const SDL_Palette *palette,
                           Uint8 *r, Uint8 *g, Uint8 *b, Uint8 *a)
{
    Uint32 rgba = 0;
    if (format) {
        if (SDL_ISPIXELFORMAT_INDEXED(format->format)) {
            rgba = (Uint32)rv_sdl_palette_color(RustV_Colors(palette), pixel);
        } else {
            rgba = (Uint32)rv_sdl_unpack(RustV_Format(format), pixel);
        }
    }
    if (r) { *r = (Uint8)(rgba >> 24); }
    if (g) { *g = (Uint8)(rgba >> 16); }
    if (b) { *b = (Uint8)(rgba >> 8); }
    if (a) { *a = (Uint8)rgba; }
}

void SDLCALL SDL_GetRGB(Uint32 pixel, const SDL_PixelFormatDetails *format, const SDL_Palette *palette,
                       Uint8 *r, Uint8 *g, Uint8 *b)
{
    RustV_GetColor(pixel, format, palette, r, g, b, NULL);
}

void SDLCALL SDL_GetRGBA(Uint32 pixel, const SDL_PixelFormatDetails *format, const SDL_Palette *palette,
                        Uint8 *r, Uint8 *g, Uint8 *b, Uint8 *a)
{
    RustV_GetColor(pixel, format, palette, r, g, b, a);
}
