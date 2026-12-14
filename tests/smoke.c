// Link the same static library consumed by LanternEngine, including an
// internal display-span function absent from the public dynamic API.
#include <SDL3/SDL.h>
#include <stdio.h>

extern bool SDL_GetSpanEnclosingRect(int, int, int, const SDL_Rect *, SDL_Rect *);
extern SDL_BlendOperation SDL_GetBlendModeColorOperation(SDL_BlendMode);
extern SDL_BlendOperation SDL_GetBlendModeAlphaOperation(SDL_BlendMode);
extern SDL_BlendFactor SDL_GetBlendModeSrcColorFactor(SDL_BlendMode);
extern SDL_BlendFactor SDL_GetBlendModeDstColorFactor(SDL_BlendMode);
extern SDL_BlendFactor SDL_GetBlendModeSrcAlphaFactor(SDL_BlendMode);
extern SDL_BlendFactor SDL_GetBlendModeDstAlphaFactor(SDL_BlendMode);

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s failed at %s, line %d. %s\n", #condition, __FILE__, __LINE__, SDL_GetError()); \
        return 1; \
    } \
} while (0)

int main(void)
{
    SDL_Rect dirty[] = {{1, 4, 10, 5}, {1, 6, 20, 11}, {0, 13, 2, 17}};
    SDL_Rect span = {0, 0, 0, 0};
    CHECK(SDL_GetSpanEnclosingRect(240, 20, 3, dirty, &span));
    CHECK(span.x == 0 && span.w == 240 && span.y == 4 && span.h == 16);
    dirty[0].y = -9;
    CHECK(!SDL_GetSpanEnclosingRect(240, 20, 1, dirty, &span));
    CHECK(span.y == 4 && span.h == 16);
    CHECK(SDL_GetSpanEnclosingRect(240, 20, 2, dirty, &span));
    CHECK(span.y == 0 && span.h == 17);
    CHECK(!SDL_GetSpanEnclosingRect(240, 20, 0, dirty, &span));
    Sint16 samples[] = {-32768, 32767, -2, 42};
    CHECK(SDL_MixAudio((Uint8 *)samples, (const Uint8 *)samples, SDL_AUDIO_S16, sizeof(samples) - 1, 0.5f));
    CHECK(samples[0] == -32768 && samples[1] == 32767 && samples[2] == -3 && samples[3] == 42);
    float mix[] = {0.125f, -1.0f, 0.5f};
    CHECK(SDL_MixAudio((Uint8 *)mix, (const Uint8 *)mix, SDL_AUDIO_F32, sizeof(mix), 0.5f));
    CHECK(mix[0] == 0.1875f && mix[1] == -1.0f && mix[2] == 0.75f);

    // Exercise every valid factor pair and operation, including the
    // seven short public aliases, through the internal field decoders.
    for (unsigned color = 0; color < 500; ++color) {
        for (unsigned alpha = 0; alpha < 500; ++alpha) {
            SDL_BlendMode mode = SDL_ComposeCustomBlendMode(
                (SDL_BlendFactor)(color % 10 + 1), (SDL_BlendFactor)(color / 10 % 10 + 1),
                (SDL_BlendOperation)(color / 100 + 1),
                (SDL_BlendFactor)(alpha % 10 + 1), (SDL_BlendFactor)(alpha / 10 % 10 + 1),
                (SDL_BlendOperation)(alpha / 100 + 1));
            CHECK(SDL_GetBlendModeColorOperation(mode) == color / 100 + 1);
            CHECK(SDL_GetBlendModeAlphaOperation(mode) == alpha / 100 + 1);
            CHECK(SDL_GetBlendModeSrcColorFactor(mode) == color % 10 + 1);
            CHECK(SDL_GetBlendModeDstColorFactor(mode) == color / 10 % 10 + 1);
            CHECK(SDL_GetBlendModeSrcAlphaFactor(mode) == alpha % 10 + 1);
            CHECK(SDL_GetBlendModeDstAlphaFactor(mode) == alpha / 10 % 10 + 1);
        }
    }
    CHECK(SDL_Init(SDL_INIT_VIDEO));
    SDL_Window *window = SDL_CreateWindow("RustV-SDL", 240, 160, 0);
    CHECK(window);
    SDL_Renderer *renderer = SDL_CreateRenderer(window, "software");
    CHECK(renderer);
    CHECK(SDL_SetRenderLogicalPresentation(renderer, 100, 80, SDL_LOGICAL_PRESENTATION_LETTERBOX));
    CHECK(SDL_SetRenderDrawColor(renderer, 16, 32, 48, 255));
    CHECK(SDL_RenderClear(renderer));
    SDL_FRect a = {10, 20, 70, 40}, b = {30, 25, 90, 50}, fill;
    CHECK(SDL_GetRectIntersectionFloat(&a, &b, &fill));
    CHECK(fill.x == 30 && fill.y == 25 && fill.w == 50 && fill.h == 35);
    CHECK(SDL_SetRenderDrawColor(renderer, 140, 211, 88, 255));
    CHECK(SDL_RenderFillRect(renderer, &fill));
    SDL_Surface *screen = SDL_RenderReadPixels(renderer, NULL);
    CHECK(screen);
    Uint8 r, g, blue, alpha;
    // A compositor may maximize the window or scale its backing store.
    // Sample the fill and the background in presentation coordinates.
    SDL_FRect presentation;
    CHECK(SDL_GetRenderLogicalPresentationRect(renderer, &presentation));
    int center = (int)(presentation.x + presentation.w * 0.5f);
    CHECK(SDL_ReadSurfacePixel(screen, center, (int)(presentation.y + presentation.h * 0.5f),
                               &r, &g, &blue, &alpha));
    CHECK(r == 140 && g == 211 && blue == 88);
    CHECK(SDL_ReadSurfacePixel(screen, center, (int)(presentation.y + presentation.h * 0.125f),
                               &r, &g, &blue, &alpha));
    CHECK(r == 16 && g == 32 && blue == 48);
    SDL_DestroySurface(screen);
    CHECK(SDL_RenderPresent(renderer));
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    puts("RustV-SDL static renderer and display span passed");
    return 0;
}
