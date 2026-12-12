// Compare one opaque RGBA game canvas at common pixel-art window sizes.
// Only the operation inside the loop is timed. Use median-of-seven in Python.
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>

static bool sample(SDL_Surface *src, SDL_Surface *dst, int action)
{
    switch (action) {
    case 0: return SDL_FillSurfaceRect(dst, NULL, 0xff2a6034u);
    case 1: return SDL_FlipSurface(dst, SDL_FLIP_HORIZONTAL);
    case 2: return SDL_FlipSurface(dst, SDL_FLIP_VERTICAL);
    case 3: return SDL_PremultiplySurfaceAlpha(dst, false);
    case 4: return SDL_StretchSurface(src, NULL, dst, NULL, SDL_SCALEMODE_NEAREST);
    case 5: return SDL_StretchSurface(src, NULL, dst, NULL, SDL_SCALEMODE_LINEAR);
    default: return false;
    }
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        return 1;
    }
    int scale = atoi(argv[1]);
    if (scale < 1 || scale > 6) {
        return 1;
    }
    const char *names[] = {"fill", "mirror", "flip", "alpha", "nearest", "linear"};
    SDL_Surface *src = SDL_CreateSurface(320, 180, SDL_PIXELFORMAT_ARGB8888);
    SDL_Surface *dst = SDL_CreateSurface(320 * scale, 180 * scale, SDL_PIXELFORMAT_ARGB8888);
    if (!src || !dst) {
        return 2;
    }
    for (int y = 0; y < src->h; ++y) {
        for (int x = 0; x < src->w; ++x) {
            SDL_WriteSurfacePixel(src, x, y, (Uint8)x, (Uint8)y, (Uint8)(x ^ y), 255);
        }
    }
    const Uint64 frequency = SDL_GetPerformanceFrequency();
    for (int action = 0; action < 6; ++action) {
        for (int pass = 0; pass < 8; ++pass) {
            Uint64 ticks = 0;
            int frames = 0;
            const Uint64 start = SDL_GetPerformanceCounter();
            do {
                if (!sample(src, dst, action)) {
                    fprintf(stderr, "%s\n", SDL_GetError());
                    return 3;
                }
                frames++;
                ticks = SDL_GetPerformanceCounter() - start;
            } while (ticks < frequency / 50 && frames < 4096);
            if (pass) {
                printf("%s %f\n", names[action], 1000.0 * (double)ticks / (double)frequency / frames);
            }
        }
    }
    SDL_DestroySurface(dst);
    SDL_DestroySurface(src);
    SDL_Quit();
    return 0;
}
