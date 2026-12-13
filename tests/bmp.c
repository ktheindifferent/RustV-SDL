// Validate stream ownership, decoded pixels and saved files independently
// of the source layout. Only run well-formed linear files against SDL.
#include "SDL_internal.h"
#include "video/SDL_surface_c.h"
#ifndef REFERENCE
#include "rustv_sdl.h"
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned serial;
#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "bmp case %u, line %d, %s. %s\n", serial, __LINE__, #expr, SDL_GetError()); exit(1); } } while (0)

static void compare_pixels(SDL_Surface *image, Uint32 w, Uint32 h, const Uint8 *expected)
{
    CHECK(image && image->w == (int)w && image->h == (int)h);
    const Uint32 bits = SDL_BITSPERPIXEL(image->format);
    for (Uint32 y = 0; y < h; ++y) {
        for (Uint32 x = 0; x < w; ++x) {
            Uint8 color[4];
            if (bits < 8) {
                const Uint8 *row = (const Uint8 *)image->pixels + y * image->pitch;
                const int i = (row[x * bits / 8] >> (8 - bits - x * bits % 8)) & ((1u << bits) - 1);
                CHECK(image->palette && i < image->palette->ncolors);
                memcpy(color, &image->palette->colors[i], 4);
            } else {
                CHECK(SDL_ReadSurfacePixel(image, x, y, color, color + 1, color + 2, color + 3));
            }
            if (memcmp(expected, color, 4)) {
                fprintf(stderr, "at (%u,%u), %s got %u,%u,%u,%u expected %u,%u,%u,%u\n", x, y,
                        SDL_GetPixelFormatName(image->format), color[0], color[1], color[2], color[3],
                        expected[0], expected[1], expected[2], expected[3]);
                CHECK(false);
            }
            expected += 4;
        }
    }
}

#ifndef REFERENCE
static void codec(const Uint8 *input, size_t n, Uint32 w, Uint32 h, const Uint8 *expected)
{
    const RustV_View file = { input, n };
    rv_SdlBmp info = rv_sdl_bmp_open(file);
    const size_t count = w ? 4 * w * h : 4096;
    const size_t scratch = w ? rv_sdl_bmp_workspace(info) : 4096;
    Uint8 dst[16384], work[16384], saved[16384];
    CHECK(count + 140 < sizeof(dst) && scratch + 2 < sizeof(work));
    memset(dst, 0xa9, sizeof(dst));
    memset(work, 0x44, sizeof(work));
    const RustV_Buffer rgba = { dst + 1, count }, memory = { work + 1, scratch };
    const Uint64 code = rv_sdl_bmp_decode(file, rgba, memory);
    CHECK(dst[0] == 0xa9 && dst[count + 1] == 0xa9 && work[0] == 0x44 && work[scratch + 1] == 0x44);
    if (!w) {
        CHECK(code);
        return;
    }
    CHECK(!info.p_error && info.p_width == w && info.p_height == h && !code);
    CHECK(!memcmp(dst + 1, expected, count));
    RustV_Buffer short_pixels = { dst + 1, count - 1 }, short_work = { work + 1, scratch - 1 };
    CHECK(rv_sdl_bmp_decode(file, short_pixels, memory) && rv_sdl_bmp_decode(file, rgba, short_work));
    const RustV_View src = { expected, count };
    RustV_Buffer out = { saved + 1, 137 + count };
    memset(saved, 0x6b, sizeof(saved));
    CHECK(!rv_sdl_bmp_encode(w, h, src, out) && saved[1] == 0x6b);
    ++out.size;
    CHECK(rv_sdl_bmp_encode(w, h, src, out));
    CHECK(saved[0] == 0x6b && saved[1 + out.size] == 0x6b);
    SDL_Surface *decoded = SDL_LoadBMP_IO(SDL_IOFromConstMem(out.data, out.size), true);
    compare_pixels(decoded, w, h, expected);
    SDL_DestroySurface(decoded);
}
#endif

