// Private software-renderer entry points. Compile the same driver against
// stock SDL and RustV-SDL and keep all bytes, including guards and padding.
#include "SDL_internal.h"
#include "video/SDL_surface_c.h"
#include "render/software/SDL_drawline.h"
#include "render/software/SDL_drawpoint.h"
#include "render/software/SDL_blendline.h"
#include "render/software/SDL_blendpoint.h"
#include "render/software/SDL_blendfillrect.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%d: %s (%s)\n", __LINE__, #c, SDL_GetError()); exit(1); } } while (0)

static Uint32 seed = 0xeb13e9d5u;
static Uint32 next(void)
{
    seed = seed * 1664525u + 1013904223u;
    return seed;
}

static int pick(int n)
{
    return (int)((next() >> 8) % n);
}

static const SDL_PixelFormat formats[] = {
    SDL_PIXELFORMAT_INDEX4LSB, SDL_PIXELFORMAT_INDEX8, SDL_PIXELFORMAT_RGB332,
    SDL_PIXELFORMAT_XRGB4444, SDL_PIXELFORMAT_XBGR4444, SDL_PIXELFORMAT_XRGB1555, SDL_PIXELFORMAT_XBGR1555,
    SDL_PIXELFORMAT_ARGB4444, SDL_PIXELFORMAT_ABGR4444, SDL_PIXELFORMAT_RGBA4444, SDL_PIXELFORMAT_BGRA4444,
    SDL_PIXELFORMAT_ARGB1555, SDL_PIXELFORMAT_ABGR1555, SDL_PIXELFORMAT_RGBA5551, SDL_PIXELFORMAT_BGRA5551,
    SDL_PIXELFORMAT_RGB565, SDL_PIXELFORMAT_BGR565, SDL_PIXELFORMAT_RGB24, SDL_PIXELFORMAT_BGR24,
    SDL_PIXELFORMAT_XRGB8888, SDL_PIXELFORMAT_RGBX8888, SDL_PIXELFORMAT_XBGR8888, SDL_PIXELFORMAT_BGRX8888,
    SDL_PIXELFORMAT_ARGB8888, SDL_PIXELFORMAT_RGBA8888, SDL_PIXELFORMAT_ABGR8888, SDL_PIXELFORMAT_BGRA8888,
    SDL_PIXELFORMAT_RGBA64, SDL_PIXELFORMAT_RGBA128_FLOAT
};
static const SDL_BlendMode modes[] = {
    SDL_BLENDMODE_NONE, SDL_BLENDMODE_BLEND, SDL_BLENDMODE_ADD, SDL_BLENDMODE_BLEND_PREMULTIPLIED,
    SDL_BLENDMODE_ADD_PREMULTIPLIED, SDL_BLENDMODE_MUL, SDL_BLENDMODE_MOD, 0x4321
};

static void record(const void *data, size_t count)
{
    CHECK(fwrite(data, 1, count, stdout) == count);
}

