// Compare a clipped RustV draw with the corresponding part of a complete
// SDL_Blit_Slow result. The reference runs in the same process.
#include "blit_cases.h"
#include "rustv_sdl.h"

static RustV_View format(SDL_Surface *s)
{
    const RustV_View view = {(const Uint8 *)s->fmt, sizeof(*s->fmt)};
    return view;
}

static RustV_View palette(SDL_Surface *s)
{
    const SDL_Palette *p = s->palette;
    const RustV_View view = {(const Uint8 *)(p ? p->colors : NULL),
                             p ? p->ncolors * sizeof(SDL_Color) : 0};
    return view;
}

static void compare(int i, int j, int mode, int direction)
{
    Buffer src, dst;
    prepare(&src, i, direction & 1, 0, 0);
    prepare(&dst, j, direction & 2, 0, 3);
    Uint8 actual[sizeof(dst.words)], expected[sizeof(dst.words)];
    Uint8 untouched[sizeof(dst.words)];
    memcpy(untouched, dst.words, dst.length);
    memcpy(actual, dst.words, dst.length);
    memcpy(expected, actual, dst.length);
    SDL_Surface *s = src.surface, *d = dst.surface;

    SDL_BlitInfo info = {0};
    info.src_surface = s; info.dst_surface = d;
    info.src_fmt = s->fmt; info.dst_fmt = d->fmt;
    info.src_pal = s->palette; info.dst_pal = d->palette;
    if (d->palette) {
        info.palette_map = SDL_CreateHashTable(0, false, SDL_HashID, SDL_KeyMatchID, NULL, NULL);
        CHECK(info.palette_map);
    }
    info.src = src.start; info.src_w = s->w; info.src_h = s->h; info.src_pitch = src.pitch;
    info.dst = dst.start; info.dst_w = d->w; info.dst_h = d->h; info.dst_pitch = dst.pitch;
    info.flags = mode | SDL_COPY_NEAREST | direction;
    if (direction & 1) {
        info.flags |= SDL_COPY_COLORKEY;
        memcpy(&info.colorkey, src.start, s->fmt->bytes_per_pixel);
    }
    info.r = pick(256); info.g = pick(256); info.b = pick(256); info.a = pick(256);
    const Uint32 tint = ((Uint32)info.r << 24) | (info.g << 16) | (info.b << 8) | info.a;
    const rv_SdlCopy op = {info.flags, tint, info.colorkey};
    SDL_Blit_Slow(&info);

    const int x = pick(d->w), y = pick(d->h);
    const int w = 1 + pick(d->w - x), h = 1 + pick(d->h - y);
    const int pitch = d->pitch, bpp = d->fmt->bytes_per_pixel;
    const int start = (1 + (dst.pitch < 0 ? d->h - y - h : y)) * pitch + x * bpp;
    for (int k = 0; k < h; ++k) {
        const int offset = start + k * pitch;
        memcpy(expected + offset, (Uint8 *)dst.words + offset, w * bpp);
    }
    const RustV_View input = {s->pixels, (s->h - 1) * s->pitch + s->w * s->fmt->bytes_per_pixel};
    const RustV_Buffer output = {actual + start, (h - 1) * pitch + w * bpp};
    const rv_SdlRows from = {{s->w, s->h, s->pitch}, src.pitch < 0};
    const rv_SdlRows to = {{w, h, pitch}, dst.pitch < 0};
    const rv_SdlBlitWindow window = {d->w, d->h, x, y};
    Uint8 data[2048];
    const RustV_Buffer cache = {data, sizeof(data)};
    const rv_SdlBlitWindow bad[] = {{0, d->h, x, y}, {d->w, d->h, UINT64_MAX, y},
                                    {d->w, d->h, x, d->h - h + 1}, {UINT64_MAX, 1, 0, 0}};
    for (size_t k = 0; k < SDL_arraysize(bad); ++k) {
        CHECK(!rv_sdl_blit_window(input, from, format(s), palette(s), output, to, format(d),
                                  palette(d), op, cache, bad[k]));
        CHECK(!memcmp(untouched, actual, dst.length));
    }
    CHECK(rv_sdl_blit_window(input, from, format(s), palette(s), output, to, format(d),
                             palette(d), op, cache, window));
    if (memcmp(actual, expected, dst.length)) {
        fprintf(stderr, "Mismatch %d -> %d mode %d direction %d at %d,%d %dx%d\n",
                i, j, mode, direction, x, y, w, h);
        exit(1);
    }
    if (info.palette_map) SDL_DestroyHashTable(info.palette_map);
    SDL_DestroySurface(s);
    SDL_DestroySurface(d);
}

int main(void)
{
    const int modes[] = {0, SDL_COPY_BLEND, SDL_COPY_ADD, SDL_COPY_MOD, SDL_COPY_MUL,
                         SDL_COPY_BLEND_PREMULTIPLIED, SDL_COPY_ADD_PREMULTIPLIED};
    int count = 0;
    for (int direction = 0; direction < 4; ++direction)
        for (int i = 0; i < INTEGER_FORMATS; ++i)
            for (int j = 0; j < INTEGER_FORMATS; ++j)
                for (size_t k = 0; k < SDL_arraysize(modes); ++k) {
                    compare(i, j, modes[k], direction);
                    ++count;
                }
    SDL_Quit();
    printf("%d clipped copies match their full-size SDL references\n", count);
    return 0;
}
