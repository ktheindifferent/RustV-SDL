// Exercise non-exported color functions in a statically linked copy of SDL.
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void SDL_Get8888AlphaMaskAndShift(const SDL_PixelFormatDetails *, Uint32 *, Uint32 *);
extern SDL_Colorspace SDL_GetDefaultColorspaceForFormat(SDL_PixelFormat);
extern float SDL_sRGBtoLinear(float);
extern float SDL_sRGBfromLinear(float);
extern float SDL_PQtoNits(float);
extern float SDL_PQfromNits(float);
extern void SDL_ConvertColorPrimaries(float *, float *, float *, const float *);
extern bool SDL_IsSamePalette(const SDL_Palette *, const SDL_Palette *);
extern void SDL_DitherPalette(SDL_Palette *);
extern void SDL_DetectPalette(const SDL_Palette *, bool *, bool *);

static Uint32 next(void)
{
    static Uint32 seed = 0xa854306d;
    seed = seed * 1664525u + 1013904223u;
    return seed;
}

static float sample(void)
{
    return (float)(next() >> 8) * (1.0f / 16777216.0f);
}

static Uint32 bits(float value)
{
    Uint32 word;
    memcpy(&word, &value, sizeof(word));
    return word;
}

int main(int argc, char **argv)
{
    if (argc < 3 || SDL_GetVersion() != 3004014) {
        return 1;
    }
    const int count = atoi(argv[1]);
    for (int i = 2; i < argc; ++i) {
        const SDL_PixelFormat format = (SDL_PixelFormat)strtoul(argv[i], NULL, 10);
        const SDL_PixelFormatDetails *details = SDL_GetPixelFormatDetails(format);
        if (!details) {
            return 2;
        }
        Uint32 mask, shift;
        SDL_Get8888AlphaMaskAndShift(details, &mask, &shift);
        printf("format %08x %08x %u %08x\n", format, mask, shift, SDL_GetDefaultColorspaceForFormat(format));
    }
    SDL_Color table[256] = {0}, clone[256] = {0};
    SDL_Palette src = {256, table, 1, 1}, dst = {256, clone, 1, 1};
    SDL_DitherPalette(&src);
    for (size_t i = 0; i < sizeof(table); ++i) {
        printf("%02x", ((unsigned char *)table)[i]);
    }
    putchar('\n');

    const float limits[] = { 0.0f, 1.0f, 0.04045f, 0.0031308f, -0.0f, 0.5f, 0.99999f, 0.00001f };
    for (int i = 0; i < count; ++i) {
        const float x = i < 8 ? limits[i] : sample();
        const float luminance = i < 8 ? x * 10000.0f : sample() * 16000.0f - 1200.0f;
        float matrix[9];
        for (int j = 0; j < 9; ++j) {
            matrix[j] = sample() * 4.0f - 2.0f;
        }
        float r = x;
        float g = sample();
        float b = sample();
        SDL_ConvertColorPrimaries(&r, &g, &b, matrix);
        printf("%08x %08x %08x %08x %08x %08x %08x ",
               bits(SDL_sRGBtoLinear(x)), bits(SDL_sRGBfromLinear(x)), bits(SDL_PQtoNits(x)),
               bits(SDL_PQfromNits(luminance)), bits(r), bits(g), bits(b));

        bool opaque, alpha;
        src.ncolors = 1 + (int)(next() >> 24);
        for (int j = 0; j < src.ncolors; ++j) {
            table[j].a = i % 3 == 0 ? 0 : i % 3 == 1 ? 255 : (Uint8)(next() >> 24);
        }
        SDL_DetectPalette(&src, &opaque, &alpha);
        memcpy(clone, table, sizeof(table));
        dst.ncolors = i % 4 == 0 ? 256 : i % 4 == 1 ? src.ncolors / 2 : src.ncolors;
        clone[i % 5 ? src.ncolors - 1 : 255].b ^= i & 1;
        if (dst.ncolors < 256) {
            SDL_DitherPalette(&dst);
        }
        printf("%u%u%u%u%u\n", opaque, alpha, SDL_IsSamePalette(&src, &dst), SDL_IsSamePalette(&dst, &src),
               SDL_IsSamePalette(&src, &src));
    }
    SDL_Quit();
    return 0;
}
