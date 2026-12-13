// Compare the public SDL surface route against the same colors expanded
// to INDEX8 by the test. For sub-byte alpha SDL uses surface opacity.
#include "blit_cases.h"

static const SDL_PixelFormat sources[] = {
    F(INDEX1LSB), F(INDEX1MSB), F(INDEX2LSB), F(INDEX2MSB), F(INDEX4LSB), F(INDEX4MSB)
};

static void one(int id, int source, int target, int first, int mode, int variant)
{
    const Uint32 format = sources[source];
    const unsigned bits = SDL_BITSPERPIXEL(format);
    const int n = 1 << bits;
    const bool key = (mode & 1) != 0, blend = (mode & 2) != 0;
    const int offset = first + 8 / bits;
    Buffer dst;
    prepare(&dst, target, 0, 0, variant == 0 ? 3 : 0);
    SDL_Surface *d = dst.surface;
    const int w = d->w + offset + 3;
    const int h = d->h + 2;
    const int pitch = (w + 11) & ~3;
    Uint8 data[2048];
    // Keep the crop offset independent of the row stride. The reference
    // reads one byte per index while the fork reads the packed source.
    CHECK(h * pitch <= (int)sizeof(data));
    memset(data, 0, sizeof(data));
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const Uint8 value = (Uint8)pick(n);
#ifdef EXPAND_INDICES
            data[y * pitch + x] = value;
#else
            const int bit = x * bits;
            const int shift = source & 1 ? (int)(8 - bits - (bit % 8)) : bit % 8;
            data[y * pitch + bit / 8] |= (Uint8)(value << shift);
#endif
        }
    }
#ifdef EXPAND_INDICES
    SDL_Surface *s = SDL_CreateSurfaceFrom(w, h, F(INDEX8), data, pitch);
#else
    SDL_Surface *s = SDL_CreateSurfaceFrom(w, h, format, data, pitch);
#endif
    CHECK(s);
    SDL_Palette *pal = SDL_CreateSurfacePalette(s);
    CHECK(pal);
    SDL_Color colors[256];
    for (int i = 0; i < n; ++i) {
        const Uint32 rgba = next();
        memcpy(&colors[i], &rgba, 4);
        if (blend) colors[i].a = 255;
    }
    CHECK(SDL_SetPaletteColors(pal, colors, 0, n));
    CHECK(SDL_SetSurfaceBlendMode(s, blend ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_NONE));
    if (blend) CHECK(SDL_SetSurfaceAlphaMod(s, (Uint8[]){0, 1, 63, 127, 128, 254}[variant]));
    if (key) CHECK(SDL_SetSurfaceColorKey(s, true, pick(n)));
    const SDL_Rect area = { offset, 1, d->w, d->h };
    CHECK(SDL_BlitSurface(s, &area, d, NULL));
    if (variant & 1) {
        // A color edit must invalidate an already populated lookup table.
        colors[0].g ^= 0x91;
        CHECK(SDL_SetPaletteColors(pal, colors, 0, 1));
        CHECK(SDL_BlitSurface(s, &area, d, NULL));
    }
    int record[] = { id, source, target, first, mode, variant, d->w, d->h, offset, pitch,
                     dst.pitch, 1, 0, dst.length };
    CHECK(fwrite(record, 1, sizeof(record), stdout) == sizeof(record));
    CHECK(fwrite(dst.words, 1, dst.length, stdout) == (size_t)dst.length);
    SDL_DestroySurface(s);
    SDL_DestroySurface(d);
}

int main(void)
{
    int id = 0;
    for (int source = 0; source < 6; ++source)
        for (int first = 0; first < 8 / (int)SDL_BITSPERPIXEL(sources[source]); ++first)
            for (int target = 0; target < 26; ++target)
                for (int mode = 0; mode < (target < 2 ? 2 : 4); ++mode)
                    for (int v = 0; v < 6; ++v)
                        one(id++, source, target, first, mode, v);
    SDL_Quit();
    return 0;
}
