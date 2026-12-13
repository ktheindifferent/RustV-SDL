// Feed checked slices directly. Invalid lengths, layouts and bit offsets
// must fail before touching the output, including the last row.
#include "rustv_sdl.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "indexed:%d %s\n", __LINE__, #x); exit(1); } } while (0)

int main(void)
{
    uint8_t fmt[32], source[] = { 0x1b, 0xe4, 0x80, 0x42, 0x1b, 0xe4, 0x80 };
    uint8_t colors[] = {0,0,0,255, 1,0,0,255, 2,0,0,255, 3,0,0,255};
    uint8_t actual[68], untouched[68], table[1024];
    memset(untouched, 0x7c, sizeof untouched);
    memcpy(actual, untouched, sizeof actual);
    const uint32_t id = 0x16462004; // RGBA8888
    RustV_View desc = { fmt, sizeof fmt }, src = { source, sizeof source };
    RustV_View pal = { colors, sizeof colors }, map = { table, sizeof table };
    RustV_Buffer dst = { actual, sizeof actual };
    rv_SdlRows from = { { 8, 2, 4 }, false }, to = { { 8, 2, 36 }, false };
    rv_SdlBitmap index = { 2, false, 1 };
    rv_SdlCopy op = { 0, 255, 0 };
    CHECK(rv_sdl_init_format((RustV_Buffer){ fmt, sizeof fmt }, id, rv_sdl_pixel_masks(id)));
    memset(table, 0xef, sizeof table);
    CHECK(!rv_sdl_index_colors(pal, desc, UINT32_MAX, (RustV_Buffer){table, 1023}));
    CHECK(!rv_sdl_index_map(pal, pal, (RustV_Buffer){table, 255}));
    for (unsigned i = 0; i < sizeof table; ++i) CHECK(table[i] == 0xef);
    CHECK(rv_sdl_index_map(pal, pal, (RustV_Buffer){table, 256}));
    for (unsigned i = 0; i < 256; ++i) CHECK(table[i] == (i < 4 ? i : 0));
    CHECK(rv_sdl_index_colors(pal, desc, UINT32_MAX, (RustV_Buffer){table, sizeof table}));
    for (unsigned i = 16; i < sizeof table; ++i) CHECK(table[i] == 0);
#define DRAW() rv_sdl_blit_indexed(src, from, index, pal, map, dst, to, desc, op)
    for (unsigned i = 0; i < sizeof actual; ++i) {
        dst.size = i;
        CHECK(!DRAW());
    }
    dst.size = sizeof actual;
    for (unsigned i = 0; i < sizeof source; ++i) {
        src.size = i;
        CHECK(!DRAW());
    }
    src.size = sizeof source;
    for (unsigned i = 0; i < 16; ++i) {
        map.size = i;
        CHECK(!DRAW());
    }
    map.size = sizeof table;
    for (unsigned i = 0; i < 65; ++i) {
        if (i != 1 && i != 2 && i != 4 && i != 8) {
            index.p_bits = i;
            CHECK(!DRAW());
        }
    }
    index.p_bits = 2;
    index.p_leading = 4;
    CHECK(!DRAW());
    index.p_leading = 1;
    to.p_plane.p_pitch = UINT64_MAX;
    CHECK(!DRAW());
    to.p_plane.p_pitch = 36;
    from.p_plane.p_width = UINT64_MAX;
    CHECK(!DRAW());
    from.p_plane.p_width = 8;
    op.p_flags = 18;
    pal.size--;
    CHECK(!DRAW());
    pal.size++;
    CHECK(!memcmp(actual, untouched, sizeof actual));
    for (int mode = 0; mode <= 1; ++mode) {
        op.p_flags = mode ? 18 : 0;
        CHECK(DRAW());
        const unsigned row[] = { 1, 2, 3, 3, 2, 1, 0, 2 };
        for (int y = 0; y < 2; ++y) {
            for (int x = 0; x < 8; ++x) {
                uint32_t word;
                memcpy(&word, actual + 36 * y + 4 * x, 4);
                CHECK(word == ((row[x] << 24) | 255));
            }
        }
        CHECK(!memcmp(actual + 32, untouched + 32, 4));
    }
    puts("Short tables, incomplete rows, invalid offsets, guard bytes and alpha passed");
    return 0;
}
