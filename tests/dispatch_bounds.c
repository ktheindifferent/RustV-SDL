// Check row plans without allocating gigabytes of backing storage.
#include "rustv_sdl.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "dispatch:%d %s\n", __LINE__, #x); exit(1); } } while (0)
#define XRGB 0x16161804
#define ARGB 0x16362004
#define INDEX8 0x13000801
#define INDEX2 0x1c200200

static void origins(void)
{
    for (int bits = 1; bits <= 4; bits *= 2) {
        for (int pitch = -100; pitch <= 100; pitch += 200) {
            for (int x = 0; x < 128; ++x) {
                rv_SdlRect crop = {x, 1, 128 - x, 2};
                rv_SdlBlitOrigin q = rv_sdl_blit_origin(crop, 128, 3, pitch, bits, 1);
                CHECK(q.p_valid && q.p_offset == pitch + x * bits / 8);
                CHECK(q.p_leading == (unsigned)x % (8 / bits));
                CHECK(q.p_skip == pitch - crop.p_w);
            }
        }
    }
    rv_SdlRect big = {3, 1200000, 200, 1};
    rv_SdlBlitOrigin q = rv_sdl_blit_origin(big, 500, 1200001, -4096, 32, 4);
    CHECK(q.p_valid && q.p_offset == INT64_C(-4915199988) && q.p_skip == -4896);
    CHECK(!rv_sdl_blit_origin(big, 202, 1200001, -4096, 32, 4).p_valid);
    CHECK(!rv_sdl_blit_origin(big, 500, 1200000, 4096, 32, 4).p_valid);
    CHECK(!rv_sdl_blit_origin(big, 500, 1200001, INT64_MAX, 32, 4).p_valid);
    CHECK(!rv_sdl_blit_origin(big, 500, 1200001, -4096, 0, 0).p_valid);
    CHECK(!rv_sdl_blit_origin(big, 500, 1200001, -4096, 3, 1).p_valid);
    CHECK(!rv_sdl_blit_origin(big, 500, 1200001, -4096, 32, 3).p_valid);
    big.p_y = -1;
    CHECK(!rv_sdl_blit_origin(big, 500, 1200001, -4096, 32, 4).p_valid);
    big.p_y = INT64_MAX;
    CHECK(!rv_sdl_blit_origin(big, 500, INT64_MAX, -4096, 32, 4).p_valid);
}

static void routes(void)
{
    rv_SdlTransfer p = {ARGB, XRGB, false, true, false, false, true, 31};
    CHECK(rv_sdl_blit_route(p, 0, 255) == 6);
    CHECK(rv_sdl_blit_route(p, 16, 255) == 5);
    CHECK(rv_sdl_blit_route(p, 18, 152) == 7);
    p.p_enabled = 0;
    CHECK(rv_sdl_blit_route(p, 16, 255) == 3);
    CHECK(rv_sdl_blit_route(p, 18, 152) == 3);
    p.p_same_space = false;
    CHECK(rv_sdl_blit_route(p, 0, 255) == 1);
    p.p_target = INDEX2;
    CHECK(rv_sdl_blit_route(p, 0, 255) == 0);
    p = (rv_SdlTransfer){XRGB, XRGB, true, true, false, false, false, 31};
    CHECK(rv_sdl_blit_route(p, 0x1000, 255) == 2);
    p = (rv_SdlTransfer){INDEX2, XRGB, false, true, true, false, false, 31};
    CHECK(rv_sdl_blit_route(p, 0, 255) == 4);
    CHECK(rv_sdl_blit_route(p, 2048, 255) == 8);
    p.p_source = INDEX8;
    CHECK(rv_sdl_blit_route(p, 2048, 255) == 3);
    p.p_palette = false;
    CHECK(rv_sdl_blit_route(p, 2048, 255) == 8);
}

static void spans(void)
{
    enum { W = 7, H = 5, P = W * 4 + 1, N = P * (H - 1) + 4 * W };
    uint8_t source[N + 2], target[N + 2], copy[N + 2];
    memset(source, 0xde, sizeof source);
    memset(copy, 0xbe, sizeof copy);
    memcpy(target, copy, sizeof copy);
    RustV_View src = {source + 1, N};
    RustV_Buffer dst = {target + 1, N};
    const rv_SdlRows rows = {{W, H, P}, false};
    const rv_SdlCopy blend = {17, 0xeeffffff, 0};
    for (int i = 0; i < N; ++i) {
        src.size = i;
        CHECK(!rv_sdl_blit_generated(src, rows, ARGB, dst, rows, ARGB, blend));
        src.size = N;
        dst.size = i;
        CHECK(!rv_sdl_blit_generated(src, rows, ARGB, dst, rows, ARGB, blend));
        dst.size = N;
    }
    rv_SdlRows short_row = rows;
    short_row.p_plane.p_width--;
    CHECK(!rv_sdl_blit_generated(src, short_row, ARGB, dst, rows, ARGB, blend));
    CHECK(!rv_sdl_blit_generated(src, rows, ARGB, dst, rows, INDEX8, blend));
    CHECK(!memcmp(target, copy, sizeof copy));
    CHECK(rv_sdl_blit_generated(src, rows, ARGB, dst, rows, ARGB, blend));
    CHECK(target[0] == 0xbe && target[N + 1] == 0xbe);
    for (int i = 1; i < H; ++i) CHECK(target[i * P] == 0xbe);
}

int main(void)
{
    origins();
    routes();
    spans();
    puts("Verified signed offsets, cropped rows, lean dispatch, rejected formats, spans and guards");
    return 0;
}
