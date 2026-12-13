// Verify the raw RustV entry point independently of SDL's dispatcher.
#include "rustv_sdl.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "packed:%d %s\n", __LINE__, #x); exit(1); } } while (0)

int main(void)
{
    enum { W = 6, H = 3, BYTES = W * 4, PITCH = BYTES + 3, SIZE = 2 * PITCH + BYTES };
    uint8_t sf[32], df[32], src[SIZE + 2], dst[SIZE + 2], guard[SIZE + 2];
    const uint32_t a = 0x16362004, b = 0x16762004; // ARGB8888 to ABGR8888
    CHECK(rv_sdl_init_format((RustV_Buffer){sf, sizeof sf}, a, rv_sdl_pixel_masks(a)));
    CHECK(rv_sdl_init_format((RustV_Buffer){df, sizeof df}, b, rv_sdl_pixel_masks(b)));
    CHECK(rv_sdl_packed_mode(32, 0x7000));
    CHECK(rv_sdl_packed_mode(16, 0x7400));
    CHECK(!rv_sdl_packed_mode(4, 1024));
    CHECK(!rv_sdl_packed_mode(8, 0));
    CHECK(!rv_sdl_packed_mode(32, 16));
    CHECK(!rv_sdl_packed_mode(16, UINT64_MAX));
    const RustV_View first = {sf, sizeof sf}, last = {df, sizeof df};
    RustV_View input = {src + 1, SIZE};
    RustV_Buffer output = {dst + 1, SIZE};
    rv_SdlRows from = {{W, H, PITCH}, true}, to = {{W, H, PITCH}, false};
    const rv_SdlCopy op = {0, 255, 0};
    memset(src, 0, sizeof src);
    memset(guard, 0x5c, sizeof guard);
    memcpy(dst, guard, sizeof dst);
    for (uint32_t i = 0; i < H; i++) {
        for (uint32_t j = 0; j < W; j++) {
            const uint32_t pixel = 0xb3214300 + i * 16 + j;
            memcpy(src + 1 + PITCH * i + 4 * j, &pixel, 4);
        }
    }
    for (unsigned n = 0; n < SIZE; n++) {
        input.size = n;
        CHECK(!rv_sdl_blit_packed(input, from, first, output, to, last, op, true));
        input.size = SIZE;
        output.size = n;
        CHECK(!rv_sdl_blit_packed(input, from, first, output, to, last, op, false));
        output.size = SIZE;
    }
    rv_SdlRows wrong = from;
    wrong.p_plane.p_height = H - 1;
    CHECK(!rv_sdl_blit_packed(input, wrong, first, output, to, last, op, true));
    wrong = from;
    wrong.p_plane.p_pitch = UINT64_MAX;
    CHECK(!rv_sdl_blit_packed(input, from, first, output, wrong, last, op, true));
    sf[5] = 3;
    CHECK(!rv_sdl_blit_packed(input, from, first, output, to, last, op, false));
    sf[5] = 4;
    RustV_View short_format = {df, 31};
    CHECK(!rv_sdl_blit_packed(input, from, first, output, to, short_format, op, false));
    CHECK(!memcmp(dst, guard, sizeof dst));
    for (int keyed = 0; keyed < 2; keyed++) {
        memcpy(dst, guard, sizeof dst);
        const rv_SdlCopy mode = {keyed ? 1024 : 0, 255, 0x00214311};
        CHECK(rv_sdl_blit_packed(input, from, first, output, to, last, mode, true));
        CHECK(dst[0] == 0x5c && dst[SIZE + 1] == 0x5c);
        for (uint32_t i = 0; i < H; i++) {
            uint8_t *row = dst + 1 + i * PITCH;
            for (uint32_t j = 0; j < W; j++) {
                const uint32_t k = (H - 1 - i) * 16 + j;
                const uint32_t expected = keyed && k == 17 ? 0x5c5c5c5c : 0xb3004321 | (k << 16);
                CHECK(!memcmp(row + 4 * j, &expected, 4));
            }
            if (i + 1 < H) CHECK(!memcmp(row + BYTES, guard, PITCH - BYTES));
        }
    }
    puts("Checked packed colors, short spans, guard bytes, unaligned and reversed rows");
    return 0;
}
