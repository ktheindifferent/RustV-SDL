// Exercise software rendering with private SDL entry points in both builds.
// Every record includes clipping, padding bytes and two guard strips.
#include "SDL_internal.h"
#include "video/SDL_surface_c.h"
#include "render/software/SDL_triangle.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%d: %s (%s)\n", __LINE__, #c, SDL_GetError()); exit(1); } } while (0)
static Uint32 seed = 0x49ea81d3;

static Uint32 next(void)
{
    seed = seed * 1664525u + 1013904223u;
    return seed >> 4;
}

static int pick(int n)
{
    return (int)(next() % n);
}

static const SDL_PixelFormat types[] = {
    SDL_PIXELFORMAT_INDEX8, SDL_PIXELFORMAT_RGB332, SDL_PIXELFORMAT_RGB565, SDL_PIXELFORMAT_BGR565,
    SDL_PIXELFORMAT_ABGR4444, SDL_PIXELFORMAT_ARGB1555, SDL_PIXELFORMAT_RGB24, SDL_PIXELFORMAT_BGR24,
    SDL_PIXELFORMAT_XRGB8888, SDL_PIXELFORMAT_BGRA8888, SDL_PIXELFORMAT_RGBA8888, SDL_PIXELFORMAT_ARGB8888,
    SDL_PIXELFORMAT_ABGR8888, SDL_PIXELFORMAT_ARGB2101010
};

static const SDL_BlendMode modes[] = {
    SDL_BLENDMODE_NONE, SDL_BLENDMODE_BLEND, SDL_BLENDMODE_ADD, SDL_BLENDMODE_MOD,
    SDL_BLENDMODE_MUL, SDL_BLENDMODE_BLEND_PREMULTIPLIED, SDL_BLENDMODE_ADD_PREMULTIPLIED
};

static void record(const void *data, size_t count)
{
    CHECK(fwrite(data, 1, count, stdout) == count);
}

static SDL_Surface *surface(int index, int w, int h)
{
    SDL_PixelFormat fmt = types[index];
    int pitch = ((w * SDL_BYTESPERPIXEL(fmt)) + 3 + pick(3) * 4) & ~3;
    Uint8 *data = malloc(h * pitch + 64);
    CHECK(data);
    memset(data, 0xBE, 32);
    memset(data + 32 + h * pitch, 0x57, 32);
    for (int i = 0; i < h * pitch; i++) data[32 + i] = (Uint8)next();
    SDL_Surface *s = SDL_CreateSurfaceFrom(w, h, fmt, data + 32, pitch);
    CHECK(s);
    if (fmt == SDL_PIXELFORMAT_INDEX8) {
        SDL_Palette *p = SDL_CreateSurfacePalette(s);
        SDL_Color table[256];
        CHECK(p);
        for (int i = 0; i < 256; i++) {
            const SDL_Color c = { (Uint8)next(), (Uint8)next(), (Uint8)next(), (Uint8)next() };
            table[i] = c;
        }
        CHECK(SDL_SetPaletteColors(p, table, 0, 256));
    }
    return s;
}

static void release(SDL_Surface *s)
{
    Uint8 *p = (Uint8 *)s->pixels - 32;
    SDL_DestroySurface(s);
    free(p);
}

static void draw(int id)
{
    const int kind = id % 6; // solid, gradient, copy, tinted, interpolated, key
    const bool texture = kind > 1;
    const bool direct = kind == 2;
    const int sf = pick(SDL_arraysize(types));
    // SDL software color conversion assumes a true-color texture target.
    const int df = direct ? sf : (texture ? 1 + pick(SDL_arraysize(types) - 1) : pick(SDL_arraysize(types)));
    const int w = 2 + pick(29), h = 2 + pick(25);
    const int tw = 1 + pick(18), th = 1 + pick(16);
    SDL_Surface *dst = surface(df, w, h);
    SDL_Surface *src = surface(sf, tw, th);
    const int mode = direct || (!texture && pick(2)) ? 0 : pick(SDL_arraysize(modes));
    CHECK(SDL_SetSurfaceBlendMode(src, modes[mode]));
    if (kind == 5) {
        const Uint32 key = SDL_MapSurfaceRGBA(src, 0x6e, 0x9f, 0xea, 0x41);
        SDL_Rect half = { 0, 0, (tw + 1) / 2, th };
        CHECK(SDL_FillSurfaceRect(src, &half, key));
        CHECK(SDL_SetSurfaceColorKey(src, true, key));
    }
    if (pick(3) == 0) {
        const SDL_Rect clip = { pick(w), pick(h), pick(w + 1), pick(h + 1) };
        SDL_SetSurfaceClipRect(dst, &clip);
    }
    SDL_Point d[3], s[3];
    SDL_Color c[3];
    const SDL_Color white = {255, 255, 255, 255};
    for (int j = 0; j < 3; j++) {
        d[j].x = pick(w * 2) - w / 2;
        d[j].y = pick(h * 2) - h / 2;
        trianglepoint_2_fixedpoint(&d[j]);
        s[j].x = pick(4 * tw) - 2 * tw;
        s[j].y = pick(4 * th) - 2 * th;
        c[j].r = (Uint8)next();
        c[j].g = (Uint8)next();
        c[j].b = (Uint8)next();
        c[j].a = (Uint8)next();
    }
    if (kind == 0 || kind == 3) c[1] = c[2] = c[0];
    if (direct) c[0] = c[1] = c[2] = white;
    if (id % 41 == 0) d[2] = d[0];
    if (id % 13 == 0) {
        d[0].x = d[0].y = d[1].y = d[2].x = 0;
        d[1].x = 2 * w;
        d[2].y = 2 * h;
    }
    if (texture && id % 107 == 0) {
        d[0].x = d[0].y = d[1].y = d[2].x = 0;
        d[1].x = d[2].y = 65536;
        s[2].x = s[2].y = (id % 2) ? 0 : 3;
    }
    const SDL_TextureAddressMode u = pick(2) ? SDL_TEXTURE_ADDRESS_CLAMP : SDL_TEXTURE_ADDRESS_WRAP;
    const SDL_TextureAddressMode v = pick(2) ? SDL_TEXTURE_ADDRESS_CLAMP : SDL_TEXTURE_ADDRESS_WRAP;
    SDL_ClearError();
    bool ok;
    if (texture) {
        ok = SDL_SW_BlitTriangle(src, &s[0], &s[1], &s[2], dst, &d[0], &d[1], &d[2],
                                 c[0], c[1], c[2], u, v);
    } else {
        ok = SDL_SW_FillTriangle(dst, &d[0], &d[1], &d[2], modes[mode], c[0], c[1], c[2]);
    }
    const char *error = SDL_GetError();
    const int bytes = dst->pitch * h + 64;
    const int header[] = { id, kind, sf, df, mode, w, h, tw, th, u, v, ok, (int)strlen(error), bytes };
    record(header, sizeof(header));
    record(error, strlen(error));
    record((const Uint8 *)dst->pixels - 32, bytes);
    release(src);
    release(dst);
}

int main(void)
{
    for (int i = 0; i < 49152; i++) draw(i);
    return 0;
}
