// CPU time for one canvas of points, lines and translucent fills.
// Select SDL's line renderer so its software line routines are timed.
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%d: %s\n", __LINE__, SDL_GetError()); exit(1); } } while (0)

enum { W = 320, H = 180, RUNS = 48, N = 1024 };

int main(void)
{
    CHECK(SDL_SetHintWithPriority(SDL_HINT_RENDER_LINE_METHOD, "2", SDL_HINT_OVERRIDE));
    CHECK(SDL_Init(SDL_INIT_VIDEO));
    SDL_Surface *target = SDL_CreateSurface(W, H, SDL_PIXELFORMAT_ARGB8888);
    CHECK(target);
    SDL_Renderer *r = SDL_CreateSoftwareRenderer(target);
    CHECK(r);
    SDL_FPoint points[N];
    for (int i = 0; i < N; i++) {
        points[i].x = (float)((151 * i) % W);
        points[i].y = (float)((71 * i) % H);
    }
    const SDL_BlendMode modes[] = { SDL_BLENDMODE_NONE, SDL_BLENDMODE_BLEND,
        SDL_BLENDMODE_NONE, SDL_BLENDMODE_BLEND, SDL_BLENDMODE_BLEND, SDL_BLENDMODE_ADD };
    const char *labels[] = { "dots", "dots-alpha", "lines", "lines-alpha", "fill-alpha", "fill-add" };
    for (int m = 0; m < (int)SDL_arraysize(modes); ++m) {
        CHECK(SDL_SetRenderDrawBlendMode(r, modes[m]));
        CHECK(SDL_SetRenderDrawColor(r, 210, 105, 46, 130));
        for (int j = 0; j < 7; ++j) {
            const clock_t start = clock();
            for (int n = 0; n < RUNS; ++n) {
                if (m < 2) CHECK(SDL_RenderPoints(r, points, N));
                else if (m < 4) CHECK(SDL_RenderLines(r, points, 320));
                else CHECK(SDL_RenderFillRect(r, NULL));
                CHECK(SDL_FlushRenderer(r));
            }
            const double ms = (double)(clock() - start) / CLOCKS_PER_SEC * 1e3 / RUNS;
            printf("%s %.6f\n", labels[m], ms);
        }
    }
    SDL_DestroyRenderer(r);
    SDL_DestroySurface(target);
    SDL_Quit();
    return 0;
}