static void fixtures(void)
{
    FILE *f = fopen(FIXTURES, "rb");
    CHECK(f);
    Uint32 record[4];
    while (fread(record, sizeof(record), 1, f) == 1) {
        ++serial;
        const Uint32 w = record[0], h = record[1], length = record[2], both = record[3];
        const size_t count = 4 * w * h;
        Uint8 input[16384], expected[16384], output[16384];
        CHECK(length + 8 < sizeof(input) && count < sizeof(expected));
        memset(input, 0xf2, 8);
        CHECK(fread(input + 8, 1, length, f) == length && fread(expected, 1, count, f) == count);
#ifdef REFERENCE
        if (!both) continue;
#else
        codec(input + 8, length, w, h, expected);
#endif
        SDL_IOStream *io = SDL_IOFromConstMem(input, 8 + length);
        CHECK(io && SDL_SeekIO(io, 8, SDL_IO_SEEK_SET) == 8);
        CHECK(SDL_IsBMP(io) == (length >= 2 && input[8] == 'B' && input[9] == 'M'));
        CHECK(SDL_TellIO(io) == 8);
        SDL_ClearError();
        SDL_Surface *image = SDL_LoadBMP_IO(io, false);
        if (!w) {
            CHECK(!image && *SDL_GetError() && SDL_TellIO(io) == 8 && SDL_CloseIO(io));
            continue;
        }
        compare_pixels(image, w, h, expected);
        CHECK(SDL_TellIO(io) == length + 8 && SDL_CloseIO(io));
        const bool stock = both && SDL_BITSPERPIXEL(image->format) >= 8;
#ifdef REFERENCE
        if (!stock) {
            SDL_DestroySurface(image);
            continue;
        }
#endif
        for (int legacy = 0; legacy <= 1; ++legacy) {
            CHECK(SDL_SetHint(SDL_HINT_BMP_SAVE_LEGACY_FORMAT, legacy ? "1" : "0"));
            memset(output, 0x93, sizeof(output));
            io = SDL_IOFromMem(output, sizeof(output));
            CHECK(io && SDL_SeekIO(io, 11, SDL_IO_SEEK_SET) == 11);
            CHECK(SDL_SaveBMP_IO(image, io, false) && image->locked == 0);
            const Sint64 end = SDL_TellIO(io);
            CHECK(end > 11 && end < (Sint64)sizeof(output));
            CHECK(output[10] == 0x93 && output[end] == 0x93 && SDL_CloseIO(io));
            if (stock) CHECK(fwrite(output + 11, 1, (size_t)end - 11, stdout) == (size_t)end - 11);
            if (!legacy) {
                SDL_Surface *again = SDL_LoadBMP_IO(SDL_IOFromConstMem(output + 11, end - 11), true);
                // SDL assigns HDR10 to 10-bit surfaces. Saving to BGR(A)
                // goes through its tone mapper. Check both saved bytes
                // against stock SDL and decoded output against that transform.
                if (SDL_ISPIXELFORMAT_10BIT(image->format)) {
                    const bool alpha = SDL_ISPIXELFORMAT_ALPHA(image->format);
                    SDL_Surface *sdr = SDL_ConvertSurface(image, alpha ? SDL_PIXELFORMAT_BGRA32 : SDL_PIXELFORMAT_BGR24);
                    CHECK(sdr && again && again->w == sdr->w && again->h == sdr->h);
                    for (Uint32 y = 0; y < h; ++y) {
                        CHECK(!memcmp((Uint8 *)sdr->pixels + sdr->pitch * y,
                                      (Uint8 *)again->pixels + again->pitch * y, w * (alpha ? 4 : 3)));
                    }
                    SDL_DestroySurface(sdr);
                } else {
                    compare_pixels(again, w, h, expected);
                }
                SDL_DestroySurface(again);
            }
        }
        SDL_DestroySurface(image);
    }
    CHECK(feof(f) && fclose(f) == 0 && serial > 1000);
}

#ifndef REFERENCE
typedef struct {
    Uint8 memory[256];
    size_t limit, used;
    int closed;
    bool fail_close;
} Sink;

static size_t SDLCALL stream_write(void *context, const void *data, size_t size, SDL_IOStatus *status)
{
    Sink *sink = context;
    CHECK(!sink->closed && sink->used <= sink->limit);
    if (size > sink->limit - sink->used) {
        size = sink->limit - sink->used;
        *status = SDL_IO_STATUS_ERROR;
    }
    memcpy(sink->memory + sink->used, data, size);
    sink->used += size;
    return size;
}

