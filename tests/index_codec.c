// Independent bit-by-bit reference for the portable sprite format.
#include "rustv_sdl.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "index_codec:%d %s\n", __LINE__, #x); exit(1); } } while (0)
#define READ(p, n) ((RustV_View){p,n})
#define WRITE(p, n) ((RustV_Buffer){p,n})
enum { MAX = 257 * 7 };
static uint8_t indices[MAX], expected[MAX], packed[MAX + 2], raw[MAX + 2], rgba[MAX * 4 + 2];
static uint8_t colors[1024], scratch[2048];
static uint32_t seed = 417;

static unsigned byte(void)
{
    seed = 1664525u * seed + 1013904223u;
    return seed >> 24;
}

static void check_index(int bits, int low, int width, int height)
{
    rv_SdlBitmap spec = {bits, low, 0};
    int count = width * height, stride = (bits * width + 7) / 8, size = stride * height;
    int limit = 1 << bits;
    CHECK(rv_sdl_index_bytes(width, height, spec) == (unsigned)size);
    memset(expected, 0, size);
    for (int i = 0; i < count; ++i) {
        unsigned v = indices[i] = byte() % limit;
        for (int k = 0; k < bits; ++k) {
            int bit = (i % width) * bits + k;
            unsigned value = low ? (v >> k) & 1 : (v >> (bits - k - 1)) & 1;
            expected[(i / width) * stride + bit / 8] |= value << (low ? (bit % 8) : 7 - bit % 8);
        }
    }
    memset(packed, 0x42, size + 2);
    memset(raw, 0x42, count + 2);
    memset(rgba, 0x42, count * 4 + 2);
    RustV_View src = READ(indices, count), data = READ(packed + 1, size), palette = READ(colors, limit * 4);
    CHECK(rv_sdl_pack_indices(src, width, height, spec, WRITE(packed + 1, size)));
    CHECK(!memcmp(expected, packed + 1, size));
    CHECK(packed[0] == 0x42 && packed[size + 1] == 0x42);
    // Emulate imported rows with ones in every unused bit.
    int pad = 8 * stride - bits * width;
    for (int row = 1; row <= height; ++row) {
        packed[row * stride] |= ((1 << pad) - 1) << (low ? (8 - pad) : 0);
    }
    CHECK(rv_sdl_unpack_indices(data, width, height, spec, WRITE(raw + 1, count)));
    CHECK(!memcmp(indices, raw + 1, count) && raw[0] == 0x42 && raw[count + 1] == 0x42);
    CHECK(rv_sdl_expand_indices(data, width, height, spec, palette, WRITE(rgba + 1, count * 4)));
    for (int i = 0; i < count; ++i) {
        CHECK(!memcmp(colors + indices[i] * 4, rgba + 1 + i * 4, 4));
    }
    CHECK(rgba[0] == 0x42 && rgba[4 * count + 1] == 0x42);
    if (width == 257) {
        memset(raw + 1, 0x54, count);
        CHECK(rv_sdl_palette_indices(READ(rgba + 1, count * 4), palette, WRITE(raw + 1, count),
                                     WRITE(scratch, sizeof scratch)));
        CHECK(!memcmp(indices, raw + 1, count));
    }
}

static void rejected(void)
{
    const rv_SdlBitmap spec = {2, false, 0};
    uint8_t src[] = {0,1,0,1,0,4}, bits[] = {0x10,0x1c}, target[24];
    RustV_Buffer dest = WRITE(target, sizeof target);
    memset(target, 0xad, sizeof target);
    CHECK(!rv_sdl_index_bytes(0, 1, spec));
    CHECK(!rv_sdl_index_bytes(3, 0, spec));
    CHECK(!rv_sdl_index_bytes(UINT64_MAX, 2, spec));
    CHECK(!rv_sdl_index_bytes(7, UINT64_MAX, spec));
    CHECK(!rv_sdl_index_bytes(1, 1, ((rv_SdlBitmap){4, true, 1})));
    CHECK(!rv_sdl_index_bytes(1, 1, ((rv_SdlBitmap){3, false, 0})));
    CHECK(!rv_sdl_pack_indices(READ(src, 6), 3, 2, spec, dest));
    src[5] = 3;
    CHECK(!rv_sdl_pack_indices(READ(src, 5), 3, 2, spec, dest));
    CHECK(!rv_sdl_pack_indices(READ(src, 6), 3, 2, spec, WRITE(target, 1)));
    CHECK(!rv_sdl_unpack_indices(READ(bits, 1), 3, 2, spec, dest));
    CHECK(!rv_sdl_unpack_indices(READ(bits, 2), 3, 2, spec, WRITE(target, 5)));
    CHECK(!rv_sdl_expand_indices(READ(bits, 2), 3, 2, spec, READ(colors, 12), dest)); // last index 3
    CHECK(!rv_sdl_expand_indices(READ(bits, 2), 3, 2, spec, READ(colors, 20), dest));
    CHECK(!rv_sdl_expand_indices(READ(bits, 1), 3, 2, spec, READ(colors, 16), dest));
    CHECK(!rv_sdl_expand_indices(READ(bits, 2), 3, 2, spec, READ(colors, 16), WRITE(target, 23)));
    CHECK(!rv_sdl_palette_indices(READ(colors, 7), READ(colors, 8), dest, WRITE(NULL, 0)));
    CHECK(!rv_sdl_palette_indices(READ(colors, 8), READ(colors, 0), dest, WRITE(NULL, 0)));
    CHECK(!rv_sdl_palette_indices(READ(colors, 8), READ(colors, 8), WRITE(target, 1), WRITE(NULL, 0)));
    for (unsigned i = 0; i < sizeof target; ++i) CHECK(target[i] == 0xad);
    bits[1] = 0x13; // unused 3 in row padding is valid with only two colors
    CHECK(rv_sdl_expand_indices(READ(bits, 2), 3, 2, spec, READ(colors, 8), dest));
}

int main(void)
{
    for (int i = 0; i < 256; ++i) {
        colors[4 * i] = i;
        for (int c = 1; c < 4; ++c) colors[4 * i + c] = byte();
    }
    rejected();
    for (int bits = 1; bits <= 8; bits *= 2)
        for (int low = 0; low <= 1; ++low)
            for (int w = 1; w <= 257; ++w)
                for (int h = 1; h <= 7; ++h) check_index(bits, low, w, h);

    // Deliberately retain the same cache across changing palettes.
    uint8_t pixel[] = {12,34,56,128}, pair[] = {12,34,56,126,12,34,56,130};
    for (int i = 0; i < 3; ++i) {
        pair[3] = i == 1 ? 125 : 126;
        CHECK(rv_sdl_palette_indices(READ(pixel, 4), READ(pair, 8), WRITE(raw, 1), WRITE(scratch, sizeof scratch)));
        CHECK(raw[0] == (i == 1));
    }
    puts("14,392 sprite layouts matched bit by bit, including padding, alpha ties, palette swaps and invalid inputs");
    return 0;
}
