// Exercise the internal texture ABI and the public software renderer.
// Build with -DREFERENCE only for the aligned cases supported upstream.
#include "SDL_internal.h"
#include "render/SDL_yuv_sw_c.h"
#include "video/SDL_surface_c.h"
#ifndef REFERENCE
#include "rustv_sdl.h"
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define REQUIRE(x) do { if (!(x)) { fprintf(stderr, "texture:%d %s. %s\n", __LINE__, #x, SDL_GetError()); exit(1); } } while (0)
static const SDL_PixelFormat formats[] = {
    SDL_PIXELFORMAT_IYUV, SDL_PIXELFORMAT_YV12, SDL_PIXELFORMAT_NV12, SDL_PIXELFORMAT_NV21,
    SDL_PIXELFORMAT_YUY2, SDL_PIXELFORMAT_UYVY, SDL_PIXELFORMAT_YVYU, SDL_PIXELFORMAT_P010
};

enum { LIMIT = 4096 };
typedef struct {
    Uint8 *ptr;
    int step, space;
} Channel;
typedef struct {
    Channel y, u, v;
    int size, pitch;
} Pixels;

static int half(int x) { return (x + 1) / 2; }
static int depth(int f) { return f == 7 ? 2 : 1; }
static bool packed(int f) { return f >= 4 && f <= 6; }
static int minimum(int f, int w) { return packed(f) ? 4 * half(w) : w * depth(f); }

static Pixels channels(Uint8 *data, int f, int h, int pitch)
{
    if (packed(f)) {
        const int y = (f == 5);
        return (Pixels){ {data + y, pitch, 2}, {data + (f == 6 ? 3 : 1 - y), pitch, 4},
            {data + (f == 6 ? 1 : 3 - y), pitch, 4}, pitch * h, pitch };
    }
    const int stride = f < 2 ? half(pitch) : f == 7 ? 4 * half(pitch / 2) : 2 * half(pitch);
    Uint8 *base = data + pitch * h;
    const int offset = f < 2 ? stride * half(h) : depth(f);
    const int skip = f < 2 ? 1 : 2 * depth(f);
    const bool reversed = f == 1 || f == 3;
    return (Pixels){ {data, pitch, depth(f)}, {base + (reversed ? offset : 0), stride, skip},
        {base + (reversed ? 0 : offset), stride, skip},
        pitch * h + stride * half(h) * (f < 2 ? 2 : 1), pitch };
}

static Uint8 *sample(Channel plane, int x, int y)
{
    return plane.ptr + y * plane.step + x * plane.space;
}

// Independent oracle in logical samples. Padded luma at the end of a
// packed row only belongs to a complete pair uploaded at the right edge.
static void install(Pixels dst, Pixels src, int f, int width, SDL_Rect r)
{
    const int bytes = depth(f);
    const int spare = packed(f) && r.x + r.w == width && r.w % 2 && !(r.x % 2);
    for (int y = 0; y < r.h; ++y)
        for (int x = 0; x < r.w + spare; ++x)
            memcpy(sample(dst.y, x + r.x, y + r.y), sample(src.y, x, y), bytes);
    const int sy = packed(f) ? 1 : 2;
    for (int y = r.y / sy; y <= (r.y + r.h - 1) / sy; ++y) {
        int b = y - r.y / sy;
        if (b * sy >= r.h) --b;
        for (int x = r.x / 2; x <= (r.x + r.w - 1) / 2; ++x) {
            int a = x - r.x / 2;
            if (a * 2 >= r.w) --a;
            memcpy(sample(dst.u, x, y), sample(src.u, a, b), bytes);
            memcpy(sample(dst.v, x, y), sample(src.v, a, b), bytes);
        }
    }
}

static void flip(Channel *c, int height)
{
    c->ptr += (height - 1) * c->step;
    c->step = -c->step;
}

static int sdk, matched, padded, extended, split, reversed, locks, crops, presented;
static unsigned seed = 73451;
static unsigned random_number(void)
{
    seed = 1664525u * seed + 1013904223u;
    return seed >> 8;
}

static void one(SDL_SW_YUVTexture *tex, int f, SDL_Rect r, int gap, int pieces, int flip_mask,
                int common)
{
    Uint8 patch[LIMIT], before[LIMIT], expected[LIMIT], saved[LIMIT];
    for (int i = 0; i < LIMIT; ++i) {
        patch[i] = (Uint8)random_number();
        before[i] = (Uint8)random_number();
    }
    memcpy(saved, patch, LIMIT);
    memcpy(expected, before, LIMIT);
    const int step = (f == 7 && gap ? 4 * half(r.w) : minimum(f, r.w)) + gap;
    Pixels src = channels(patch, f, r.h, step);
    Pixels dst = channels(expected, f, tex->h, minimum(f, tex->w));
    REQUIRE(src.size <= LIMIT && dst.size <= LIMIT);
    void *pixels;
    int pitch;
    REQUIRE(SDL_SW_QueryYUVTexturePixels(tex, &pixels, &pitch));
    REQUIRE(pixels == tex->pixels && pitch == dst.pitch);
    memcpy(pixels, before, dst.size);

    if (pieces && f < 2) {
        src.u = (Channel){patch + 1024, half(r.w) + 5, 1};
        src.v = (Channel){patch + 2048, half(r.w) + 11, 1};
    } else if (pieces) {
        src.u.step = src.v.step = half(r.w) * 2 * depth(f) + 7;
        src.u.ptr = patch + 1024 + (f == 3);
        src.v.ptr = patch + 1024 + (f == 3 ? 0 : depth(f));
    }
    if (flip_mask & 1) {
        flip(&src.y, r.h);
        if (packed(f)) { flip(&src.u, r.h); flip(&src.v, r.h); }
    }
    if (flip_mask & 2) flip(&src.u, half(r.h));
    if (flip_mask & 4) flip(&src.v, half(r.h));
    install(dst, src, f, tex->w, r);
    if (!pieces) {
        REQUIRE(SDL_SW_UpdateYUVTexture(tex, &r, src.y.ptr - (f == 5), src.y.step));
    } else if (f < 2) {
        REQUIRE(SDL_SW_UpdateYUVTexturePlanar(tex, &r, src.y.ptr, src.y.step, src.u.ptr, src.u.step,
                                              src.v.ptr, src.v.step));
    } else {
        Channel uv = f == 3 ? src.v : src.u;
        REQUIRE(SDL_SW_UpdateNVTexturePlanar(tex, &r, src.y.ptr, src.y.step, uv.ptr, uv.step));
    }
    REQUIRE(!memcmp(patch, saved, LIMIT));
    const bool correct = !memcmp(pixels, expected, dst.size);
#ifdef REFERENCE
    if (!correct && !pieces && gap && f < 4 && r.w == tex->w && r.h == tex->h) {
        ++padded;
        return;
    }
#endif
    if (!correct) {
        int pos = 0;
        while (tex->pixels[pos] == expected[pos]) ++pos;
        fprintf(stderr, "f%d %dx%d (%d,%d %dx%d) gap %d pieces %d flip %d byte %d: %d vs %d\n",
                f, tex->w, tex->h, r.x, r.y, r.w, r.h, gap, pieces, flip_mask,
                pos, tex->pixels[pos], expected[pos]);
        exit(1);
    }
#ifndef REFERENCE
    if (!pieces && !flip_mask) {
        static const char *names[] = {"iyuv", "yv12", "nv12", "nv21", "yuy2", "uyvy", "yvyu", "p010"};
        const RustV_View name = {(const Uint8 *)names[f], strlen(names[f])};
        const rv_SdlRect area = {r.x, r.y, r.w, r.h};
        REQUIRE(rv_sdl_row_bytes(name, tex->w) == (Uint64)dst.pitch);
        const RustV_Buffer output = {before, dst.size};
        const RustV_View data = {saved, src.size};
        REQUIRE(rv_sdl_frame_update(output, tex->w, tex->h, name, area, data, gap ? step : 0));
        REQUIRE(!memcmp(expected, before, dst.size));
        ++sdk;
    }
#endif
    if (common == 1) {
        REQUIRE(fwrite(pixels, 1, dst.size, stdout) == (size_t)dst.size);
        ++matched;
    } else if (common == 2) ++padded;
    else ++extended;
    if (pieces) ++split;
    if (flip_mask) ++reversed;
}

static void shared_cases(void)
{
    for (int f = 0; f < 7; ++f) {
        for (int w = 1; w <= 17; ++w) {
            for (int h = 1; h <= 11; ++h) {
                SDL_SW_YUVTexture *tex = SDL_SW_CreateYUVTexture(formats[f], SDL_COLORSPACE_YUV_DEFAULT, w, h);
                REQUIRE(tex);
                SDL_Rect full = {0, 0, w, h};
                one(tex, f, full, 0, 0, 0, true);
                one(tex, f, full, 8, 0, 0, f >= 4 ? 1 : 2);
                if (!packed(f)) one(tex, f, full, 3, 1, 0, true);
                if (w >= 4 && h >= 4) {
                    SDL_Rect sub = {2, 2, 2, 2};
                    one(tex, f, sub, 3, 0, 0, true);
                    if (!packed(f)) one(tex, f, sub, 3, 1, 0, true);
                }
                SDL_SW_DestroyYUVTexture(tex);
            }
        }
    }
}

#ifndef REFERENCE
static void check_boxes(void)
{
    Uint8 input[128], output[128], before[128];
    memset(output, 0xa7, sizeof(output));
    memcpy(before, output, sizeof(output));
    memset(input, 0x3c, sizeof(input));
    const rv_SdlPlane p = {8, 5, 8};
    const rv_SdlRect rect = {3, 1, 4, 4};
    const rv_SdlUpload parts = rv_sdl_texture_plan(formats[0], p, rect, 1, 5, 3, -9);
    REQUIRE(parts.p_y.p_length == 19 && parts.p_u.p_length == 5 && parts.p_v.p_length == 11);
    REQUIRE(parts.p_v.p_offset == 9 && parts.p_v.p_rows.p_bottom_up);
    for (int short_plane = 0; short_plane < 4; ++short_plane) {
        const RustV_Buffer dst = {output, 64 - (short_plane == 0)};
        const RustV_View y = {input, 19 - (short_plane == 1)};
        const RustV_View u = {input + 20, 5 - (short_plane == 2)};
        const RustV_View v = {input + 30, 11 - (short_plane == 3)};
        REQUIRE(!rv_sdl_texture_write(formats[0], dst, p, rect, 1, y, 5, u, 3, v, -9));
        REQUIRE(!memcmp(before, output, sizeof(output)));
    }
    const rv_SdlRect bad[] = {{-1,1,2,2}, {2,-1,1,1}, {0,0,0,0}, {0,0,2,6},
        {0,0,9,4}, {8,1,1,2}, {1,1,INT64_MAX,2}, {2,INT64_MAX,2,2}};
    for (int f = 0; f < 8; ++f) {
        const rv_SdlPlane size = {8, 5, 0};
        for (size_t i = 0; i < SDL_arraysize(bad); ++i) {
            REQUIRE(!rv_sdl_texture_plan(formats[f], size, bad[i], 0, 16, 0, 0).p_y.p_length);
            REQUIRE(!rv_sdl_texture_route(size, bad[i], 1, 1));
        }
        REQUIRE(!rv_sdl_texture_plan(formats[f], size, rect, 0, INT64_MIN, 0, 0).p_y.p_length);
        REQUIRE(!rv_sdl_texture_plan(formats[f], size, rect, 0, INT64_MAX, 0, 0).p_y.p_length);
        REQUIRE(!rv_sdl_texture_plan(formats[f], size, rect, 0, 1, 0, 0).p_y.p_length);
        REQUIRE(!rv_sdl_texture_plan(formats[f], size, rect, 3, 16, 16, 16).p_y.p_length);
        SDL_SW_YUVTexture *tex = SDL_SW_CreateYUVTexture(formats[f], SDL_COLORSPACE_YUV_DEFAULT, 8, 5);
        REQUIRE(tex);
        SDL_Rect area = {3, 1, 4, 4};
        const int n = channels(tex->pixels, f, 5, minimum(f, 8)).size;
        memset(tex->pixels, 0xa7, n);
        REQUIRE(!SDL_SW_UpdateYUVTexture(tex, &area, input, 1));
        REQUIRE(!SDL_SW_UpdateYUVTexturePlanar(tex, &area, input, 8, input, 8, input, 1));
        REQUIRE(!SDL_SW_UpdateNVTexturePlanar(tex, &area, input, 8, input, 1));
        if (f < 4) REQUIRE(!SDL_SW_UpdateYUVTexture(tex, &area, tex->pixels + n - 19, 5));
        REQUIRE(!memcmp(tex->pixels, before, n));
        SDL_SW_DestroyYUVTexture(tex);
    }
}
#endif

#ifndef REFERENCE

static void present(int f, int w, int h)
{
    const SDL_PixelFormat output = SDL_PIXELFORMAT_ARGB8888;
    const SDL_Colorspace space = f == 7 ? SDL_COLORSPACE_BT2020_FULL : SDL_COLORSPACE_BT709_LIMITED;
    SDL_Surface *surface = SDL_CreateSurface(w, h, output);
    REQUIRE(surface);
    SDL_Renderer *renderer = SDL_CreateSoftwareRenderer(surface);
    REQUIRE(renderer);
    SDL_PropertiesID props = SDL_CreateProperties();
    REQUIRE(props);
    REQUIRE(SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER, formats[f]));
    REQUIRE(SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER, w));
    REQUIRE(SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER, h));
    REQUIRE(SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_COLORSPACE_NUMBER, space));

    Uint8 src[LIMIT], tight[LIMIT], expected[LIMIT];
    for (int i = 0; i < LIMIT; ++i) src[i] = (Uint8)random_number();
    int pitch = minimum(f, w);
    int stride = (f == 7 ? 4 * half(w) : pitch) + 8;
    SDL_Rect all = {0, 0, w, h};
    Pixels input = channels(src, f, h, stride);
    Pixels packed_rows = channels(tight, f, h, pitch);
    install(packed_rows, input, f, w, all);
    REQUIRE(SDL_ConvertPixelsAndColorspace(w, h, formats[f], space, 0, tight, pitch,
                                           output, SDL_COLORSPACE_SRGB, 0, expected, w * 4));
    for (int streaming = 0; streaming <= 1; ++streaming) {
        REQUIRE(SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_ACCESS_NUMBER,
            streaming ? SDL_TEXTUREACCESS_STREAMING : SDL_TEXTUREACCESS_STATIC));
        SDL_Texture *texture = SDL_CreateTextureWithProperties(renderer, props);
        REQUIRE(texture);
        REQUIRE(SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE));
        for (int pass = 0; pass <= streaming + 1; ++pass) {
            if (!pass) {
                REQUIRE(SDL_UpdateTexture(texture, NULL, src, stride));
            } else if (pass == 2) {
                void *pixels;
                int locked_pitch;
                REQUIRE(SDL_LockTexture(texture, NULL, &pixels, &locked_pitch));
                REQUIRE(locked_pitch == pitch);
                memcpy(pixels, tight, packed_rows.size);
                SDL_UnlockTexture(texture);
            } else if (f < 2) {
                REQUIRE(SDL_UpdateYUVTexture(texture, NULL, src, stride, input.u.ptr, input.u.step,
                                             input.v.ptr, input.v.step));
            } else if (!packed(f)) {
                REQUIRE(SDL_UpdateNVTexture(texture, NULL, src, stride, src + h * stride, input.u.step));
            } else continue;
            REQUIRE(SDL_RenderClear(renderer));
            REQUIRE(SDL_RenderTexture(renderer, texture, NULL, NULL));
            REQUIRE(SDL_RenderPresent(renderer));
            for (int y = 0; y < h; ++y) {
                Uint8 *row = (Uint8 *)surface->pixels + y * surface->pitch;
                for (int x = 0; x < w; ++x) {
                    Uint32 actual, wanted;
                    memcpy(&actual, row + 4 * x, 4);
                    memcpy(&wanted, expected + 4 * (y * w + x), 4);
                    if ((actual ^ wanted) & 0xffffff) {
                        fprintf(stderr, "f%d %dx%d stream%d pass%d (%d,%d) %08x vs %08x\n",
                                f, w, h, streaming, pass, x, y, actual, wanted);
                        exit(1);
                    }
                }
            }
            ++presented;
        }
        SDL_DestroyTexture(texture);
    }
    SDL_DestroyProperties(props);
    SDL_DestroyRenderer(renderer);
    SDL_DestroySurface(surface);
}


