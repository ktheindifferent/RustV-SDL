// Exercise the public RLE request, not only the raw encoder. Verify
// cached blits, clipping, locks and re-encoding after a source edit.
#include "blit_cases.h"

static const Uint8 opacity[] = {255, 0, 1, 127, 128, 129, 254};
static const int widths[] = {1, 3, 5, 7, 8, 17, 32, 61, 255, 256, 257, 519};
static const Uint8 alphas[] = {0, 1, 7, 8, 63, 124, 127, 128, 129, 192, 248, 254, 255};

static Uint32 paint(SDL_Surface *s, int x, int y, bool key, Uint32 clear)
{
    const int group = y % 7;
    if (group == 0 || y >= s->h - 1) return clear;
    if (key && ((group == 2 && x % 2 == 1) || (group > 2 && pick(3) == 0))) return clear;
    if (s->format == F(INDEX8)) return 1 + pick(255);
    const Uint8 a = key || group == 1 ? 255 : group == 2 ? (x % 2 ? 255 : 127) :
                    group == 3 ? 86 : alphas[pick(SDL_arraysize(alphas))];
    const Uint8 r = (Uint8)next();
    const Uint8 g = (Uint8)(next() >> 8);
    const Uint8 b = (Uint8)(next() >> 16);
    return SDL_MapRGBA(s->fmt, NULL, r, g, b, a);
}

static void run(int id, int i, int j, int kind, int v, int w)
{
    const bool key = kind >= 0;
    const int h = w > 1000 ? 5 : 6 + pick(11);
    const int sbytes = SDL_BYTESPERPIXEL(formats[i]);
    const int dbytes = SDL_BYTESPERPIXEL(formats[j]);
    const int sp = ((w * sbytes + 3) & ~3) + 8;
    const int dp = (((w + 2) * dbytes + 3) & ~3) + 12;
    const int size = dp * (h + 4);
    Uint8 *memory = calloc(h, sp), *target = malloc(size);
    CHECK(memory && target);
    SDL_Surface *s = v & 1 ? SDL_CreateSurfaceFrom(w, h, formats[i], memory, sp)
                           : SDL_CreateSurface(w, h, formats[i]);
    SDL_Surface *d = SDL_CreateSurfaceFrom(w + 2, h + 2, formats[j], target + dp, dp);
    CHECK(s && d);
    if (i == 0) CHECK(SDL_CreateSurfacePalette(s));
    if (j == 0) {
        if (i == 0) CHECK(SDL_SetSurfacePalette(d, s->palette));
        else CHECK(SDL_CreateSurfacePalette(d));
    }
    const Uint32 clear = i == 0 ? 0 : SDL_MapRGBA(s->fmt, NULL, 15, 76, 119, 0);
    for (int y = 0; y < h; ++y) {
        Uint8 *row = (Uint8 *)s->pixels + s->pitch * y;
        for (int x = 0; x < w; ++x) {
            const Uint32 value = paint(s, x, y, key, clear);
            const int shift = SDL_BYTEORDER == SDL_BIG_ENDIAN ? 4 - sbytes : 0;
            memcpy(row + sbytes * x, (const Uint8 *)&value + shift, sbytes);
        }
    }
    CHECK(SDL_SetSurfaceRLE(s, true));
    CHECK(SDL_SetSurfaceBlendMode(s, key ? SDL_BLENDMODE_NONE : SDL_BLENDMODE_BLEND));
    if (key) {
        CHECK(SDL_SetSurfaceColorKey(s, true, clear));
        CHECK(SDL_SetSurfaceAlphaMod(s, opacity[kind]));
    }
    const size_t bytes = (size_t)s->pitch * h;
    Uint8 *original = malloc(bytes);
    CHECK(original);
    memcpy(original, s->pixels, bytes);
    int active = 0, must_lock = 0, had_pixels = 0;
    SDL_ClearError();
    bool ok = true;
    for (int step = 0; step < 3; ++step) {
        memset(target, 0xa7, size);
        for (int y = 1; y <= h; ++y)
            for (int x = 0; x < w * dbytes; ++x) target[dp * (y + 1) + x + dbytes] = (Uint8)pick(256);
        const int x = step == 0 ? 0 : step == 1 ? w / 4 : w - 1;
        const int y = step == 0 ? 0 : step == 1 ? 1 : h - 3;
        const SDL_Rect crop = {x, y, step == 1 ? w - 2 * x : w - x, h - y};
        const SDL_Rect dest = {1, 1, crop.w, crop.h};
        ok = ok && SDL_BlitSurface(s, &crop, d, &dest);
        if (s->internal_flags & SDL_INTERNAL_SURFACE_RLEACCEL) active |= 1 << step;
        if (SDL_MUSTLOCK(s)) must_lock |= 1 << step;
        if (s->pixels) had_pixels |= 1 << step;
        const char *error = SDL_GetError();
        const int rec[] = {3 * id + step, i, j, kind, v, w, h, active, must_lock, had_pixels,
                           s->map.info.flags, ok, (int)strlen(error), size};
        CHECK(fwrite(rec, 1, sizeof rec, stdout) == sizeof rec);
        CHECK(fwrite(error, 1, strlen(error), stdout) == strlen(error));
        CHECK(fwrite(target, 1, size, stdout) == (size_t)size);
        if (step == 1) {
            CHECK(SDL_LockSurface(s));
            CHECK(s->pixels && !memcmp(s->pixels, original, bytes));
            CHECK(!(s->internal_flags & SDL_INTERNAL_SURFACE_RLEACCEL));
            Uint8 *p = (Uint8 *)s->pixels + (h - 2) * s->pitch + (w - 1) * sbytes;
            for (int k = 0; k < sbytes; ++k) p[k] ^= (Uint8)(31 + k);
            memcpy(original, s->pixels, bytes);
            SDL_UnlockSurface(s);
        }
    }
    CHECK(SDL_LockSurface(s));
    CHECK(!memcmp(s->pixels, original, bytes));
    SDL_UnlockSurface(s);
    SDL_DestroySurface(s);
    SDL_DestroySurface(d);
    free(original);
    free(memory);
    free(target);
}

int main(void)
{
    int id = 0;
    for (int i = 0; i < 26; ++i)
        for (int k = 0; k < (int)SDL_arraysize(opacity); ++k)
            for (int v = 0; v < (int)SDL_arraysize(widths); ++v) run(id++, i, i, k, v, widths[v]);
    for (int i = 22; i < 26; ++i)
        for (int j = 0; j < 26; ++j)
            for (int v = 0; v < (int)SDL_arraysize(widths); ++v) run(id++, i, j, -1, v, widths[v]);
    run(id++, 18, 18, 0, 0, 65539);
    run(id++, 24, 14, -1, 1, 65539);
    run(id++, 22, 22, -1, 0, 65539);
    SDL_Quit();
    return 0;
}
