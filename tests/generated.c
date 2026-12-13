// Probe the full generated table independently from SDL_CalculateBlit.
// Compare output, padding and the set of accepted format/flag triples.
#include "blit_cases.h"
#ifdef STOCK_AUTO
#include "video/SDL_blit_auto.h"
#else
#include "rustv_sdl.h"
#endif

static const int modes[] = {
    0, SDL_COPY_BLEND, SDL_COPY_BLEND_PREMULTIPLIED, SDL_COPY_ADD, SDL_COPY_ADD_PREMULTIPLIED,
    SDL_COPY_MOD, SDL_COPY_MUL
};

#ifdef STOCK_AUTO
static SDL_BlitFunc choose(SDL_PixelFormat source, SDL_PixelFormat target, int flags)
{
    int check = flags & (SDL_COPY_MODULATE_MASK | SDL_COPY_BLEND_MASK | SDL_COPY_COLORKEY | SDL_COPY_NEAREST);
    for (const SDL_BlitFuncEntry *p = SDL_GeneratedBlitFuncTable; p->func; ++p) {
        if (source == p->src_format && target == p->dst_format && (check & p->flags) == check) {
            CHECK(p->cpu == SDL_CPU_ANY);
            return p->func;
        }
    }
    return NULL;
}
#endif

static void run_case(int id, int i, int j, int k, int v)
{
    Buffer src, dst;
    prepare(&src, i, v & 1, 0, v % 4);
    prepare(&dst, j, v & 2, 0, (v * 3) % 4);
    SDL_Surface *s = src.surface, *d = dst.surface;
    const int flags = (k % 4) | modes[k / 4 % 7] | (k & 4 ? SDL_COPY_RLE_DESIRED : 0) |
                      (k >= 28 ? SDL_COPY_NEAREST : 0) | (k >= 56 ? SDL_COPY_COLORKEY : 0);
    const bool scale = (flags & SDL_COPY_NEAREST) != 0;
    const int w = scale ? s->w : SDL_min(s->w, d->w);
    const int h = scale ? s->h : SDL_min(s->h, d->h);
    const int width = scale ? d->w : w, height = scale ? d->h : h;
    const Uint8 r = (Uint8)pick(256), g = (Uint8)pick(256), b = (Uint8)pick(256);
    const Uint8 a = v == 1 ? 0 : v == 2 ? 255 : (Uint8)pick(256);
#ifdef STOCK_AUTO
    const SDL_BlitFunc fn = choose(s->format, d->format, flags);
    const bool ok = fn != NULL;
    if (ok) {
        SDL_BlitInfo info = {0};
        info.src = src.start;
        info.src_pitch = src.pitch;
        info.src_w = w;
        info.src_h = h;
        info.dst = dst.start;
        info.dst_pitch = dst.pitch;
        info.dst_w = width;
        info.dst_h = height;
        info.r = r;
        info.g = g;
        info.b = b;
        info.a = a;
        info.flags = flags;
        fn(&info);
        CHECK(info.dst_h == -1);
    }
#else
    rv_SdlRows from = {{w, h, abs(src.pitch)}, src.pitch < 0};
    rv_SdlRows to = {{width, height, abs(dst.pitch)}, dst.pitch < 0};
    Uint8 *first = src.start + (src.pitch < 0 ? (h - 1) * src.pitch : 0);
    Uint8 *last = dst.start + (dst.pitch < 0 ? (height - 1) * dst.pitch : 0);
    const RustV_View input = {first, (h - 1) * abs(src.pitch) + w * s->fmt->bytes_per_pixel};
    const RustV_Buffer out = {last, (height - 1) * abs(dst.pitch) + width * d->fmt->bytes_per_pixel};
    const rv_SdlCopy op = {flags, ((Uint32)r << 24) | (g << 16) | (b << 8) | a, 0};
    const bool ok = rv_sdl_generated_mode(s->format, d->format, flags) != 0;
    CHECK(rv_sdl_blit_generated(input, from, s->format, out, to, d->format, op) == ok);
#endif
    const int rec[] = {id, i, j, k, v, flags, a, w, h, width, height, ok, 0, dst.length};
    CHECK(fwrite(rec, 1, sizeof rec, stdout) == sizeof rec);
    CHECK(fwrite(dst.words, 1, dst.length, stdout) == (size_t)dst.length);
    SDL_DestroySurface(s);
    SDL_DestroySurface(d);
}

int main(void)
{
    int id = 0;
    for (int i = 1; i < 26; ++i) {
        for (int j = 0; j < 26; ++j) {
            for (int k = 0; k < 58; ++k) {
                run_case(id++, i, j, k, 0);
                if ((i == 18 || i == 20 || i >= 22) && (j == 18 || j == 20 || j == 22 || j == 24) && k < 56) {
                    for (int v = 1; v < 8; ++v) run_case(id++, i, j, k, v);
                }
            }
        }
    }
    SDL_Quit();
    return 0;
}