static void boxes_and_alias(int f)
{
    const int w = 14, h = 10;
    const SDL_Colorspace space = f == 7 ? SDL_COLORSPACE_BT2020_FULL : SDL_COLORSPACE_BT601_FULL;
    SDL_SW_YUVTexture *tex = SDL_SW_CreateYUVTexture(formats[f], space, w, h);
    REQUIRE(tex);
    Uint8 source[LIMIT], independent[LIMIT], out[LIMIT], want[LIMIT];
    int pitch = minimum(f, w);
    int n = channels(source, f, h, pitch).size;
    for (int i = 0; i < n; ++i) source[i] = (Uint8)random_number();
    // Each of the three incoming planes can overlap the outgoing luma.
    // A snapshot of a later plane must be made before writing an earlier one.
    SDL_Rect r = {1, 1, 11, 7};
    for (int k = 0; k < 16; ++k) {
        memcpy(tex->pixels, source, n);
        memcpy(independent, source, n);
        install(channels(independent, f, h, pitch),
                channels(source + k, f, r.h, minimum(f, r.w)), f, w, r);
        REQUIRE(SDL_SW_UpdateYUVTexture(tex, &r, tex->pixels + k, minimum(f, r.w)));
        REQUIRE(!memcmp(independent, tex->pixels, n));
    }

    const SDL_PixelFormat outputs[] = {SDL_PIXELFORMAT_RGB565, SDL_PIXELFORMAT_RGBA32,
        SDL_PIXELFORMAT_RGB24, SDL_PIXELFORMAT_ARGB8888};
    for (size_t i = 0; i < SDL_arraysize(outputs); ++i) {
        const SDL_PixelFormat format = outputs[i];
        SDL_Surface *converted = SDL_CreateSurface(w, h, format);
        REQUIRE(converted);
        REQUIRE(SDL_ConvertPixelsAndColorspace(w, h, formats[f], space, 0, independent, pitch,
            format, SDL_COLORSPACE_SRGB, 0, converted->pixels, converted->pitch));
        for (int k = 0; k < 5; ++k) {
            int dx = 4 + 3 * k, dy = 7 + k;
            const int dp = SDL_BYTESPERPIXEL(format) * dx + 3;
            memset(out, 0xd3, LIMIT);
            memset(want, 0xd3, LIMIT);
            SDL_Surface *display = SDL_CreateSurfaceFrom(dx, dy, format, want + 4, dp);
            REQUIRE(display);
            REQUIRE(SDL_StretchSurface(converted, &r, display, NULL, SDL_SCALEMODE_NEAREST));
            REQUIRE(SDL_SW_CopyYUVToRGB(tex, &r, format, dx, dy, out + 4, dp));
            REQUIRE(!memcmp(out, want, LIMIT));
            SDL_DestroySurface(display);
            ++crops;
        }
        SDL_DestroySurface(converted);
    }
    SDL_SW_DestroyYUVTexture(tex);
}

