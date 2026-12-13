// Exercise format selection, clipping, different surface properties and
// repeated copies with a warm mapping, using the real SDL entry points.
#include "blit_cases.h"

static const SDL_BlendMode blends[] = {
    SDL_BLENDMODE_NONE, SDL_BLENDMODE_BLEND, SDL_BLENDMODE_ADD, SDL_BLENDMODE_MOD,
    SDL_BLENDMODE_MUL, SDL_BLENDMODE_BLEND_PREMULTIPLIED, SDL_BLENDMODE_ADD_PREMULTIPLIED
};

static void test(int id, int i, int j, int op)
{
    Buffer src, dst;
    int a = pick(3), b = pick(3);
    prepare(&src, i, 0, a, 0);
    prepare(&dst, j, 0, b, 0);
    SDL_Surface *s = src.surface, *d = dst.surface;
    const SDL_BlendMode mode = blends[id % SDL_arraysize(blends)];
    Uint8 original[sizeof(src.words)];
    memcpy(original, src.words, src.length);
    bool ok;
    SDL_ClearError();
    if (op == 0) {
        ok = SDL_ConvertPixelsAndColorspace(SDL_min(s->w, d->w), SDL_min(s->h, d->h),
                                           s->format, spaces[a], 0, s->pixels, s->pitch,
                                           d->format, spaces[b], 0, d->pixels, d->pitch);
    } else {
        const SDL_Rect clip = { 0, 0, d->w - (d->w > 1), d->h - (d->h > 1) };
        const SDL_Rect target = { -1, -1, d->w + 2, d->h + 2 };
        CHECK(SDL_SetSurfaceClipRect(d, &clip));
        CHECK(SDL_SetSurfaceColorMod(s, 231, 192, 137));
        CHECK(SDL_SetSurfaceAlphaMod(s, 192));
        CHECK(SDL_SetSurfaceBlendMode(s, mode));
        ok = true;
        for (int pass = 0; pass < 2 && ok; ++pass) {
            if (op == 1) ok = SDL_BlitSurface(s, NULL, d, &target);
            else ok = SDL_BlitSurfaceScaled(s, NULL, d, &target, SDL_SCALEMODE_NEAREST);
        }
    }
    const char *error = SDL_GetError();
    CHECK(!memcmp(original, src.words, src.length));
    const int head[] = { id, i, j, (int)mode, op, a, b, s->w, s->h, d->w, d->h,
                         ok, (int)strlen(error), dst.length };
    CHECK(fwrite(head, sizeof(head), 1, stdout) == 1);
    CHECK(fwrite(error, 1, strlen(error), stdout) == strlen(error));
    CHECK(fwrite(dst.words, 1, dst.length, stdout) == (size_t)dst.length);
    SDL_DestroySurface(s);
    SDL_DestroySurface(d);
}

int main(void)
{
    int id = 0;
    for (int op = 0; op < 3; ++op) {
        // ConvertPixels has no palette argument. The surface APIs do.
        const int first = op == 0 ? 1 : 0;
        for (int i = first; i < (int)SDL_arraysize(formats); ++i)
            for (int j = first; j < (int)SDL_arraysize(formats); ++j)
                test(id++, i, j, op);
    }
    SDL_Quit();
    return 0;
}
