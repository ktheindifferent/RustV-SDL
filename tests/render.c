// Print exact, reproducible software-renderer outputs for two independent
// SDL builds. tests/render.py compares the streams and verifies the loader.
#include <SDL3/SDL.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s failed at line %d. %s\n", #condition, __LINE__, SDL_GetError()); \
        exit(1); \
    } \
} while (0)

static Uint32 seed = 0x184025;
static int number(int n)
{
    seed = seed * 1664525u + 1013904223u;
    return (int)((seed >> 8) % n);
}

static void coordinates(SDL_Renderer *r, SDL_WindowID id, float x, float y)
{
    float u, v, wx, wy, only;
    CHECK(SDL_RenderCoordinatesFromWindow(r, x, y, &u, &v));
    CHECK(SDL_RenderCoordinatesFromWindow(r, x, y, NULL, &only) && only == v);
    CHECK(SDL_RenderCoordinatesToWindow(r, u, v, &wx, &wy));
    CHECK(SDL_RenderCoordinatesToWindow(r, u, v, &only, NULL) && only == wx);
    CHECK(SDL_RenderCoordinatesFromWindow(r, x, y, NULL, NULL));
    printf(" point %a %a %a %a", u, v, wx, wy);

    SDL_Event event;
    SDL_zero(event);
    event.type = SDL_EVENT_MOUSE_MOTION;
    event.motion.windowID = id;
    event.motion.x = x;
    event.motion.y = y;
    event.motion.xrel = 2.5f;
    event.motion.yrel = -6.75f;
    CHECK(SDL_ConvertEventToRenderCoordinates(r, &event));
    CHECK(event.motion.x == u && event.motion.y == v);
    printf(" delta %a %a", event.motion.xrel, event.motion.yrel);

    SDL_zero(event);
    event.type = SDL_EVENT_FINGER_MOTION;
    event.tfinger.windowID = id;
    event.tfinger.x = 0.472f;
    event.tfinger.y = 0.82f;
    event.tfinger.dx = -0.012f;
    event.tfinger.dy = -0.042f;
    CHECK(SDL_ConvertEventToRenderCoordinates(r, &event));
    printf(" touch %a %a %a %a", event.tfinger.x, event.tfinger.y, event.tfinger.dx, event.tfinger.dy);
}

static void picture(SDL_Renderer *r)
{
    SDL_FRect item = {2.25f, 2.5f, 122.75f, 89.5f};
    SDL_Rect clip = {number(24), number(21), 44 + number(83), 32 + number(64)};
    CHECK(SDL_SetRenderClipRect(r, &clip));
    CHECK(SDL_SetRenderDrawColor(r, 14, 29, 40, 255));
    CHECK(SDL_RenderClear(r));
    CHECK(SDL_SetRenderDrawColor(r, 236, 206, 78, 255));
    CHECK(SDL_RenderFillRect(r, &item));
    CHECK(SDL_SetRenderDrawColor(r, 25, 201, 116, 255));
    CHECK(SDL_RenderLine(r, 0.0f, 55.0f, 165.5f, 4.0f));
    const SDL_FPoint path[] = {
        {-3.0f, 24.5f}, {39.0f, 40.0f}, {84.0f, 21.5f},
        {84.0f, 21.5f}, {39.0f, 2.0f}, {-3.0f, 24.5f}
    };
    const SDL_FRect boxes[] = { {7.0f, 29.5f, 76.0f, 28.0f}, {48.0f, 18.0f, 43.0f, 35.0f} };
    CHECK(SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND));
    CHECK(SDL_SetRenderDrawColor(r, 43, 94, 208, 129));
    CHECK(SDL_RenderFillRects(r, boxes, SDL_arraysize(boxes)));
    CHECK(SDL_SetRenderDrawColor(r, 255, 67, 12, 183));
    CHECK(SDL_RenderLines(r, path, SDL_arraysize(path)));
    CHECK(SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_ADD));
    CHECK(SDL_RenderPoints(r, path, SDL_arraysize(path)));
    CHECK(SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE));
    CHECK(SDL_SetRenderClipRect(r, NULL));
    CHECK(SDL_SetRenderViewport(r, NULL));
    CHECK(SDL_SetRenderScale(r, 1.0f, 1.0f));
    CHECK(SDL_SetRenderLogicalPresentation(r, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED));
    SDL_Surface *out = SDL_RenderReadPixels(r, NULL);
    CHECK(out);
    SDL_Surface *pixels = SDL_ConvertSurface(out, SDL_PIXELFORMAT_RGBA32);
    CHECK(pixels);
    Uint64 hash = UINT64_C(14695981039346656037);
    for (int row = 0; row < pixels->h; ++row) {
        const Uint8 *data = (const Uint8 *)pixels->pixels + (size_t)row * pixels->pitch;
        for (int i = 0; i < pixels->w * 4; i++) {
            hash = (hash ^ data[i]) * UINT64_C(1099511628211);
        }
    }
    printf(" image %dx%d %016" PRIx64, pixels->w, pixels->h, (uint64_t)hash);
    SDL_DestroySurface(pixels);
    SDL_DestroySurface(out);
}

