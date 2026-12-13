// Exercise non-exported color functions in a statically linked copy of SDL.
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

extern void SDL_Get8888AlphaMaskAndShift(const SDL_PixelFormatDetails *, Uint32 *, Uint32 *);
extern SDL_Colorspace SDL_GetDefaultColorspaceForFormat(SDL_PixelFormat);
extern float SDL_sRGBtoLinear(float);
extern float SDL_sRGBfromLinear(float);
extern float SDL_PQtoNits(float);
extern float SDL_PQfromNits(float);
extern const float *SDL_GetColorPrimariesConversionMatrix(SDL_ColorPrimaries, SDL_ColorPrimaries);
extern const float *SDL_GetYCbCRtoRGBConversionMatrix(SDL_Colorspace, int, int, int);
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

static void matrix(const float *values, int n)
{
    if (values) {
        if ((uintptr_t)values % sizeof(float)) {
            abort();
        }
        for (int i = 0; i < n; ++i) {
            printf(" %08x", bits(values[i]));
        }
    } else {
        printf(" absent");
    }
    printf("\n");
}

static void conversions(void)
{
    const int heights[] = {-1, 0, 1, 575, 576, 577, 2160};
    const int depths[] = {0, 8, 9, 10, 12, 16};
    const float *saved = SDL_GetColorPrimariesConversionMatrix(SDL_COLOR_PRIMARIES_BT709,
                                                               SDL_COLOR_PRIMARIES_BT2020);
    float expected[9];
    if (!saved) {
        abort();
    }
    memcpy(expected, saved, sizeof(expected));
    for (int i = 0; i < 32; ++i) {
        for (int j = 0; j < 32; ++j) {
            printf("RGB %d %d", i, j);
            matrix(SDL_GetColorPrimariesConversionMatrix((SDL_ColorPrimaries)i, (SDL_ColorPrimaries)j), 9);
        }
        for (int range = 0; range < 16; ++range) {
            const SDL_Colorspace cs = (SDL_Colorspace)(0x20fffee0u | (range << 24) | i);
            for (size_t h = 0; h < SDL_arraysize(heights); ++h) {
                for (size_t d = 0; d < SDL_arraysize(depths); ++d) {
                    printf("YCbCr %d %d %d %d", i, range, heights[h], depths[d]);
                    matrix(SDL_GetYCbCRtoRGBConversionMatrix(cs, 3840, heights[h], depths[d]), 16);
                }
            }
        }
    }
    if (memcmp(expected, saved, sizeof(expected))) {
        abort();
    }
}

int main(int argc, char **argv)
{
    if (argc < 3 || SDL_GetVersion() != 3004014) {
        return 1;
    }
    const int count = atoi(argv[1]);
    conversions();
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