static void draw(int id, int index, int op, int kind, int variant)
{
    const SDL_PixelFormat type = formats[index];
    const SDL_BlendMode mode = modes[kind];
    int w = 9 + pick(18);
    int h = 9 + pick(12);
    int row = type == SDL_PIXELFORMAT_INDEX4LSB ? (w + 1) / 2 : w * (int)SDL_BYTESPERPIXEL(type);
    int pitch = (row + 3 + pick(4) * 4) & ~3;
    int bytes = h * pitch + 64;
    Uint32 raw[4096];
    Uint8 *data = (Uint8 *)raw;
    CHECK(bytes <= (int)sizeof(raw));
    memset(data, 0x5a, 32);
    memset(data + bytes - 32, 0x8b, 32);
    for (int i = 32; i < bytes - 32; i++) data[i] = (Uint8)(next() >> 12);
    SDL_Surface *s = SDL_CreateSurfaceFrom(w, h, type, data + 32, pitch);
    CHECK(s);
    if (variant & 1) {
        const SDL_Rect clip = { pick(5), pick(5), w - 5, h - 5 };
        SDL_SetSurfaceClipRect(s, &clip);
    }
    if (variant == 47) {
        const SDL_Rect clip = { w, 1, 2, 2 };
        SDL_SetSurfaceClipRect(s, &clip);
    }
    SDL_Point p[12];
    SDL_Rect boxes[12];
    const int n = 2 + pick(11);
    for (int i = 0; i < n; i++) {
        p[i].x = pick(w * 2) - w / 2;
        p[i].y = pick(h * 2) - h / 2;
        boxes[i] = (SDL_Rect){ p[i].x, p[i].y, pick(w) - 2, pick(h) - 2 };
    }
    switch (variant % 12) {
    case 0: p[0] = p[1] = (SDL_Point){ 5, 5 }; break;
    case 1: p[1].x = p[0].x; break;
    case 2: p[1].y = p[0].y; break;
    case 3: p[0] = (SDL_Point){ 0, 0 }; p[1] = (SDL_Point){ 8, 4 }; break;
    case 4: p[0] = (SDL_Point){ 8, 4 }; p[1] = (SDL_Point){ 0, 0 }; break;
    case 5: p[0] = (SDL_Point){ 8, 0 }; p[1] = (SDL_Point){ 0, 8 }; break;
    case 6: p[0] = (SDL_Point){ 8, 8 }; p[1] = (SDL_Point){ 0, 0 }; break;
    case 7: p[0] = (SDL_Point){ -32, -32 }; p[1] = (SDL_Point){ -1, -1 }; break;
    case 8: p[0] = (SDL_Point){ -18, -18 }; p[1] = (SDL_Point){ 55, 55 }; break;
    case 9: p[0] = (SDL_Point){ w-1, h-1 }; p[1] = (SDL_Point){ w-1, 0 }; break;
    default: break;
    }
    if (variant % 5 == 1) p[n - 1] = p[0];
    if (variant % 5 == 2) p[n - 1] = p[n - 2];
    if (variant == 40) boxes[0].x = 0x7ffffffe;
    if (variant == 41) boxes[0] = (SDL_Rect){ -3, 1, w + 7, h };
    if (variant == 42) boxes[0] = (SDL_Rect){ 5, 5, 1, 1 };

    const Uint32 pixel = next();
    const Uint8 r = (Uint8)pick(256);
    const Uint8 g = (Uint8)pick(256);
    const Uint8 b = (Uint8)pick(256);
    const Uint8 alpha[] = { 0, 1, 127, 128, 254, 255, (Uint8)pick(256), (Uint8)pick(256) };
    const Uint8 a = alpha[variant % 8];
    SDL_ClearError();
    bool ok;
    switch (op) {
    case 0: ok = SDL_DrawPoint(s, p[0].x, p[0].y, pixel); break;
    case 1: ok = SDL_DrawPoints(s, p, n, pixel); break;
    case 2: ok = SDL_DrawLine(s, p[0].x, p[0].y, p[1].x, p[1].y, pixel); break;
    case 3: ok = SDL_DrawLines(s, p, n, pixel); break;
    case 4: ok = SDL_BlendPoint(s, p[0].x, p[0].y, mode, r, g, b, a); break;
    case 5: ok = SDL_BlendPoints(s, p, n, mode, r, g, b, a); break;
    case 6: ok = SDL_BlendLine(s, p[0].x, p[0].y, p[1].x, p[1].y, mode, r, g, b, a); break;
    case 7: ok = SDL_BlendLines(s, p, n, mode, r, g, b, a); break;
    case 8: ok = SDL_BlendFillRect(s, (variant % 9) ? boxes : NULL, mode, r, g, b, a); break;
    default: ok = SDL_BlendFillRects(s, boxes, n, mode, r, g, b, a); break;
    }
    const char *error = SDL_GetError();
    const int header[14] = { id, index, op, kind, n, w, h, pitch, s->clip_rect.x, s->clip_rect.y,
                             variant, ok, (int)strlen(error), bytes };
    for (int i = 0; i < 32; i++) CHECK(data[i] == 0x5a && data[bytes-32+i] == 0x8b);
    record(header, sizeof(header));
    record(error, strlen(error));
    record(data, bytes);
    SDL_DestroySurface(s);
}

static Uint32 channel(Uint32 front, Uint32 back, Uint32 a, bool premultiplied, bool add)
{
    const Uint32 source = premultiplied ? front : front * a / 255;
    const Uint32 dest = add ? back : back * (255 - a) / 255;
    return source + dest > 255 ? 255 : source + dest;
}

static Uint32 rgba(Uint32 r, Uint32 g, Uint32 b, Uint32 a)
{
    return (r << 24) | (g << 16) | (b << 8) | a;
}

// In each RGB channel, cover every (source, destination, opacity) triple
// in all four modes. Different permutations expose carry between lanes.
static void check_blends(void)
{
    const SDL_BlendMode blend[] = { SDL_BLENDMODE_BLEND, SDL_BLENDMODE_BLEND_PREMULTIPLIED,
                                    SDL_BLENDMODE_ADD, SDL_BLENDMODE_ADD_PREMULTIPLIED };
    Uint32 pixels[256], background[256];
    SDL_Surface *s = SDL_CreateSurfaceFrom(256, 1, SDL_PIXELFORMAT_RGBA8888, pixels, sizeof(pixels));
    CHECK(s);
    for (unsigned d = 0; d < 256; d++) {
        background[d] = rgba(d, 255 - d, d ^ 0xac, (d * 17) & 255);
    }
    for (unsigned mode = 0; mode < 4; mode++) {
        const bool premul = (mode & 1) != 0;
        const bool add = mode >= 2;
        for (unsigned a = 0; a < 256; a++) {
            for (unsigned src = 0; src < 256; src++) {
                const unsigned g = src ^ 0x45;
                const unsigned b = (src * 93) & 255;
                memcpy(pixels, background, sizeof(pixels));
                CHECK(SDL_BlendFillRect(s, NULL, blend[mode], src, g, b, a));
                for (unsigned d = 0; d < 256; d++) {
                    const unsigned alpha = background[d] & 255;
                    const Uint32 expected = rgba(channel(src, d, a, premul, add),
                        channel(g, 255 - d, a, premul, add), channel(b, d ^ 0xac, a, premul, add),
                        add ? alpha : a + alpha * (255 - a) / 255);
                    if (pixels[d] != expected) {
                        fprintf(stderr, "mode=%u src=%u dst=%u alpha=%u got %08x expected %08x\n",
                                mode, src, d, a, pixels[d], expected);
                        exit(1);
                    }
                }
            }
        }
    }
    SDL_DestroySurface(s);
}

int main(void)
{
    check_blends();
    int id = 0;
    for (int index = 0; index < (int)SDL_arraysize(formats); index++)
        for (int op = 0; op < 10; op++)
            for (int kind = 0; kind < (int)SDL_arraysize(modes); kind++)
                for (int variant = 0; variant < 48; variant++)
                    draw(id++, index, op, kind, variant);
    return 0;
}
