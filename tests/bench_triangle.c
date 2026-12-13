// Small optional CPU-time benchmark. Draw two triangles separately to avoid
// SDL's rectangle shortcut. Each pair covers the whole target exactly once.
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%d: %s\n", __LINE__, SDL_GetError()); exit(1); } } while (0)
enum { W = 320, H = 180, RUNS = 32 };

int main(void)
{
    CHECK(SDL_Init(SDL_INIT_VIDEO));
    SDL_Surface *target = SDL_CreateSurface(W, H, SDL_PIXELFORMAT_ARGB8888);
    CHECK(target);
    SDL_Renderer *r = SDL_CreateSoftwareRenderer(target);
    CHECK(r);
    SDL_Texture *tex = SDL_CreateTexture(r, target->format, SDL_TEXTUREACCESS_STATIC, W, H);
    CHECK(tex);
    for (int i = 0; i < W * H; ++i) ((Uint32 *)target->pixels)[i] = (Uint32)i * 0xd56b84a1u;
    CHECK(SDL_UpdateTexture(tex, NULL, target->pixels, target->pitch));
    const SDL_FColor white = {1, 1, 1, 1};
    const SDL_FColor tint = {0.7f, 1, 0.7f, 0.8f};
    const int a[] = {0, 1, 2}, b[] = {3, 2, 0};
    const char *labels[] = {"solid", "gradient", "direct", "alpha", "tinted"};
    for (int mode = 0; mode < 5; mode++) {
        SDL_Texture *stamp = mode >= 2 ? tex : NULL;
        SDL_Vertex v[] = {
            {{0, 0}, white, {0, 0}}, {{W, 0}, white, {1, 0}},
            {{W, H}, white, {1, 1}}, {{0, H}, white, {0, 1}}
        };
        if (mode == 1 || mode == 4) v[0].color = tint;
        CHECK(SDL_SetTextureBlendMode(tex, mode < 3 ? SDL_BLENDMODE_NONE : SDL_BLENDMODE_BLEND));
        CHECK(SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE));
        for (int j = 0; j < 7; j++) {
            const clock_t start = clock();
            for (int n = 0; n < RUNS; n++) {
                CHECK(SDL_RenderGeometry(r, stamp, v, 4, a, 3));
                CHECK(SDL_RenderGeometry(r, stamp, v, 4, b, 3));
                CHECK(SDL_FlushRenderer(r));
            }
            const double ms = (double)(clock() - start) / CLOCKS_PER_SEC * 1e3 / RUNS;
            printf("%s %.6f\n", labels[mode], ms);
        }
    }
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(r);
    SDL_DestroySurface(target);
    SDL_Quit();
    return 0;
}
