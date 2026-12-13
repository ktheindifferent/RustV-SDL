// Independent integer reference. Exercise all 256^3 channel combinations
// in each color lane, with a different destination alpha on each row.
#include "rustv_sdl.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "alpha:%d %s\n", __LINE__, #x); exit(1); } } while (0)
static const RustV_View empty = {NULL, 0};
static const rv_SdlCopy over = {16, 255, 0};

static RustV_View format(uint8_t *data, uint32_t code)
{
    CHECK(rv_sdl_init_format((RustV_Buffer){data, 32}, code, rv_sdl_pixel_masks(code)));
    return (RustV_View){data, 32};
}

static uint32_t sample(unsigned a, unsigned x)
{
    return (a << 24) | (x << 16) | ((255 - x) << 8) | (x ^ 0x5a);
}

static uint32_t blend(unsigned x, unsigned y, unsigned a)
{
    return ((x & 255) * a + (y & 255) * (255 - a)) / 255;
}

static uint32_t expected(uint32_t src, uint32_t dst)
{
    const unsigned a = src >> 24;
    return (blend(255, dst >> 24, a) << 24) |
           (blend(src >> 16, dst >> 16, a) << 16) |
           (blend(src >> 8, dst >> 8, a) << 8) | blend(src, dst, a);
}

static void exhaustive(RustV_View fmt)
{
    enum { W = 256, N = W * W };
    static uint32_t in[N], out[N];
    const RustV_View src = {(uint8_t *)in, sizeof in};
    const RustV_Buffer dst = {(uint8_t *)out, sizeof out};
    const rv_SdlRows rows = {{W, W, W * 4}, false};
    for (unsigned a = 0; a < W; ++a) {
        for (unsigned i = 0; i < N; ++i) {
            in[i] = sample(a, i % W);
            out[i] = sample(i / W, i / W);
        }
        CHECK(rv_sdl_blit_alpha(src, rows, fmt, dst, rows, fmt, empty, empty, over, true));
        for (unsigned i = 0; i < N; ++i) {
            CHECK(out[i] == expected(in[i], sample(i / W, i / W)));
        }
    }
}

int main(void)
{
    enum { W = 13, H = 5, P = W * 4 + 3, N = (H - 1) * P + W * 4 };
    uint8_t a[32], b[32], in[N + 2], out[N + 2], want[N + 2];
    const RustV_View fmt = format(a, 0x16362004); // ARGB8888
    const RustV_View index = format(b, 0x13000801);
    CHECK(rv_sdl_alpha_mode(0x7010, true));
    CHECK(rv_sdl_alpha_mode(0x7412, false));
    CHECK(!rv_sdl_alpha_mode(0x412, true));
    CHECK(!rv_sdl_alpha_mode(UINT64_MAX, false));
    RustV_View src = {in + 1, N};
    RustV_Buffer dst = {out + 1, N};
    const rv_SdlRows from = {{W, H, P}, true}, to = {{W, H, P}, false};
    memset(in, 0, sizeof in);
    memset(out, 0xc7, sizeof out);
    memcpy(want, out, sizeof want);
    for (unsigned n = 0; n < N; ++n) {
        src.size = n;
        CHECK(!rv_sdl_blit_alpha(src, from, fmt, dst, to, fmt, empty, empty, over, false));
        src.size = N;
        dst.size = n;
        CHECK(!rv_sdl_blit_alpha(src, from, fmt, dst, to, fmt, empty, empty, over, true));
        dst.size = N;
    }
    rv_SdlRows wrong = from;
    wrong.p_plane.p_pitch = UINT64_MAX;
    CHECK(!rv_sdl_blit_alpha(src, wrong, fmt, dst, to, fmt, empty, empty, over, false));
    wrong = to;
    wrong.p_plane.p_height--;
    CHECK(!rv_sdl_blit_alpha(src, from, fmt, dst, wrong, fmt, empty, empty, over, false));
    CHECK(!rv_sdl_blit_alpha(src, from, fmt, dst, to, index, empty, empty, over, false));
    CHECK(!rv_sdl_blit_alpha(src, from, fmt, dst, to, index, fmt, fmt, over, false));
    RustV_View short_format = {a, 31};
    CHECK(!rv_sdl_blit_alpha(src, from, short_format, dst, to, fmt, empty, empty, over, true));
    CHECK(!memcmp(out, want, sizeof want));
    for (unsigned y = 0; y < H; ++y) {
        for (unsigned x = 0; x < W; ++x) {
            const uint32_t word = sample((x * 3 + y * 47) & 255, x * 16 + y);
            const uint32_t result = expected(word, 0xc7c7c7c7);
            memcpy(in + 1 + y * P + x * 4, &word, 4);
            memcpy(want + 1 + (H - y - 1) * P + x * 4, &result, 4);
        }
    }
    CHECK(rv_sdl_blit_alpha(src, from, fmt, dst, to, fmt, empty, empty, over, false));
    CHECK(!memcmp(out, want, sizeof want));
    exhaustive(fmt);
    puts("Verified alpha bounds, guard bytes and 16,777,216 source, destination and opacity triples");
    return 0;
}
