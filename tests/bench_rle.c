// Time cached draws separately from the one-time encoding work.
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%d: %s\n", __LINE__, SDL_GetError()); exit(1); } } while (0)

static void exercise(const char *name, bool keyed, int rows, int crop_y, int height)
{
    const int w = 320;
    const int runs = height < 16 ? 400 : 40;
    SDL_Surface *s = SDL_CreateSurface(w, rows, keyed ? SDL_PIXELFORMAT_XRGB8888 : SDL_PIXELFORMAT_ARGB8888);
    SDL_Surface *d = SDL_CreateSurface(w, height, SDL_PIXELFORMAT_XRGB8888);
    CHECK(s && d);
    CHECK(SDL_FillSurfaceRect(s, NULL, 0));
    CHECK(SDL_FillSurfaceRect(d, NULL, 0x1d3045));
    for (int y = 0; y < rows; ++y) {
        SDL_Rect a = {(57 + y) % 160, y, 80, 1};
        SDL_Rect b = {a.x + 80, y, 10, 1};
        CHECK(SDL_FillSurfaceRect(s, &a, 0xff459ada));
        CHECK(SDL_FillSurfaceRect(s, &b, 0x76458aab));
    }
    CHECK(SDL_SetSurfaceBlendMode(s, keyed ? SDL_BLENDMODE_NONE : SDL_BLENDMODE_BLEND));
    if (keyed) CHECK(SDL_SetSurfaceColorKey(s, true, 0));
    CHECK(SDL_SetSurfaceRLE(s, true));
    SDL_Rect area = {0, crop_y, w, height};
    CHECK(SDL_BlitSurface(s, &area, d, NULL));
    CHECK(SDL_MUSTLOCK(s));
    for (int rep = 0; rep < 7; ++rep) {
        const clock_t start = clock();
        for (int n = 0; n < runs; ++n) CHECK(SDL_BlitSurface(s, &area, d, NULL));
        const double micros = (double)(clock() - start) / CLOCKS_PER_SEC * 1e6 / runs;
        printf("%s %.6f\n", name, micros);
    }
    SDL_DestroySurface(d);
    SDL_DestroySurface(s);
}

int main(void)
{
    exercise("key-full", true, 180, 0, 180);
    exercise("over-full", false, 180, 0, 180);
    exercise("key-top", true, 4096, 0, 8);
    exercise("key-end", true, 4096, 4088, 8);
    exercise("over-top", false, 4096, 0, 8);
    exercise("over-end", false, 4096, 4088, 8);
    SDL_Quit();
    return 0;
}
