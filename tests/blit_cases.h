// Shared format list and deterministic input generator.
#include "SDL_internal.h"
#include "video/SDL_surface_c.h"
#include "video/SDL_blit_slow.h"
#include "SDL_hashtable.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%d: %s (%s)\n", __LINE__, #c, SDL_GetError()); exit(1); } } while (0)
#define F(name) SDL_PIXELFORMAT_##name
enum { INTEGER_FORMATS = 30 };
static const SDL_PixelFormat formats[] = {
    F(INDEX8), F(RGB332), F(XRGB4444), F(XBGR4444), F(XRGB1555), F(XBGR1555),
    F(ARGB4444), F(ABGR4444), F(RGBA4444), F(BGRA4444), F(ARGB1555), F(ABGR1555),
    F(RGBA5551), F(BGRA5551), F(RGB565), F(BGR565), F(RGB24), F(BGR24),
    F(XRGB8888), F(RGBX8888), F(XBGR8888), F(BGRX8888),
    F(ARGB8888), F(RGBA8888), F(ABGR8888), F(BGRA8888),
    F(XRGB2101010), F(XBGR2101010), F(ARGB2101010), F(ABGR2101010),
    F(RGB48), F(BGR48), F(RGBA64), F(ARGB64), F(BGRA64), F(ABGR64),
    F(RGB48_FLOAT), F(BGR48_FLOAT), F(RGBA64_FLOAT), F(ARGB64_FLOAT), F(BGRA64_FLOAT), F(ABGR64_FLOAT),
    F(RGB96_FLOAT), F(BGR96_FLOAT), F(RGBA128_FLOAT), F(ARGB128_FLOAT), F(BGRA128_FLOAT), F(ABGR128_FLOAT)
};
static const SDL_Colorspace spaces[] = { SDL_COLORSPACE_SRGB, SDL_COLORSPACE_SRGB_LINEAR,
                                         SDL_COLORSPACE_HDR10, SDL_COLORSPACE_UNKNOWN };

static Uint32 state = 103924;
static Uint32 next(void)
{
    state = state * 1664525u + 1013904223u;
    return state;
}

static unsigned pick(unsigned n)
{
    return (next() >> 8) % n;
}

typedef struct {
    Uint32 words[2048];
    SDL_Surface *surface;
    Uint8 *start;
    int pitch, length;
} Buffer;

static inline void prepare(Buffer *buf, int index, int reversed, int space, int large)
{
    const SDL_PixelFormat fmt = formats[index];
    int w = 1 + pick(11);
    int h = 1 + pick(8);
    if (large == 1) { w = 15; h = 17; }
    if (large == 2) { w = 16; h = 16; }
    if (large == 3) { w = 23; h = 18; }
    int pitch = (w * SDL_BYTESPERPIXEL(fmt) + 3 + pick(4) * 4) & ~3;
    Uint8 *data = (Uint8 *)buf->words;
    buf->length = (h + 2) * pitch;
    CHECK(buf->length <= (int)sizeof(buf->words));
    memset(data, 0x5a, buf->length);
    Uint8 *pixels = data + pitch;
    for (int y = 0; y < h; ++y) {
        Uint8 *row = pixels + y * pitch;
        int last = w * SDL_BYTESPERPIXEL(fmt);
        if (SDL_PIXELTYPE(fmt) == SDL_PIXELTYPE_ARRAYF32) {
            for (int i = 0; i < last; i += 4) {
                const float value = pick(space == 2 ? 1025 : 3073) / 1024.0f;
                memcpy(row + i, &value, 4);
            }
        } else if (SDL_PIXELTYPE(fmt) == SDL_PIXELTYPE_ARRAYF16) {
            for (int i = 0; i < last; i += 2) {
                const Uint16 value = pick(space == 2 ? 0x3c01 : 0x4201);
                memcpy(row + i, &value, 2);
            }
        } else {
            for (int i = 0; i < last; ++i) row[i] = (Uint8)pick(256);
        }
    }
    SDL_Surface *s = SDL_CreateSurfaceFrom(w, h, fmt, pixels, pitch);
    CHECK(s);
    if (fmt == F(INDEX8)) {
        SDL_Palette *pal = SDL_CreateSurfacePalette(s);
        CHECK(pal);
        for (int i = 0; i < 256; i++) {
            const Uint32 color = next();
            memcpy(&pal->colors[i], &color, 4);
        }
    }
    s->colorspace = spaces[space];
    buf->surface = s;
    buf->start = pixels + (reversed ? (h - 1) * pitch : 0);
    buf->pitch = reversed ? -pitch : pitch;
}
