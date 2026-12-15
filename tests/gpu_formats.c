// No GPU or video driver is needed. Link this client to both SDL libraries.
#include <SDL3/SDL.h>
#include <stdio.h>

static const Uint8 block_bytes[] = {
    0, 1, 1, 2, 4, 2, 4, 8, 4, 2, 2, 2, 4, 8, 16, 16,
    8, 16, 16, 16, 16, 1, 2, 4, 2, 4, 8, 2, 4, 8, 4, 8,
    16, 4, 1, 2, 4, 2, 4, 8, 4, 8, 16, 1, 2, 4, 2, 4,
    8, 4, 8, 16, 4, 4, 8, 16, 16, 16, 2, 4, 4, 4, 5
};
static const Uint8 astc[][2] = {
    {4,4}, {5,4}, {5,5}, {6,5}, {6,6}, {8,5}, {8,6},
    {8,8}, {10,5}, {10,6}, {10,8}, {10,10}, {12,10}, {12,12}
};
static const Uint32 sizes[] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 17, 31, 63,
    65535, 65536, 0x80000000u, 0xfffffff4u, 0xfffffffbu, 0xfffffffeu, 0xffffffffu
};
static const Uint32 layers[] = {0, 1, 3, 65537, 0xffffffffu};
static const struct {
    SDL_PixelFormat pixel;
    SDL_GPUTextureFormat canonical;
} aliases[105] = {
    [4] = {SDL_PIXELFORMAT_RGBA32, 4},
    [7] = {SDL_PIXELFORMAT_RGBA64, 7},
    [8] = {SDL_PIXELFORMAT_ABGR2101010, 8},
    [9] = {SDL_PIXELFORMAT_BGR565, 9},
    [10] = {SDL_PIXELFORMAT_BGRA5551, 10},
    [11] = {SDL_PIXELFORMAT_BGRA4444, 11},
    [12] = {SDL_PIXELFORMAT_BGRA32, 12},
    [23] = {SDL_PIXELFORMAT_RGBA32, 4},
    [29] = {SDL_PIXELFORMAT_RGBA64_FLOAT, 29},
    [32] = {SDL_PIXELFORMAT_RGBA128_FLOAT, 32},
    [36] = {SDL_PIXELFORMAT_RGBA32, 4},
    [39] = {SDL_PIXELFORMAT_RGBA64, 7},
    [52] = {SDL_PIXELFORMAT_RGBA32, 4},
    [53] = {SDL_PIXELFORMAT_BGRA32, 12}
};
SDL_COMPILE_TIME_ASSERT(formats, SDL_GPU_TEXTUREFORMAT_ASTC_12x12_FLOAT == 104);

// SDL_assert_release is active even in release builds. Retry the first
// assertion once, then verify the order and count of the three call sites.
struct Report {
    unsigned count;
    bool mismatch;
};

static SDL_AssertState SDLCALL on_invalid(const SDL_AssertData *data, void *user)
{
    static const char *const names[] = {
        "Texture_GetBlockWidth", "Texture_GetBlockWidth", "Texture_GetBlockHeight",
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_EMSCRIPTEN)
        "SDL_GPUTextureFormatTexelBlockSize"
#else
        "SDL_GPUTextureFormatTexelBlockSize_REAL"
#endif
    };
    struct Report *report = user;
    unsigned index = report->count++;
    const char *name = data->function ? data->function : "(unknown)";
    if (index >= SDL_arraysize(names) || SDL_strcmp(names[index], name) != 0 ||
        data->trigger_count != (index == 1 ? 2u : 1u)) {
        fprintf(stderr, "Unexpected assertion %u at %s (trigger %u)\n", index, name, data->trigger_count);
        report->mismatch = true;
    }
    return index == 0 ? SDL_ASSERTION_RETRY : SDL_ASSERTION_IGNORE;
}

static bool invalid(SDL_GPUTextureFormat format)
{
    struct Report report = {0, false};
    SDL_SetAssertionHandler(on_invalid, &report);
    Uint32 size = SDL_CalculateGPUTextureFormatSize(format, 4, 5, 6);
    SDL_SetAssertionHandler(NULL, NULL);
    SDL_ResetAssertionReport();
    if (size || report.count != 4 || report.mismatch) {
        fprintf(stderr, "Invalid format %u, got size %u and %u assertions\n", (unsigned)format, size, report.count);
        return false;
    }
    return true;
}

int main(void)
{
    if (!invalid(SDL_GPU_TEXTUREFORMAT_INVALID) ||
        !invalid((SDL_GPUTextureFormat)105) ||
        !invalid((SDL_GPUTextureFormat)0xffffffffu)) {
        return 1;
    }
    unsigned count = 0;
    for (unsigned f = 1; f < SDL_arraysize(aliases); ++f) {
        SDL_GPUTextureFormat format = (SDL_GPUTextureFormat)f;
        Uint32 bw = 1, bh = 1, bytes = 16;
        if (f >= SDL_arraysize(block_bytes)) {
            const Uint8 *block = astc[(f - SDL_arraysize(block_bytes)) % SDL_arraysize(astc)];
            bw = block[0];
            bh = block[1];
        } else {
            bytes = block_bytes[f];
            if ((13 <= f && f <= 20) || (54 <= f && f <= 57)) {
                bw = bh = 4;
            }
        }
        SDL_PixelFormat pixel = SDL_GetPixelFormatFromGPUTextureFormat(format);
        if (SDL_GPUTextureFormatTexelBlockSize(format) != bytes ||
            pixel != aliases[f].pixel ||
            SDL_GetGPUTextureFormatFromPixelFormat(pixel) != aliases[f].canonical) {
            fprintf(stderr, "Unexpected block size or pixel mapping for format %u\n", f);
            return 1;
        }

        // SDL rounds each axis up in Uint32, including wrapping additions.
        for (unsigned x = 0; x < SDL_arraysize(sizes); ++x) {
            const Uint32 columns = (sizes[x] + (bw - 1)) / bw;
            for (unsigned y = 0; y < SDL_arraysize(sizes); ++y) {
                const Uint32 rows = (sizes[y] + (bh - 1)) / bh;
                for (unsigned z = 0; z < SDL_arraysize(layers); ++z) {
                    Uint32 expect = columns * rows * layers[z] * bytes;
                    Uint32 got = SDL_CalculateGPUTextureFormatSize(format, sizes[x], sizes[y], layers[z]);
                    if (expect != got) {
                        fprintf(stderr, "Format %u, %ux%ux%u expected %u, got %u\n",
                                f, sizes[x], sizes[y], layers[z], expect, got);
                        return 1;
                    }
                    ++count;
                }
            }
        }
    }
    printf("Verified 104 GPU texture formats and %u allocation sizes\n", count);
    return 0;
}