static bool SDLCALL stream_close(void *context)
{
    Sink *sink = context;
    CHECK(!sink->closed);
    ++sink->closed;
    return !sink->fail_close;
}

static SDL_IOStream *stream(Sink *sink)
{
    SDL_IOStreamInterface ops;
    SDL_INIT_INTERFACE(&ops);
    ops.write = stream_write;
    ops.close = stream_close;
    SDL_IOStream *io = SDL_OpenIO(&ops, sink);
    CHECK(io);
    return io;
}

static void streams(void)
{
    Uint8 data[64];
    memset(data, 0xb8, sizeof(data));
    SDL_Surface *image = SDL_CreateSurfaceFrom(3, 2, SDL_PIXELFORMAT_BGR24, data, 25);
    CHECK(image);
    for (size_t n = 0; n <= 78; ++n) {
        Sink sink = { .limit = n };
        CHECK(SDL_SaveBMP_IO(image, stream(&sink), true) == (n == 78));
        CHECK(sink.closed == 1 && sink.used == n && !image->locked);
        if (n == 78) {
            CHECK(sink.memory[2] == n && sink.memory[34] == 24);
            for (int i = 54; i < 78; ++i) {
                CHECK(sink.memory[i] == ((i - 54) % 12 < 9 ? 0xb8 : 0));
            }
        }
    }
    Sink failed = { .limit = 78, .fail_close = true };
    CHECK(!SDL_SaveBMP_IO(image, stream(&failed), true) && failed.closed == 1);
    Sink invalid = { 0 };
    CHECK(!SDL_SaveBMP_IO(NULL, stream(&invalid), true) && invalid.closed == 1);
    Sink unreadable = { 0 };
    CHECK(!SDL_LoadBMP_IO(stream(&unreadable), true) && unreadable.closed == 1);
    SDL_DestroySurface(image);
    const SDL_PixelFormat low[] = { SDL_PIXELFORMAT_INDEX1LSB, SDL_PIXELFORMAT_INDEX2LSB, SDL_PIXELFORMAT_INDEX4LSB };
    for (int i = 0; i < 3; ++i) {
        const int bits = 1 << i;
        const int mask = (1 << bits) - 1;
        image = SDL_CreateSurfaceFrom(13, 3, low[i], data, 13);
        CHECK(image);
        SDL_Palette *palette = SDL_CreateSurfacePalette(image);
        CHECK(palette && palette->ncolors == mask + 1);
        for (int j = 0; j <= mask; ++j) {
            palette->colors[j] = (SDL_Color){ (Uint8)(10 * j), (Uint8)(200 - j), (Uint8)(3 * j), 255 };
        }
        Uint8 expected[13 * 3 * 4];
        for (int y = 0; y < 3; ++y) {
            for (int x = 0; x < 13; ++x) {
                const int j = (data[13 * y + x * bits / 8] >> (x * bits % 8)) & mask;
                memcpy(expected + 4 * (13 * y + x), &palette->colors[j], 4);
            }
        }
        Sink out = { .limit = 256 };
        CHECK(SDL_SaveBMP_IO(image, stream(&out), true));
        const int tail = (8 - (13 * bits % 8)) % 8;
        CHECK(!(out.memory[54 + 4 * (mask + 1) + 13 * bits / 8] & ((1 << tail) - 1)));
        SDL_Surface *copy = SDL_LoadBMP_IO(SDL_IOFromConstMem(out.memory, out.used), true);
        compare_pixels(copy, 13, 3, expected);
        SDL_DestroySurface(copy);
        SDL_DestroySurface(image);
    }
    for (int i = 0; i < 64; ++i) CHECK(data[i] == 0xb8);
    CHECK(!rv_sdl_bmp_save_plan(0, 2, 8, 12, false).p_size);
    CHECK(!rv_sdl_bmp_save_plan(0x7fffffff, 9, 32, 0, false).p_size);
    CHECK(!rv_sdl_bmp_save_plan(1, 1, 1, 3, false).p_size);
}
#endif

int main(void)
{
    fixtures();
#ifndef REFERENCE
    streams();
#endif
    SDL_Quit();
    return 0;
}
