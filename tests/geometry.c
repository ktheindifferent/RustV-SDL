// Compare complete draw queues through the public software renderer. The
// first probe also checks the shared-edge rule independently of the reference.
#include <SDL3/SDL.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%d: %s (%s)\n", __LINE__, #c, SDL_GetError()); exit(1); } } while (0)
static Uint32 seed = 0x820dda34;

static int pick(int n)
{
    seed = seed * 1664525u + 1013904223u;
    return (int)((seed >> 5) % n);
}

static float fraction(void)
{
    return (float)pick(257) / 256.0f;
}

static void shared_edge(SDL_Renderer *r, SDL_Surface *s)
{
    const SDL_FColor ink = {1.0f, 0.45f, 0.25f, 0.5f};
    SDL_Vertex v[] = {
        {{4, 4}, ink, {0, 0}}, {{18, 4}, ink, {0, 0}},
        {{18, 18}, ink, {0, 0}}, {{4, 18}, ink, {0, 0}}
    };
    const int a[] = {0, 1, 2}, b[] = {3, 2, 0};
    CHECK(SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND));
    CHECK(SDL_SetRenderDrawColor(r, 0, 0, 0, 255));
    CHECK(SDL_RenderClear(r));
    CHECK(SDL_RenderGeometry(r, NULL, v, 4, a, 3));
    CHECK(SDL_RenderGeometry(r, NULL, v, 4, b, 3));
    CHECK(SDL_FlushRenderer(r));
    const Uint8 *p = s->pixels;
    const Uint8 *inside = p + 7 * s->pitch + 9 * 4;
    CHECK(inside[0] >= 125 && inside[0] <= 129);
    for (int y = 0; y < s->h; ++y) {
        for (int x = 0; x < s->w; ++x) {
            const bool filled = x >= 4 && x < 18 && y >= 4 && y < 18;
            CHECK(!memcmp(p + y * s->pitch + x * 4, filled ? inside : p, 4));
        }
    }
}

static const SDL_BlendMode modes[] = {
    SDL_BLENDMODE_NONE, SDL_BLENDMODE_BLEND, SDL_BLENDMODE_ADD, SDL_BLENDMODE_MOD, SDL_BLENDMODE_MUL
};

int main(int argc, char **argv)
{
    CHECK(argc == 2);
    const int count = atoi(argv[1]);
    CHECK(SDL_Init(SDL_INIT_VIDEO));
    SDL_Surface *target = SDL_CreateSurface(68, 45, SDL_PIXELFORMAT_RGBA32);
    CHECK(target);
    SDL_Renderer *r = SDL_CreateSoftwareRenderer(target);
    CHECK(r);
    SDL_Texture *texture = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, 17, 13);
    CHECK(texture);
    Uint8 pixels[17 * 13 * 4];
    for (size_t i = 0; i < sizeof(pixels); i++) pixels[i] = (Uint8)pick(256);
    CHECK(SDL_UpdateTexture(texture, NULL, pixels, 17 * 4));
    shared_edge(r, target);
    for (int i = 0; i < count; ++i) {
        SDL_Texture *stamp = (i & 1) ? texture : NULL;
        const SDL_BlendMode blend = modes[pick(SDL_arraysize(modes))];
        const SDL_Rect clip = {pick(30), pick(12), 20 + pick(36), 20 + pick(23)};
        CHECK(SDL_SetRenderClipRect(r, (i % 3) ? &clip : NULL));
        CHECK(SDL_SetRenderDrawColor(r, 38, 49, 52, 220));
        CHECK(SDL_RenderClear(r));
        CHECK(SDL_SetRenderDrawBlendMode(r, blend));
        CHECK(SDL_SetTextureBlendMode(texture, blend));
        const bool tile_u = i % 3 == 0, tile_v = i % 5 == 0;
        CHECK(SDL_SetRenderTextureAddressMode(r, tile_u ? SDL_TEXTURE_ADDRESS_WRAP : SDL_TEXTURE_ADDRESS_CLAMP,
                                             tile_v ? SDL_TEXTURE_ADDRESS_WRAP : SDL_TEXTURE_ADDRESS_CLAMP));
        SDL_Vertex vertices[7];
        for (int j = 0; j < 7; j++) {
            SDL_Vertex *v = vertices + j;
            v->position.x = 94.5f * fraction() - 12.0f;
            v->position.y = 70.5f * fraction() - 13.0f;
            v->tex_coord.x = tile_u ? 4.0f * fraction() - 2.0f : fraction();
            v->tex_coord.y = tile_v ? 4.0f * fraction() - 2.0f : fraction();
            v->color.r = fraction();
            v->color.g = fraction();
            v->color.b = fraction();
            v->color.a = fraction();
            if (i % 4 <= 1) {
                v->color.r = v->color.g = v->color.b = v->color.a = 1.0f;
            }
        }
        const int order[] = {0, 1, 2, 2, 3, 4, 4, 5, 6, 6, 1, 0};
        CHECK(SDL_RenderGeometry(r, stamp, vertices, 7, order, SDL_arraysize(order)));
        CHECK(SDL_FlushRenderer(r));
        Uint64 hash = UINT64_C(14695981039346656037);
        for (int y = 0; y < target->h; y++) {
            const Uint8 *row = (const Uint8 *)target->pixels + y * target->pitch;
            for (int j = 0; j < target->w * 4; j++) hash = (hash ^ row[j]) * UINT64_C(1099511628211);
        }
        printf("%d %d image %016" PRIx64 "\n", i, (int)blend, (uint64_t)hash);
    }
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(r);
    SDL_DestroySurface(target);
    SDL_Quit();
    return 0;
}
