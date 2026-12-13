// Compare RustV-only conversion with the public, unmodified SDL library.
#include <SDL3/SDL.h>
#include "rustv_sdl.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%d: %s (%s)\n", __LINE__, #c, SDL_GetError()); exit(1); } } while (0)

static const SDL_PixelFormat formats[] = {
    SDL_PIXELFORMAT_RGB332, SDL_PIXELFORMAT_XRGB4444, SDL_PIXELFORMAT_XBGR4444,
    SDL_PIXELFORMAT_XRGB1555, SDL_PIXELFORMAT_XBGR1555, SDL_PIXELFORMAT_ARGB4444,
    SDL_PIXELFORMAT_RGBA4444, SDL_PIXELFORMAT_ABGR4444, SDL_PIXELFORMAT_BGRA4444,
    SDL_PIXELFORMAT_ARGB1555, SDL_PIXELFORMAT_RGBA5551, SDL_PIXELFORMAT_ABGR1555,
    SDL_PIXELFORMAT_BGRA5551, SDL_PIXELFORMAT_RGB565, SDL_PIXELFORMAT_BGR565,
    SDL_PIXELFORMAT_RGB24, SDL_PIXELFORMAT_BGR24, SDL_PIXELFORMAT_XRGB8888,
    SDL_PIXELFORMAT_RGBX8888, SDL_PIXELFORMAT_XBGR8888, SDL_PIXELFORMAT_BGRX8888,
    SDL_PIXELFORMAT_ARGB8888, SDL_PIXELFORMAT_RGBA8888, SDL_PIXELFORMAT_ABGR8888,
    SDL_PIXELFORMAT_BGRA8888, SDL_PIXELFORMAT_XRGB2101010, SDL_PIXELFORMAT_XBGR2101010,
    SDL_PIXELFORMAT_ARGB2101010, SDL_PIXELFORMAT_ABGR2101010, SDL_PIXELFORMAT_RGB48,
    SDL_PIXELFORMAT_BGR48, SDL_PIXELFORMAT_RGBA64, SDL_PIXELFORMAT_ARGB64,
    SDL_PIXELFORMAT_BGRA64, SDL_PIXELFORMAT_ABGR64, SDL_PIXELFORMAT_RGB48_FLOAT,
    SDL_PIXELFORMAT_BGR48_FLOAT, SDL_PIXELFORMAT_RGBA64_FLOAT, SDL_PIXELFORMAT_ARGB64_FLOAT,
    SDL_PIXELFORMAT_BGRA64_FLOAT, SDL_PIXELFORMAT_ABGR64_FLOAT, SDL_PIXELFORMAT_RGB96_FLOAT,
    SDL_PIXELFORMAT_BGR96_FLOAT, SDL_PIXELFORMAT_RGBA128_FLOAT, SDL_PIXELFORMAT_ARGB128_FLOAT,
    SDL_PIXELFORMAT_BGRA128_FLOAT, SDL_PIXELFORMAT_ABGR128_FLOAT,
};

static const SDL_Colorspace spaces[] = {
    SDL_COLORSPACE_SRGB, SDL_COLORSPACE_SRGB_LINEAR, SDL_COLORSPACE_HDR10
};
static const char *const names[] = {"srgb", "linear", "hdr10"};

static RustV_View text(const char *name)
{
    const RustV_View v = { (const Uint8 *)name, strlen(name) };
    return v;
}

static Uint32 random_value(void)
{
    static Uint32 seed = 6572341;
    seed = 1664525u * seed + 1013904223u;
    return seed >> 8;
}

static void samples(Uint8 *data, size_t size, SDL_PixelFormat id, int space)
{
    if (SDL_PIXELTYPE(id) == SDL_PIXELTYPE_ARRAYF16) {
        for (size_t p = 0; p < size; p += 2) {
            const Uint16 n = random_value() % (space == 2 ? 0x3c01 : 0x4201);
            memcpy(data + p, &n, 2);
        }
    } else if (SDL_PIXELTYPE(id) == SDL_PIXELTYPE_ARRAYF32) {
        for (size_t p = 0; p < size; p += 4) {
            const float n = (float)(random_value() % (space == 2 ? 4097 : 8193)) / 4096.0f;
            memcpy(data + p, &n, 4);
        }
    } else {
        for (size_t p = 0; p < size; ++p) {
            data[p] = (Uint8)random_value();
        }
    }
}

