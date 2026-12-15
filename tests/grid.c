// SPDX-License-Identifier: Zlib
// Compare nine-slice panels drawn through SDL's software renderer. Include
// overlapping borders, partial tiles, source crops and fractional scales.
#include <SDL3/SDL.h>
#include <stdio.h>
#include <inttypes.h>
#include <stdlib.h>

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "%s failed on line %d (%s)\n", #expr, __LINE__, SDL_GetError()); \
        exit(1); \
    } \
} while (0)

static Uint32 seed = 0xc92b1e3d;
static int pick(int n)
{
    seed = seed * 1664525u + 1013904223u;
    return (int)((seed >> 8) % n);
}

static uint64_t pixel_hash(const SDL_Surface *image)
{
    uint64_t hash = UINT64_C(14695981039346656037);
    for (int y = 0; y < image->h; ++y) {
        const Uint8 *row = (const Uint8 *)image->pixels + y * image->pitch;
        for (int n = 0; n < 4 * image->w; ++n) {
            hash = (hash ^ row[n]) * UINT64_C(1099511628211);
        }
    }
    return hash;
}

int main(int argc, char **argv)
{
    CHECK(argc == 2);
    const int count = atoi(argv[1]);
    CHECK(count > 0);
    CHECK(SDL_Init(SDL_INIT_VIDEO));
    SDL_Surface *image = SDL_CreateSurface(59, 45, SDL_PIXELFORMAT_RGBA32);
    CHECK(image);
    SDL_Renderer *r = SDL_CreateSoftwareRenderer(image);
    CHECK(r);
    SDL_Texture *sheet = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, 21, 17);
    CHECK(sheet);
    Uint8 colors[17][21][4];
    for (size_t i = 0; i < sizeof(colors); i++) {
        ((Uint8 *)colors)[i] = (Uint8)pick(256);
    }
    CHECK(SDL_UpdateTexture(sheet, NULL, colors, sizeof(colors[0])));
    SDL_Surface *panel = SDL_CreateSurface(59, 45, SDL_PIXELFORMAT_RGBA32);
    SDL_Surface *pattern = SDL_CreateSurfaceFrom(21, 17, SDL_PIXELFORMAT_RGBA32,
                                                 colors, sizeof(colors[0]));
    CHECK(pattern && panel);
    CHECK(!SDL_BlitSurface9Grid(NULL, NULL, 2, 2, 3, 3, 1, SDL_SCALEMODE_NEAREST, panel, NULL));
    CHECK(!SDL_BlitSurface9Grid(pattern, NULL, 2, 2, 3, 3, 1, SDL_SCALEMODE_NEAREST, NULL, NULL));
    CHECK(!SDL_RenderTexture9Grid(r, NULL, NULL, 2, 2, 3, 3, 1, NULL));
    CHECK(!SDL_RenderTexture9GridTiled(r, sheet, NULL, 2, 2, 3, 3, 1, NULL, -1));
    SDL_ClearError();
    const float scales[] = { -1, 0, 0.5f, 1, 1.25f, 1.6f, 2, 3.75f };
    const float tiles[] = { 0.75f, 1, 1.5f, 2.25f };
    for (int i = 0; i < count; ++i) {
        const bool tiled = (i & 1) != 0;
        const SDL_FRect source = { 0.25f * pick(12), 0.25f * pick(12),
                                   14.0f + 0.25f * pick(16), 11.0f + 0.25f * pick(12) };
        const SDL_FRect target = { 0.25f * pick(76) - 7, 0.25f * pick(52) - 5,
                                   2.0f + 0.25f * pick(260), 2.0f + 0.25f * pick(190) };
        const SDL_FRect *src = i % 5 ? &source : NULL;
        const SDL_FRect *dst = i % 7 ? &target : NULL;
        const float left = 0.25f * (1 + pick(19));
        const float right = 0.25f * (1 + pick(19));
        const float top = 0.25f * (1 + pick(15));
        const float bottom = 0.25f * (1 + pick(15));
        const float scale = scales[pick(SDL_arraysize(scales))];
        const float tile = tiles[pick(SDL_arraysize(tiles))];
        const SDL_Rect viewport = { 2, 4, 48, 38 };
        const SDL_Rect clip = { pick(15), pick(12), 8 + pick(45), 6 + pick(31) };
        CHECK(SDL_SetRenderViewport(r, i % 11 ? NULL : &viewport));
        CHECK(SDL_SetRenderClipRect(r, i % 3 ? NULL : &clip));
        CHECK(SDL_SetRenderDrawColor(r, 12, 34, 56, 78));
        CHECK(SDL_RenderClear(r));
        CHECK(SDL_SetTextureScaleMode(sheet, i & 2 ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST));
        CHECK(SDL_SetTextureBlendMode(sheet, i & 4 ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_NONE));
        if (tiled) {
            CHECK(SDL_RenderTexture9GridTiled(r, sheet, src, left, right, top, bottom, scale, dst, tile));
        } else {
            CHECK(SDL_RenderTexture9Grid(r, sheet, src, left, right, top, bottom, scale, dst));
        }
        CHECK(SDL_FlushRenderer(r));
        printf("%d %s image %016" PRIx64 "\n", i, tiled ? "tile" : "stretch", pixel_hash(image));

        // Surface grids use integer coordinates, round scale ties away
        // from zero and draw the interior last. With unequal top/bottom
        // borders, SDL 3.4.14 reads top_height rows at the bottom source offset.
        const SDL_Rect crop = { pick(4), pick(3), 17, 13 };
        const SDL_Rect box = { pick(15) - 5, pick(11) - 4, 1 + pick(64), 1 + pick(54) };
        const int x0 = pick(7), x1 = pick(7), y0 = 1 + pick(4), y1 = 1 + pick(4);
        CHECK(SDL_SetSurfaceClipRect(panel, NULL));
        CHECK(SDL_FillSurfaceRect(panel, NULL, 0x54422846));
        CHECK(SDL_SetSurfaceClipRect(panel, i % 3 ? NULL : &clip));
        CHECK(SDL_SetSurfaceBlendMode(pattern, i & 4 ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_NONE));
        CHECK(SDL_BlitSurface9Grid(pattern, i % 5 ? &crop : NULL, x0, x1, y0, y1, scale,
                                  i & 2 ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST,
                                  panel, i % 7 ? &box : NULL));
        printf("%d surface image %016" PRIx64 "\n", i, pixel_hash(panel));
    }
    SDL_DestroySurface(pattern);
    SDL_DestroySurface(panel);
    SDL_DestroyTexture(sheet);
    SDL_DestroyRenderer(r);
    SDL_DestroySurface(image);
    SDL_Quit();
    return 0;
}
