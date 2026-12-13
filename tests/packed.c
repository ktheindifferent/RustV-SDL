// Check the packed RGB handlers with a color key taken from the source,
// deliberately nonzero X bits and widths around common vector boundaries.
#include "blit_cases.h"

static const int flags[] = {
    0, SDL_COPY_COLORKEY, SDL_COPY_MODULATE_ALPHA, SDL_COPY_MODULATE_COLOR,
    SDL_COPY_BLEND, SDL_COPY_NEAREST, SDL_COPY_ADD, SDL_COPY_BLEND_PREMULTIPLIED
};

static void compare(int id, int source, int target, int kind, int variant)
{
    Buffer src, dst;
    const int layout = variant % 4;
    prepare(&src, source, variant & 1, 0, layout);
    prepare(&dst, target, variant & 2, 0, layout);
    SDL_Surface *s = src.surface, *d = dst.surface;
    int w = SDL_min(s->w, d->w), h = SDL_min(s->h, d->h);
    const int sb = s->fmt->bytes_per_pixel, db = d->fmt->bytes_per_pixel;
    if (variant & 4) w = SDL_max(1, w - 1);
    if (variant & 8) { w = SDL_min(w, 7); h = SDL_min(h, 3); }
    s->map.identity = source == target;
    SDL_BlitInfo *info = &s->map.info;
    info->src = src.start;
    info->src_w = w;
    info->src_h = h;
    info->src_pitch = src.pitch;
    info->src_skip = src.pitch - sb * w;
    info->src_fmt = s->fmt;
    info->src_pal = s->palette;
    info->dst = dst.start;
    info->dst_w = w;
    info->dst_h = h;
    info->dst_pitch = dst.pitch;
    info->dst_skip = dst.pitch - db * w;
    info->dst_fmt = d->fmt;
    info->dst_pal = d->palette;
    info->flags = flags[kind] | (variant & 4 ? SDL_COPY_RLE_DESIRED : 0);
    info->r = 201;
    info->g = 247;
    info->b = 148;
    info->a = info->flags & SDL_COPY_MODULATE_ALPHA ? pick(255) : 255;
    Uint32 key = 0;
    Uint8 *sample = src.start + pick(w) * sb;
    RETRIEVE_RGB_PIXEL(sample, sb, key);
    info->colorkey = key ^ ((variant & 8) ? s->fmt->Amask : 0);
    const SDL_BlitFunc fn = SDL_CalculateBlitN(s);
    if (fn) fn(info);
    int record[] = { id, source, target, kind, variant, sb, db, w, h, src.pitch, dst.pitch,
                     fn != NULL, 0, dst.length };
    CHECK(fwrite(record, 1, sizeof(record), stdout) == sizeof(record));
    CHECK(fwrite(dst.words, 1, dst.length, stdout) == (size_t)dst.length);
    SDL_DestroySurface(s);
    SDL_DestroySurface(d);
}

int main(void)
{
    int id = 0;
    for (int src = 1; src < 26; ++src)
        for (int dst = 0; dst < 26; ++dst)
            for (int kind = 0; kind < (int)SDL_arraysize(flags); ++kind)
                for (int variant = 0; variant < (kind < 2 ? 16 : 1); ++variant)
                    compare(id++, src, dst, kind, variant);
    SDL_Quit();
    return 0;
}
