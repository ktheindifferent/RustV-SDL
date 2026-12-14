/* Compare runtime CPU detection and PNG streams with the original SDL build.
   SPDX-License-Identifier: Zlib */
#undef NDEBUG
#include <SDL3/SDL.h>
#include <assert.h>
#include <stdio.h>

static void cpu(void)
{
    printf("CPU %d %d %d %d %zu ",
           SDL_GetNumLogicalCPUCores(), SDL_GetCPUCacheLineSize(),
           SDL_GetSystemPageSize(), SDL_GetSystemRAM(), SDL_GetSIMDAlignment());
    printf("%d%d%d%d%d%d%d%d%d%d%d%d%d%d\n",
           SDL_HasAltiVec(), SDL_HasMMX(), SDL_HasSSE(), SDL_HasSSE2(), SDL_HasSSE3(),
           SDL_HasSSE41(), SDL_HasSSE42(), SDL_HasAVX(), SDL_HasAVX2(), SDL_HasAVX512F(),
           SDL_HasARMSIMD(), SDL_HasNEON(), SDL_HasLSX(), SDL_HasLASX());
}

static Uint32 rgba_hash(SDL_Surface *image)
{
    SDL_Surface *rgba = SDL_ConvertSurface(image, SDL_PIXELFORMAT_RGBA32);
    assert(rgba);
    Uint32 sum = 0;
    for (int y = 0; y < image->h; ++y) {
        sum = SDL_crc32(sum, (const Uint8 *)rgba->pixels + y * rgba->pitch, 4 * image->w);
    }
    SDL_DestroySurface(rgba);
    return sum;
}

static void png(SDL_PixelFormat format, int w, int h)
{
    SDL_Surface *source = SDL_CreateSurface(w, h, format);
    assert(source);
    if (SDL_ISPIXELFORMAT_INDEXED(format)) {
        SDL_Palette *palette = SDL_CreateSurfacePalette(source);
        SDL_Color colors[256];
        assert(palette && palette->ncolors == 256);
        for (int i = 0; i < 256; ++i) {
            colors[i] = (SDL_Color) { (Uint8)i, (Uint8)(i * 5), (Uint8)(255 - i), (Uint8)(i * 31) };
        }
        assert(SDL_SetPaletteColors(palette, colors, 0, 256));
    }
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (SDL_ISPIXELFORMAT_INDEXED(format)) {
                ((Uint8 *)source->pixels)[y * source->pitch + x] = (Uint8)(x + 23 * y);
            } else {
                assert(SDL_WriteSurfacePixel(source, x, y, (Uint8)(x * 3), (Uint8)(y * 7),
                                             (Uint8)(x ^ y), (Uint8)(x + 17 * y)));
            }
        }
    }
    const Uint32 expected = rgba_hash(source);
    SDL_IOStream *out = SDL_IOFromDynamicMem();
    assert(out && SDL_SavePNG_IO(source, out, false));
    Sint64 length = SDL_GetIOSize(out);
    assert(length > 32 && SDL_TellIO(out) == length);
    const Uint8 *data = SDL_GetPointerProperty(SDL_GetIOProperties(out),
                                               SDL_PROP_IOSTREAM_DYNAMIC_MEMORY_POINTER, NULL);
    assert(data && data[0] == 0x89 && data[1] == 'P');
    for (int i = 0; i < 2; ++i) {
        SDL_IOStream *in = SDL_IOFromConstMem(data, (size_t)length);
        assert(in);
        SDL_Surface *decoded = i ? SDL_LoadPNG_IO(in, true) : SDL_LoadSurface_IO(in, true);
        assert(decoded && decoded->w == w && decoded->h == h);
        assert(rgba_hash(decoded) == expected);
        SDL_DestroySurface(decoded);
    }
    SDL_IOStream *short_input = SDL_IOFromConstMem(data, 8);
    assert(short_input && !SDL_LoadPNG_IO(short_input, true));
    SDL_ClearError();
    printf("PNG %u %dx%d %lld %08x %08x\n", format, w, h, (long long)length,
           SDL_crc32(0, data, (size_t)length), expected);
    assert(SDL_CloseIO(out));
    SDL_DestroySurface(source);
}

int main(int argc, char **argv)
{
    assert(SDL_Init(0));
    cpu();
    if (argc == 1) {
        const SDL_PixelFormat formats[] = { SDL_PIXELFORMAT_RGBA32, SDL_PIXELFORMAT_BGRA32,
                                            SDL_PIXELFORMAT_RGB24, SDL_PIXELFORMAT_INDEX8 };
        for (size_t i = 0; i < SDL_arraysize(formats); ++i) {
            png(formats[i], 1, 1);
            png(formats[i], 13, 17);
            png(formats[i], 131, 137);
        }
    } else {
        assert(argc == 2 && SDL_strcmp(argv[1], "--cpu") == 0);
    }
    SDL_Quit();
    return 0;
}
