// Exercise a selector directly, including fallbacks, pitch signs and guard bytes.
#include "blit_cases.h"

#ifdef CORRECT_REFERENCE
#include "alpha_reference.h"
#endif

static void compare_transfer(int id, int source, int target, int kind, int variant, int flags,
                             SDL_BlitFunc (*select_blit)(SDL_Surface *surface), bool blend)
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
    info->flags = flags | (variant & 4 ? SDL_COPY_RLE_DESIRED : 0);
    info->r = 201;
    info->g = 247;
    info->b = 148;
    info->a = info->flags & SDL_COPY_MODULATE_ALPHA ? pick(255) : 255;
    Uint8 map[256];
    if (blend) {
        // Exercise rounding, transparent skips and the half-opacity paths.
        const int alpha[] = {0, 1, 7, 8, 63, 127, 128, 129, 192, 247, 248, 254, 255};
        if (variant < (int)SDL_arraysize(alpha) && (flags & SDL_COPY_MODULATE_ALPHA)) {
            info->a = (Uint8)alpha[variant];
        }
        if (!target && (variant & 2)) {
            for (int i = 0; i < 256; ++i) map[i] = (Uint8)(i * 59 + 7);
            info->table = map;
        }
    }
    Uint32 key = 0;
    Uint8 *sample = src.start + pick(w) * sb;
    RETRIEVE_RGB_PIXEL(sample, sb, key);
    info->colorkey = key ^ ((variant & 8) ? s->fmt->Amask : 0);
    const SDL_BlitFunc fn = select_blit(s);
    if (fn) {
#ifdef CORRECT_REFERENCE
        if (!corrected_blend(info))
#endif
        {
            fn(info);
        }
    }
    int record[] = { id, source, target, kind, variant, sb, db, w, h, src.pitch, dst.pitch,
                     fn != NULL, 0, dst.length };
    CHECK(fwrite(record, 1, sizeof(record), stdout) == sizeof(record));
    CHECK(fwrite(dst.words, 1, dst.length, stdout) == (size_t)dst.length);
    info->table = NULL;
    SDL_DestroySurface(s);
    SDL_DestroySurface(d);
}