int main(int argc, char **argv)
{
    CHECK(argc == 2);
    const int count = atoi(argv[1]);
    CHECK(count >= 1);
    CHECK(SDL_Init(SDL_INIT_VIDEO));
    for (int i = 0; i < 3; i++) {
        // Exercise SDL's point, native-line and geometry submission paths.
        const char *method[] = { "1", "2", "3" };
        CHECK(SDL_SetHintWithPriority(SDL_HINT_RENDER_LINE_METHOD, method[i], SDL_HINT_OVERRIDE));
        const int width[] = {319, 181, 400};
        const int height[] = {191, 303, 300};
        SDL_Window *window = SDL_CreateWindow("Coordinates", width[i], height[i], 0);
        CHECK(window);
        SDL_Renderer *r = SDL_CreateRenderer(window, "software");
        CHECK(r);
        SDL_Texture *texture = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, 193, 141);
        CHECK(texture);
        for (int n = 0; n < count; ++n) {
            const SDL_RendererLogicalPresentation mode = (SDL_RendererLogicalPresentation)(n % 5);
            int w = 10 + number(540);
            int h = 10 + number(430);
            if ((n / 5) % 13 == 0) {
                w = width[i] * 2;
                h = height[i] * 2;
            }
            bool target = n % 3 == 1;
            CHECK(SDL_SetRenderTarget(r, target ? texture : NULL));
            CHECK(SDL_SetRenderLogicalPresentation(r, w, h, mode));
            float sx = (float)(number(30) + 1) * 0.15f;
            float sy = (float)(number(30) + 1) * 0.13f;
            CHECK(SDL_SetRenderScale(r, sx, sy));
            SDL_Rect vp = {number(59) - 29, number(75) - 41, 4 + number(227), 4 + number(184)};
            CHECK(SDL_SetRenderViewport(r, (n % 4) ? &vp : NULL));
            SDL_FRect bounds;
            CHECK(SDL_GetRenderLogicalPresentationRect(r, &bounds));
            CHECK(SDL_GetRenderViewport(r, &vp));
            printf("%d %d %d %d mode %d target %d box %a %a %a %a vp %d %d %d %d",
                   i, n, w, h, (int)mode, (int)target, bounds.x, bounds.y,
                   bounds.w, bounds.h, vp.x, vp.y, vp.w, vp.h);
            float x = (float)(number(740) - 200) * 0.93f;
            float y = (float)(number(530) - 100) * 0.98f;
            coordinates(r, SDL_GetWindowID(window), x, y);
            if (n % 7 == 0) {
                picture(r);
            }
            puts("");
        }
        CHECK(SDL_SetRenderTarget(r, NULL));
        SDL_DestroyTexture(texture);
        SDL_DestroyRenderer(r);
        SDL_DestroyWindow(window);
    }
    SDL_Quit();
    return 0;
}
