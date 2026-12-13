// Public conversions which exercise the RGB paths, with a reusable
// destination buffer. Measure CPU time to exclude scheduling delays.
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%d: %s\n", __LINE__, SDL_GetError()); exit(1); } } while (0)
enum { W = 320, H = 180, RUNS = 5 };
#define LINEAR SDL_COLORSPACE_SRGB_LINEAR
#define SRGB SDL_COLORSPACE_SRGB

static void run(const char *name, SDL_Surface *src, SDL_Surface *dst)
{
    for (int j = 0; j < 7; ++j) {
        const clock_t start = clock();
        for (int n = 0; n < RUNS; ++n) CHECK(SDL_BlitSurface(src, NULL, dst, NULL));
        const double ms = (double)(clock() - start) / CLOCKS_PER_SEC * 1e3 / RUNS;
        printf("%s %.6f\n", name, ms);
    }
}

static SDL_Surface *surface(SDL_PixelFormat format, SDL_Colorspace cs)
{
    SDL_Surface *s = SDL_CreateSurface(W, H, format);
    CHECK(s);
    CHECK(SDL_SetSurfaceColorspace(s, cs));
    CHECK(SDL_SetSurfaceBlendMode(s, SDL_BLENDMODE_NONE));
    return s;
}

int main(void)
{
    SDL_Surface *bytes = surface(SDL_PIXELFORMAT_RGBA32, SRGB);
    SDL_Surface *ten = surface(SDL_PIXELFORMAT_ABGR2101010, SRGB);
    SDL_Surface *half = surface(SDL_PIXELFORMAT_RGBA64_FLOAT, LINEAR);
    SDL_Surface *wide = surface(SDL_PIXELFORMAT_RGBA128_FLOAT, LINEAR);
    SDL_Surface *target = surface(SDL_PIXELFORMAT_RGBA32, SRGB);
    SDL_Surface *small = surface(SDL_PIXELFORMAT_RGB565, SRGB);
    SDL_Surface *pq = surface(SDL_PIXELFORMAT_ABGR2101010, SDL_COLORSPACE_HDR10);
    for (int y = 0; y < H; ++y) {
        Uint8 *p = (Uint8 *)bytes->pixels + y * bytes->pitch;
        for (int x = 0; x < W; ++x) {
            *p++ = (Uint8)x;
            *p++ = (Uint8)y;
            *p++ = (Uint8)(x ^ y);
            *p++ = (Uint8)(x + y);
        }
    }
#ifdef PACKED
    SDL_Surface *bgra = surface(SDL_PIXELFORMAT_BGRA32, SRGB);
    SDL_Surface *rgb = surface(SDL_PIXELFORMAT_RGB24, SRGB);
    run("rgba-bgra", bytes, bgra);
    run("rgba-rgb", bytes, rgb);
    run("rgba-565", bytes, small);
    run("565-rgba", small, target);
    run("rgb-rgba", rgb, target);
    CHECK(SDL_SetSurfaceColorKey(bytes, true, SDL_MapSurfaceRGB(bytes, 0, 0, 0)));
    run("key-bgra", bytes, bgra);
    SDL_DestroySurface(rgb);
    SDL_DestroySurface(bgra);
#elif defined(ALPHA)
    SDL_Surface *bgra = surface(SDL_PIXELFORMAT_BGRA32, SRGB);
    SDL_Surface *rgb = surface(SDL_PIXELFORMAT_RGB24, SRGB);
    SDL_Surface *opaque = surface(SDL_PIXELFORMAT_XRGB8888, SRGB);
    SDL_Surface *second = surface(SDL_PIXELFORMAT_RGB565, SRGB);
    CHECK(SDL_BlitSurface(bytes, NULL, opaque, NULL));
    CHECK(SDL_BlitSurface(bytes, NULL, small, NULL));
    CHECK(SDL_SetSurfaceBlendMode(bytes, SDL_BLENDMODE_BLEND));
    CHECK(SDL_SetSurfaceBlendMode(opaque, SDL_BLENDMODE_BLEND));
    CHECK(SDL_SetSurfaceAlphaMod(opaque, 193));
    CHECK(SDL_SetSurfaceBlendMode(small, SDL_BLENDMODE_BLEND));
    CHECK(SDL_SetSurfaceAlphaMod(small, 181));
    run("over-rgba", bytes, target);
    run("over-bgra", bytes, bgra);
    run("over-565", bytes, small);
    run("over-rgb", bytes, rgb);
    run("fade-rgb", opaque, bgra);
    run("fade-565", small, second);
    SDL_DestroySurface(second);
    SDL_DestroySurface(opaque);
    SDL_DestroySurface(rgb);
    SDL_DestroySurface(bgra);
#else
    run("rgba-10", bytes, ten);
    run("rgba-f16", bytes, half);
    run("rgba-f32", bytes, wide);
    run("f16-rgba", half, target);
    run("f32-hdr", wide, pq);
    CHECK(SDL_SetSurfaceColorMod(bytes, 208, 147, 251));
    CHECK(SDL_SetSurfaceAlphaMod(bytes, 200));
    CHECK(SDL_SetSurfaceBlendMode(bytes, SDL_BLENDMODE_BLEND));
    run("blend-565", bytes, small);
#endif
    SDL_DestroySurface(bytes);
    SDL_DestroySurface(ten);
    SDL_DestroySurface(half);
    SDL_DestroySurface(wide);
    SDL_DestroySurface(target);
    SDL_DestroySurface(small);
    SDL_DestroySurface(pq);
    SDL_Quit();
    return 0;
}
