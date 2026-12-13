// Exercise both SDL_BlitInfo fallbacks directly. The test uses the private
// SDL headers only and links against the reference and downstream archives.
#include "blit_cases.h"

static const int modes[] = { 0, SDL_COPY_BLEND, SDL_COPY_ADD, SDL_COPY_MOD, SDL_COPY_MUL,
                             SDL_COPY_BLEND_PREMULTIPLIED, SDL_COPY_ADD_PREMULTIPLIED };

static void run(int id, int i, int j, int mode, int variant)
{
    const bool floating = variant >= 4;
    const int choice = (id / 7) % 5;
    const int source = variant >= 8 ? 0 : floating ? (int)pick(4) : 0;
    const int dest = variant >= 8 ? variant % 2 : floating ? (int)pick(4) : 0;
    Buffer src, dst;
    prepare(&src, i, variant & 1, source, 0);
    prepare(&dst, j, variant & 2, dest, variant >= 8 ? variant - 7 : 0);
    SDL_Surface *s = src.surface, *d = dst.surface;
    if (floating) {
        const char *operators[] = { NULL, "none", "chrome", "*=0.375", "custom" };
        const SDL_PropertiesID sp = SDL_GetSurfaceProperties(s);
        const SDL_PropertiesID dp = SDL_GetSurfaceProperties(d);
        CHECK(SDL_SetFloatProperty(sp, SDL_PROP_SURFACE_HDR_HEADROOM_FLOAT, 6.0f));
        CHECK(SDL_SetFloatProperty(dp, SDL_PROP_SURFACE_HDR_HEADROOM_FLOAT, id % 3 ? 2.0f : 0.0f));
        if (source == 1) CHECK(SDL_SetFloatProperty(sp, SDL_PROP_SURFACE_SDR_WHITE_POINT_FLOAT, 1.5f));
        if (operators[choice]) CHECK(SDL_SetStringProperty(sp, SDL_PROP_SURFACE_TONEMAP_OPERATOR_STRING, operators[choice]));
    }
    SDL_BlitInfo info = { 0 };
    info.src_surface = s; info.dst_surface = d;
    info.src_fmt = s->fmt; info.dst_fmt = d->fmt;
    info.src_pal = s->palette; info.dst_pal = d->palette;
    if (d->palette) {
        info.palette_map = SDL_CreateHashTable(0, false, SDL_HashID, SDL_KeyMatchID, NULL, NULL);
        CHECK(info.palette_map);
    }
    info.src = src.start; info.src_w = s->w; info.src_h = s->h; info.src_pitch = src.pitch;
    info.dst = dst.start; info.dst_w = d->w; info.dst_h = d->h; info.dst_pitch = dst.pitch;
    info.flags = mode | SDL_COPY_NEAREST | (variant & 3);
    if (variant & 2 || (floating && (id % 3) == 0)) {
        info.flags |= SDL_COPY_COLORKEY;
        // Key the first sampled pixel so downscaling also exercises a hit.
        int x = ((s->w << 16) / d->w) >> 17;
        int y = ((s->h << 16) / d->h) >> 17;
        const int n = s->fmt->bytes_per_pixel;
        memcpy(&info.colorkey, src.start + y * src.pitch + x * n, n < 4 ? n : 4);
        if (variant & 1) info.colorkey ^= s->fmt->Amask;
    }
    info.r = pick(256); info.g = pick(256); info.b = pick(256); info.a = pick(256);
    Uint8 snapshot[sizeof(src.words)];
    memcpy(snapshot, src.words, src.length);
    SDL_ClearError();
    if (floating) SDL_Blit_Slow_Float(&info);
    else SDL_Blit_Slow(&info);
    const char *error = SDL_GetError();
    CHECK(!memcmp(snapshot, src.words, src.length));
    CHECK(info.dst_h == -1 && info.dst == dst.start + d->h * dst.pitch);
    CHECK(info.src == src.start && info.src_h == s->h);
    const int head[] = { id, i, j, mode, variant, source, dest, s->w, s->h, d->w, d->h,
                         !*error, (int)strlen(error), dst.length };
    CHECK(fwrite(head, sizeof(head), 1, stdout) == 1);
    CHECK(fwrite(error, 1, strlen(error), stdout) == strlen(error));
    CHECK(fwrite(dst.words, 1, dst.length, stdout) == (size_t)dst.length);
    if (info.palette_map) SDL_DestroyHashTable(info.palette_map);
    SDL_DestroySurface(s);
    SDL_DestroySurface(d);
}

int main(void)
{
    int id = 0;
    for (int v = 0; v < 8; ++v) {
        int count = v < 4 ? INTEGER_FORMATS : (int)SDL_arraysize(formats);
        for (int i = 0; i < count; ++i)
            for (int j = 0; j < count; ++j)
                for (size_t k = 0; k < SDL_arraysize(modes); ++k)
                    run(id++, i, j, modes[k], v);
    }
    // Cover the transition from direct sRGB to a per-copy lookup table.
    for (int v = 8; v < 11; ++v) {
        for (int i = 0; i < INTEGER_FORMATS; ++i)
            for (int j = 0; j < (int)SDL_arraysize(formats); ++j)
                run(id++, i, j, modes[(i + j * 3 + v) % SDL_arraysize(modes)], v);
    }
    SDL_Quit();
    return 0;
}
