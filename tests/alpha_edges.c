// Uniform input and background must produce uniform output, including
// short rows, red in the top byte and a color key on three-byte sources.
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "alpha edges:%d %s (%s)\n", __LINE__, #x, SDL_GetError()); exit(1); } } while (0)

static void row(SDL_PixelFormat fmt)
{
    SDL_Surface *src = SDL_CreateSurface(7, 1, fmt);
    SDL_Surface *dst = SDL_CreateSurface(7, 1, fmt);
    CHECK(src && dst);
    CHECK(SDL_FillSurfaceRect(src, NULL, SDL_MapSurfaceRGB(src, 24, 128, 96)));
    CHECK(SDL_FillSurfaceRect(dst, NULL, SDL_MapSurfaceRGB(dst, 204, 28, 16)));
    CHECK(SDL_SetSurfaceAlphaMod(src, 153));
    CHECK(SDL_SetSurfaceBlendMode(src, SDL_BLENDMODE_BLEND));
    CHECK(SDL_BlitSurface(src, NULL, dst, NULL));
    printf("%s", SDL_GetPixelFormatName(fmt));
    for (int i = 0; i < 7; ++i) {
        Uint8 r, g, b, a;
        CHECK(SDL_ReadSurfacePixel(dst, i, 0, &r, &g, &b, &a));
        printf(" %02x%02x%02x", r, g, b);
#ifdef CHECK_PORT
        CHECK(r == 96 && g == 88 && b == 64);
#endif
    }
    puts("");
    SDL_DestroySurface(src);
    SDL_DestroySurface(dst);
}

static void keyed(SDL_PixelFormat fmt)
{
    SDL_Surface *src = SDL_CreateSurface(3, 1, fmt);
    SDL_Surface *dst = SDL_CreateSurface(3, 1, SDL_PIXELFORMAT_INDEX8);
    CHECK(src && dst);
    SDL_Palette *palette = SDL_CreateSurfacePalette(dst);
    CHECK(palette);
    SDL_Color colors[256];
    for (int i = 0; i < 256; ++i) {
        colors[i] = (SDL_Color){(Uint8)i, (Uint8)i, (Uint8)i, 255};
    }
    CHECK(SDL_SetPaletteColors(palette, colors, 0, 256));
    const Uint32 key = SDL_MapSurfaceRGB(src, 225, 225, 225);
    const SDL_Rect middle = {1, 0, 1, 1};
    CHECK(SDL_FillSurfaceRect(src, NULL, SDL_MapSurfaceRGB(src, 255, 255, 255)));
    CHECK(SDL_FillSurfaceRect(src, &middle, key));
    CHECK(SDL_FillSurfaceRect(dst, NULL, 32));
    CHECK(SDL_SetSurfaceColorKey(src, true, key));
    CHECK(SDL_SetSurfaceAlphaMod(src, 183));
    CHECK(SDL_SetSurfaceBlendMode(src, SDL_BLENDMODE_BLEND));
    CHECK(SDL_BlitSurface(src, NULL, dst, NULL));
    const Uint8 *p = dst->pixels;
    printf("%s to INDEX8, key at center over 32   %d %d %d\n", SDL_GetPixelFormatName(fmt), p[0], p[1], p[2]);
#ifdef CHECK_PORT
    CHECK(p[0] > 32 && p[1] == 32 && p[2] == p[0]);
#endif
    SDL_DestroySurface(src);
    SDL_DestroySurface(dst);
}

int main(void)
{
    row(SDL_PIXELFORMAT_XRGB8888);
    row(SDL_PIXELFORMAT_RGBX8888);
    keyed(SDL_PIXELFORMAT_RGB24);
    keyed(SDL_PIXELFORMAT_BGR24);
    SDL_Quit();
    return 0;
}
