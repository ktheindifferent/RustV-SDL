// SPDX-License-Identifier: Zlib
// Populate the dummy display through the same private hooks SDL's video
// drivers use. Read back the sorted list and query only the public API.
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct SDL_VideoDisplay SDL_VideoDisplay;
extern SDL_VideoDisplay *SDL_GetVideoDisplay(SDL_DisplayID id);
extern bool SDL_AddFullscreenDisplayMode(SDL_VideoDisplay *display, const SDL_DisplayMode *mode);
extern void SDL_ResetFullscreenDisplayModes(SDL_VideoDisplay *display);

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "line %d: %s (%s)\n", __LINE__, #condition, SDL_GetError()); \
        exit(1); \
    } \
} while (0)

static Uint32 hash = 2166136261u;
static void record(Uint32 value)
{
    hash = (hash ^ value) * 16777619u;
}

static void sample(const SDL_DisplayMode *mode)
{
    record((Uint32)mode->w);
    record((Uint32)mode->h);
    record(mode->format);
    record((Uint32)(mode->pixel_density * 1000));
    record((Uint32)(mode->refresh_rate * 1000));
    record((Uint32)mode->refresh_rate_numerator);
    record((Uint32)mode->refresh_rate_denominator);
}

int main(void)
{
    static const int sizes[][2] = {
        { 1920, 1080 }, { 1024, 768 }, { 1080, 1920 }, { 640, 480 },
        { 320, 240 }, { 1920, 1200 }, { 2560, 1440 }, { 800, 600 },
        { 1200, 1200 }, { 1280, 720 }, { 3840, 2160 }, { 1440, 900 }
    };
    static const SDL_PixelFormat formats[] = {
        SDL_PIXELFORMAT_RGB565, SDL_PIXELFORMAT_XRGB8888, SDL_PIXELFORMAT_ARGB8888
    };
    static const int rates[][2] = { { 60, 1 }, { 60000, 1001 }, { 120, 1 }, { 144, 1 } };
    static const float targets[] = { 0, 24, 59.94f, 60, 74.5f, 90, 119.99f, 240 };
    SDL_DisplayMode selected;
    int count = 0, queries = 0, successes = 0;
    CHECK(SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "dummy", SDL_HINT_OVERRIDE));
    CHECK(SDL_Init(SDL_INIT_VIDEO));
    SDL_DisplayID id = SDL_GetPrimaryDisplay();
    SDL_VideoDisplay *display = SDL_GetVideoDisplay(id);
    CHECK(display);
    SDL_ResetFullscreenDisplayModes(display);
    for (int i = 0; i < (int)SDL_arraysize(sizes); ++i) {
        for (int r = 0; r < (int)SDL_arraysize(rates); ++r) {
            for (int f = 0; f < (int)SDL_arraysize(formats); ++f) {
                for (int d = 0; d < 2; ++d) {
                    SDL_DisplayMode mode = { 0 };
                    mode.w = sizes[i][0];
                    mode.h = sizes[i][1];
                    mode.format = formats[f];
                    mode.refresh_rate_numerator = rates[r][0];
                    mode.refresh_rate_denominator = rates[r][1];
                    mode.pixel_density = (i == 10 || d) ? 1.5f + d * 0.5f : 1.0f;
                    CHECK(SDL_AddFullscreenDisplayMode(display, &mode));
                    CHECK(!SDL_AddFullscreenDisplayMode(display, &mode));
                }
            }
        }
    }
    SDL_DisplayMode **modes = SDL_GetFullscreenDisplayModes(id, &count);
    CHECK(modes && count == 288 && !modes[count]);
    for (int i = 0; i < count; ++i) {
        CHECK(modes[i]->displayID == id);
        sample(modes[i]);
    }
    SDL_free(modes);
    CHECK(!SDL_GetClosestFullscreenDisplayMode(id, 0, 0, 0, false, NULL));
    for (int i = 0; i < 128; ++i) {
        int w = i < 12 ? sizes[i][0] : (i * 149) % 4000;
        int h = i < 12 ? sizes[i][1] : (i * 307) % 2200;
        if (i == 12) { w = 0; h = 0; }
        if (i == 13) { w = 1920; h = 0; }
        for (int j = 0; j < (int)SDL_arraysize(targets); ++j) {
            for (int hd = 0; hd < 2; ++hd) {
                selected.w = -1;
                bool found = SDL_GetClosestFullscreenDisplayMode(id, w, h, targets[j], hd != 0, &selected);
                record(found);
                if (found) {
                    CHECK(selected.displayID == id && selected.w >= w && selected.h >= h);
                    CHECK(hd || selected.pixel_density <= 1.0f);
                    sample(&selected);
                    ++successes;
                } else {
                    CHECK(selected.w == 0 && selected.h == 0 && selected.displayID == 0);
                }
                ++queries;
            }
        }
    }
    CHECK(successes && successes < queries);
    printf("Selected %d of %d fullscreen requests from %d modes (%08x)\n",
           successes, queries, count, (unsigned int)hash);
    SDL_Quit();
    return 0;
}
