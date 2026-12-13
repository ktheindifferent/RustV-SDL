// Exercise the private SDL software renderer entry points with identical
// palette and RGBA data. Emit fixed-size metadata followed by every row.
#include "SDL_internal.h"
#include "video/SDL_surface_c.h"
#include "video/SDL_rotate.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef CHECK_RUSTV
#include "rustv_sdl.h"
#endif

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%u: %s (%s)\n", __LINE__, #c, SDL_GetError()); exit(1); } } while (0)

static Uint32 seed = 0x7b2d124a;
static Uint32 next(void)
{
    seed = seed * 1664525u + 1013904223u;
    return seed >> 7;
}

static void record(const void *data, size_t size)
{
    CHECK(fwrite(data, 1, size, stdout) == size);
}

#ifdef CHECK_RUSTV
static void check_storage(void)
{
    Uint8 src[25], dst[25];
    memset(src, 0xda, sizeof(src));
    memset(dst, 0x19, sizeof(dst));
    const rv_SdlPlane from = { 2, 2, 12 };
    const rv_SdlPoint2 pivot = { 1, 1 };
    const RustV_View input = { src + 1, 20 };
    RustV_Buffer output = { dst + 1, 19 };
    rv_SdlRotation rotation = rv_sdl_rotation(2, 2, -90.0, pivot);
    CHECK(rotation.p_quarter == 3 && rotation.p_sine == 1 && rotation.p_cosine == 0);
    CHECK(!rv_sdl_rotate(input, from, output, from, 4, rotation, pivot, false, false, false));
    output.size++;
    CHECK(!rv_sdl_rotate(input, from, output, from, 3, rotation, pivot, false, false, false));
    CHECK(!rv_sdl_rotate(input, from, output, from, 4, rv_sdl_rotation(2, 2, NAN, pivot), pivot, false, false, false));
    rotation.p_quarter = -1;
    rotation.p_sine = NAN;
    CHECK(!rv_sdl_rotate(input, from, output, from, 4, rotation, pivot, false, false, true));
    for (int i = 0; i < 25; i++) CHECK(dst[i] == 0x19);
    rotation = rv_sdl_rotation(2, 2, 450.0, pivot);
    CHECK(rv_sdl_rotate(input, from, output, from, 4, rotation, pivot, false, true, false));
    for (int i = 0; i < 25; i++) {
        const bool pixel = (i > 0 && i <= 8) || (i > 12 && i <= 20);
        CHECK(dst[i] == (pixel ? 0xda : 0x19));
    }
}
#endif

static void sample(int n)
{
    static const double angles[] = { 0, 90, -180, 270, 360, -450, 540, -630,
        0.000001, 89.99999, 90.00001, -179.9999, 15, 30, -45, 60, 120, 225, 337.5 };
    static const SDL_BlendMode modes[] = { SDL_BLENDMODE_NONE, SDL_BLENDMODE_BLEND, SDL_BLENDMODE_ADD,
                                         SDL_BLENDMODE_MUL, SDL_BLENDMODE_MOD };
    const int w = 1 + next() % 37;
    const int h = 1 + next() % 31;
    const int bytes = (n & 8) ? 1 : 4;
    const int pitch = (w + next() % 11) * bytes;
    const int length = pitch * (h - 1) + w * bytes;
    Uint8 image[48 * 31 * 4 + 32];
    Uint8 *data = image + 16;
    for (int i = -16; i < length+16; i++) {
        data[i] = (Uint8)next();
    }
    const Uint32 before = SDL_crc32(0, image, length+32);
    const SDL_PixelFormat format = (bytes == 1) ? SDL_PIXELFORMAT_INDEX8 :
                                    (n & 16) ? SDL_PIXELFORMAT_ARGB8888 : SDL_PIXELFORMAT_RGBA8888;
    SDL_Surface *src = SDL_CreateSurfaceFrom(w, h, format, data, pitch);
    CHECK(src);
    if (bytes == 1) {
        CHECK(SDL_CreateSurfacePalette(src));
    }
    if (bytes == 1 || (n & 32)) {
        CHECK(SDL_SetSurfaceColorKey(src, true, bytes == 1 ? n & 255 : 0x7d2953));
    }
    CHECK(SDL_SetSurfaceBlendMode(src, modes[(n / 8) % SDL_arraysize(modes)]));
    const int k = (n / 16) % 32;
    const double angle = k < (int)SDL_arraysize(angles) ? angles[k] : ((int)next() - 16777216) / 4096.0;
    SDL_FPoint center = { w * 0.5f, h * 0.5f };
    if (n & 64) {
        center.x = center.y = 0;
    }
    if (n & 128) {
        center.x = ((int)(next() % (w*64)) - w*16) / 32.0f;
        center.y = ((int)(next() % (h*64)) - h*16) / 32.0f;
    }
    double cosv, sinv;
    SDL_Rect bounds;
    SDLgfx_rotozoomSurfaceSizeTrig(w, h, angle, &center, &bounds, &cosv, &sinv);
    CHECK(bounds.w >= 0 && bounds.h >= 0 && bounds.w <= 55 && bounds.h <= 55);
    SDL_Surface *dst = SDLgfx_rotateSurface(src, angle, n & 1, n & 2, n & 4, &bounds, cosv, sinv, &center);
    CHECK(dst || !bounds.w || !bounds.h);
    SDL_BlendMode mode = 0;
    Uint32 key = 0;
    const bool keyed = dst && SDL_SurfaceHasColorKey(dst);
    if (keyed) CHECK(SDL_GetSurfaceColorKey(dst, &key));
    if (dst) CHECK(SDL_GetSurfaceBlendMode(dst, &mode));
    const Uint32 size = dst ? (Uint32)(dst->pitch * dst->h) : 0;
    const Uint32 head[] = { n, w, h, pitch, bounds.x, bounds.y, bounds.w, bounds.h,
                            mode, keyed, key, size };
    record(head, sizeof(head));
    const double values[] = { angle, center.x, center.y, cosv, sinv };
    record(values, sizeof(values));
    if (size) {
        record(dst->pixels, size);
        // SDL hides two guard rows by reducing h, leaving a taller clip.
        // A full-surface fill must still succeed on the visible rows.
        CHECK(SDL_FillSurfaceRect(dst, NULL, 0x81));
        if (bytes == 1) {
            CHECK(((Uint8 *)dst->pixels)[size - dst->pitch] == 0x81);
        } else {
            CHECK(((Uint32 *)dst->pixels)[(size - dst->pitch) / 4] == 0x81);
        }
    }
    SDL_DestroySurface(dst);
    SDL_DestroySurface(src);
    CHECK(before == SDL_crc32(0, image, length+32));
}

int main(void)
{
    CHECK(SDL_Init(0));
#ifdef CHECK_RUSTV
    check_storage();
#endif
    for (int i = 0; i < 32768; i++) sample(i);
    SDL_Quit();
    return 0;
}
