// Check the same entry points as SDL_SoftBlit. Crops starting inside a
// byte and the packed alpha exceptions have a separate expanded oracle.
#include "blit_cases.h"

static const SDL_PixelFormat indexed[] = {
    F(INDEX1LSB), F(INDEX1MSB), F(INDEX2LSB), F(INDEX2MSB), F(INDEX4LSB), F(INDEX4MSB), F(INDEX8)
};

static const int flags[] = {
    0, SDL_COPY_COLORKEY, SDL_COPY_BLEND, SDL_COPY_BLEND | SDL_COPY_COLORKEY,
    SDL_COPY_BLEND | SDL_COPY_MODULATE_ALPHA,
    SDL_COPY_BLEND | SDL_COPY_MODULATE_ALPHA | SDL_COPY_COLORKEY,
    SDL_COPY_NEAREST, SDL_COPY_MODULATE_COLOR, SDL_COPY_ADD, SDL_COPY_BLEND_PREMULTIPLIED
};

static void compare(int id, int source, int target, int kind, int variant)
{
    const SDL_PixelFormat format = indexed[source];
    const int bits = SDL_BITSPERPIXEL(format);
    const int bytes = SDL_BYTESPERPIXEL(formats[target]);
    Buffer dst;
    prepare(&dst, target, variant & 1, 0, 0);
    SDL_Surface *d = dst.surface;
    SDL_Surface *s = SDL_CreateSurface(d->w, d->h, format);
    CHECK(s);
    SDL_Palette *pal = SDL_CreateSurfacePalette(s);
    CHECK(pal);
    for (int i = 0; i < pal->ncolors; ++i) {
        Uint32 color = next();
        memcpy(&pal->colors[i], &color, sizeof(color));
    }
    Uint32 lookup[256];
    for (int i = 0; i < 256; ++i) lookup[i] = next();
    for (int i = 0; i < s->pitch * s->h; ++i) ((Uint8 *)s->pixels)[i] = (Uint8)pick(256);
    const int pitch = variant & 2 ? -s->pitch : s->pitch;
    SDL_BlitInfo *info = &s->map.info;
    info->src = (Uint8 *)s->pixels + (pitch < 0 ? (s->h - 1) * s->pitch : 0);
    info->src_w = s->w;
    info->src_h = s->h;
    info->src_pitch = pitch;
    info->src_skip = pitch - s->w;
    info->src_fmt = s->fmt;
    info->src_pal = pal;
    info->dst = dst.start;
    info->dst_w = d->w;
    info->dst_h = d->h;
    info->dst_pitch = dst.pitch;
    info->dst_skip = dst.pitch - bytes * d->w;
    info->dst_fmt = d->fmt;
    info->dst_pal = d->palette;
    info->flags = flags[kind] | (variant & 4 ? SDL_COPY_RLE_DESIRED : 0);
    info->a = (Uint8[]){0, 1, 7, 65, 127, 128, 204, 254, 255, 255, 255, 255}[variant];
    info->colorkey = pick(1 << bits);
    info->table = bytes == 1 && (variant & 1) && (bits < 8 || (flags[kind] & SDL_COPY_COLORKEY)) ?
                  NULL : (Uint8 *)lookup;
    const SDL_BlitFunc fn = bits < 8 ? SDL_CalculateBlit0(s) : SDL_CalculateBlit1(s);
    const bool separate = (bits == 2 || bits == 4) && (flags[kind] & SDL_COPY_BLEND);
    if (fn && !separate) fn(info);
    int record[] = { id, source, target, kind, variant, bits, bytes, s->w, s->h, pitch, dst.pitch,
                     fn != NULL, 0, dst.length };
    CHECK(fwrite(record, 1, sizeof(record), stdout) == sizeof(record));
    CHECK(fwrite(dst.words, 1, dst.length, stdout) == (size_t)dst.length);
    info->table = NULL;
    SDL_DestroySurface(s);
    SDL_DestroySurface(d);
}

int main(void)
{
    int id = 0;
    for (int src = 0; src < 7; ++src)
        for (int dst = 0; dst < 26; ++dst)
            for (int kind = 0; kind < 10; ++kind)
                for (int variant = 0; variant < 12; ++variant)
                    compare(id++, src, dst, kind, variant);
    SDL_Quit();
    return 0;
}
