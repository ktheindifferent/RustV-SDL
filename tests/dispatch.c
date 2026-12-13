// Exercise SDL's normal mapping, locks, cropped addresses and a second
// transfer through the cached function pointer in the same surface pair.
#include "blit_cases.h"
#include "video/SDL_pixels_c.h"

static const int blends[] = {
    0, SDL_COPY_BLEND, SDL_COPY_BLEND_PREMULTIPLIED, SDL_COPY_ADD,
    SDL_COPY_ADD_PREMULTIPLIED, SDL_COPY_MOD, SDL_COPY_MUL
};

static void emit(int id, int i, int j, int k, int flags, SDL_Rect crop, SDL_Rect target, bool ok, Buffer *dst)
{
    const char *error = SDL_GetError();
    const int rec[] = { id, i, j, k, flags, crop.x, crop.y, crop.w, crop.h, target.w, target.h,
                        ok, (int)strlen(error), dst->length };
    CHECK(fwrite(rec, 1, sizeof rec, stdout) == sizeof rec);
    CHECK(fwrite(error, 1, strlen(error), stdout) == strlen(error));
    CHECK(fwrite(dst->words, 1, dst->length, stdout) == (size_t)dst->length);
}

static void transfer(int id, int i, int j, int k)
{
    Buffer src, dst;
    prepare(&src, i, 0, 0, 0);
    prepare(&dst, j, 0, 0, 0);
    SDL_Surface *s = src.surface, *d = dst.surface;
    const int key[] = {SDL_COPY_COLORKEY, SDL_COPY_COLORKEY | SDL_COPY_BLEND,
                       SDL_COPY_COLORKEY | SDL_COPY_MODULATE_COLOR};
    const int flags = k >= 56 ? key[k - 56] :
                      (k % 4) | blends[k / 4 % 7] | (k >= 28 ? SDL_COPY_NEAREST : 0);
    const int w = SDL_min(s->w, d->w), h = SDL_min(s->h, d->h);
    SDL_Rect crop = {pick(w), pick(h), 0, 0};
    crop.w = (flags & SDL_COPY_NEAREST ? s->w : w) - crop.x;
    crop.h = (flags & SDL_COPY_NEAREST ? s->h : h) - crop.y;
    SDL_Rect to = {0, 0, flags & SDL_COPY_NEAREST ? d->w : crop.w,
                         flags & SDL_COPY_NEAREST ? d->h : crop.h};
    to.x = d->w - to.w;
    to.y = d->h - to.h;
    SDL_BlitInfo *info = &s->map.info;
    info->flags = flags;
    info->r = flags & 1 ? 148 : 255;
    info->g = flags & 1 ? 250 : 255;
    info->b = flags & 1 ? 29 : 255;
    info->a = flags & 2 ? (Uint8)pick(255) : 255;
    Uint32 word;
    const int bytes = s->fmt->bytes_per_pixel;
    Uint8 *sample = src.start + crop.y * src.pitch + crop.x * bytes;
    RETRIEVE_RGB_PIXEL(sample, bytes, word);
    info->colorkey = word;
    Uint8 original[sizeof(src.words)];
    memcpy(original, src.words, src.length);
    SDL_ClearError();
    bool ok = SDL_MapSurface(s, d);
    if (ok) {
        ok = s->map.blit(s, &crop, d, &to);
        // Reuse the same map at a different offset.
        if (ok) {
            const SDL_Rect second = {0, 0, crop.w, crop.h};
            const SDL_Rect output = {0, 0, to.w, to.h};
            ok = s->map.blit(s, &second, d, &output);
        }
    }
    CHECK(!memcmp(original, src.words, src.length));
    emit(id, i, j, k, flags, crop, to, ok, &dst);
    SDL_DestroySurface(s);
    SDL_DestroySurface(d);
}

static void compressed(int id, int i, int j, int k)
{
    Buffer src, dst;
    prepare(&src, i, 0, 0, 1);
    prepare(&dst, j, 0, 0, 2);
    SDL_Surface *s = src.surface, *d = dst.surface;
    const bool key = (k & 1) != 0;
    CHECK(SDL_SetSurfaceRLE(s, true));
    CHECK(SDL_SetSurfaceBlendMode(s, key ? SDL_BLENDMODE_NONE : SDL_BLENDMODE_BLEND));
    if (key) CHECK(SDL_SetSurfaceColorKey(s, true, ((const Uint32 *)src.start)[0]));
    if (k & 2) CHECK(SDL_SetSurfaceColorMod(s, 241, 250, 133));
    SDL_ClearError();
    const SDL_Rect crop = {0, 0, 13, 14}, to = {2, 1, 13, 14};
    bool ok = SDL_BlitSurface(s, &crop, d, &to);
    int accelerated = (s->internal_flags & SDL_INTERNAL_SURFACE_RLEACCEL) != 0;
    if (ok) ok = SDL_BlitSurface(s, &crop, d, &to);
    emit(id, i, j, 60 + k, accelerated, crop, to, ok, &dst);
    SDL_DestroySurface(s);
    SDL_DestroySurface(d);
}

int main(void)
{
    int id = 0;
    for (int i = 0; i < INTEGER_FORMATS; ++i)
        for (int j = 0; j < INTEGER_FORMATS; ++j)
            for (int k = 0; k < 59; ++k) transfer(id++, i, j, k);
    for (int i = 18; i < 26; ++i)
        for (int j = 18; j < 26; ++j)
            for (int k = 0; k < 4; ++k) compressed(id++, i, j, k);
    SDL_Quit();
    return 0;
}