static void invalid(void)
{
    const Uint8 source[] = {1, 2, 3, 4};
    Uint8 dest[4], scratch[64];
    const RustV_View data = {source, sizeof(source)}, rgb = text("rgba32"), space = text("srgb");
    const RustV_Buffer out = {dest, sizeof(dest)}, work = {scratch, sizeof(scratch)};
    const RustV_Buffer short_work = {scratch, 63};
    memset(dest, 90, sizeof(dest));
    CHECK(!rv_sdl_convert_pixels(data, out, UINT64_MAX, 4, rgb, space, rgb, space, work, true));
    CHECK(!rv_sdl_convert_pixels(data, out, 16384, 16384, rgb, space, rgb, space, work, true));
    CHECK(!rv_sdl_convert_pixels(data, out, 1, 0, rgb, space, rgb, space, work, true));
    CHECK(!rv_sdl_convert_pixels(data, out, 1, 1, rgb, space, rgb, space, short_work, true));
    CHECK(!rv_sdl_convert_pixels(data, out, 1, 1, rgb, space, text("unknown"), space, work, true));
    CHECK(!rv_sdl_convert_pixels(data, out, 1, 1, rgb, text("pq"), rgb, space, work, true));
    CHECK(!rv_sdl_convert_pixels(data, out, 1, 1, text("rgb24"), space, rgb, space, work, true));
    CHECK(!rv_sdl_convert_pixels(data, out, 1, 1, rgb, space, text("rgba64"), space, work, true));
    CHECK(memcmp(dest, "ZZZZ", 4) == 0);
    CHECK(rv_sdl_rgb_format(rgb) == SDL_PIXELFORMAT_RGBA32);
    CHECK(rv_sdl_rgb_format(text("bgra32")) == SDL_PIXELFORMAT_BGRA32);
    CHECK(rv_sdl_rgb_format(text("argb32")) == SDL_PIXELFORMAT_ARGB32);
    CHECK(rv_sdl_rgb_format(text("abgr32")) == SDL_PIXELFORMAT_ABGR32);
    CHECK(rv_sdl_convert_pixels(data, out, 1, 1, rgb, space, text("bgra32"), space, work, true));
    CHECK(dest[0] == 3 && dest[1] == 2 && dest[2] == 1 && dest[3] == 4);
}

int main(void)
{
    CHECK(SDL_GetVersion() == 3004014);
    invalid();
    const bool simd = SDL_HasSSE41() || SDL_HasAVX2() || SDL_HasNEON();
    char labels[SDL_arraysize(formats)][32];
    for (size_t s = 0; s < SDL_arraysize(formats); ++s) {
        const char *name = SDL_GetPixelFormatName(formats[s]);
        CHECK(strncmp(name, "SDL_PIXELFORMAT_", 16) == 0);
        CHECK(SDL_strlcpy(labels[s], name + 16, sizeof(labels[s])) < sizeof(labels[s]));
        SDL_strlwr(labels[s]);
        CHECK(rv_sdl_rgb_format(text(labels[s])) == formats[s]);
    }
    enum { MAX = 16 * 16 * 16, EDGE = 16 };
    Uint32 src[MAX / 4], dst[MAX / 4 + EDGE / 2], ref[MAX / 4 + EDGE / 2], cache[1088 / 4];
    int cases = 0, failures = 0;
    size_t bytes = 0;
    for (int large = 0; large < 2; ++large) {
        const int w = large ? 16 : 13, h = large ? 16 : 3;
        const RustV_Buffer work = {(Uint8 *)cache, large ? sizeof(cache) : 64};
        for (int i = 0; i < 3; ++i) {
            for (size_t s = 0; s < SDL_arraysize(formats); ++s) {
                const int stride = w * SDL_BYTESPERPIXEL(formats[s]);
                const RustV_View data = {(const Uint8 *)src, (size_t)(h * stride)};
                samples((Uint8 *)src, data.size, formats[s], i);
                for (int j = 0; j < 3; ++j) {
                    for (size_t d = 0; d < SDL_arraysize(formats); ++d) {
                        const int pitch = w * SDL_BYTESPERPIXEL(formats[d]);
                        Uint8 *expected = (Uint8 *)ref + EDGE;
                        const RustV_Buffer out = {(Uint8 *)dst + EDGE, (size_t)(h * pitch)};
                        const size_t span = out.size + 2 * EDGE;
                        memset(ref, 0x4d, span);
                        memset(dst, 0x4d, span);
                        CHECK(SDL_ConvertPixelsAndColorspace(w, h, formats[s], spaces[i], 0, src, stride,
                                                             formats[d], spaces[j], 0, expected, pitch));
                        CHECK(rv_sdl_convert_pixels(data, out, w, h, text(labels[s]), text(names[i]),
                                                    text(labels[d]), text(names[j]), work, simd));
                        if (memcmp(ref, dst, span) != 0) {
                            size_t p = 0;
                            while (((Uint8 *)ref)[p] == ((Uint8 *)dst)[p]) ++p;
                            if (failures < 10) {
                                fprintf(stderr, "%s %s -> %s %s at %d expected %02x got %02x\n",
                                        labels[s], names[i], labels[d], names[j], (int)p - EDGE,
                                        ((Uint8 *)ref)[p], ((Uint8 *)dst)[p]);
                            }
                            ++failures;
                        }
                        ++cases;
                        bytes += out.size;
                    }
                }
            }
        }
    }
    printf("%d RGB conversions, %zu bytes, %d mismatches (SIMD swizzle %d)\n", cases, bytes, failures, simd);
    SDL_Quit();
    return failures != 0;
}