static void extended_cases(void)
{
    check_boxes();
    for (int f = 0; f < 8; ++f) {
        boxes_and_alias(f);
        present(f, 1, 1);
        present(f, 6, 4);
        present(f, 9, 7);
        present(f, 17, 11);
        for (int w = 1; w <= 17; ++w) {
            for (int h = 1; h <= 11; ++h) {
                SDL_SW_YUVTexture *tex = SDL_SW_CreateYUVTexture(formats[f], SDL_COLORSPACE_YUV_DEFAULT, w, h);
                REQUIRE(tex);
                void *locked = NULL;
                int pitch = -1;
                SDL_Rect all = {0, 0, w, h}, part = {0, 0, w - 1, h};
                REQUIRE(!SDL_SW_LockYUVTexture(tex, &part, &locked, &pitch));
                REQUIRE(!locked && pitch == -1);
                REQUIRE(SDL_SW_LockYUVTexture(tex, &all, &locked, &pitch));
                REQUIRE(locked == tex->pixels && pitch == minimum(f, w));
                for (int i = 0; i < channels(locked, f, h, pitch).size; ++i) REQUIRE(!tex->pixels[i]);
                SDL_SW_UnlockYUVTexture(tex);
                ++locks;
                if (f == 7) one(tex, f, all, 8, 0, 0, false);
                for (int n = 0; n < 12; ++n) {
                    int x = random_number() % w, y = random_number() % h;
                    SDL_Rect sub = {x, y, (int)(random_number() % (w - x)) + 1,
                                   (int)(random_number() % (h - y)) + 1};
                    int parts = !packed(f) && (n & 1);
                    int backwards = parts ? (f < 2 ? n % 8 : n % 4 == 1 ? 1 : 6) : packed(f) && (n & 1);
                    one(tex, f, sub, f == 7 ? n % 3 * 4 : n % 6, parts, backwards, false);
                }
                SDL_SW_DestroyYUVTexture(tex);
            }
        }
    }
}
#endif

int main(void)
{
    shared_cases();
    REQUIRE(matched == 3850 && padded == 748);
#ifndef REFERENCE
    extended_cases();
    REQUIRE(extended == 18139 && locks == 1496 && crops == 160 && presented == 136);
#endif
    fprintf(stderr, "%d shared uploads, %d padded planar uploads, %d extended, %d split, %d inverted, "
        "%d locks, %d crops, %d presentations, %d SDK patches\n",
        matched, padded, extended, split, reversed, locks, crops, presented, sdk);
    return 0;
}
