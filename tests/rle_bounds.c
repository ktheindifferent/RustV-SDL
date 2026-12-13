// Exercise raw caches independently of SDL surface allocation and locks.
#include "rustv_sdl.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "runs:%d %s\n", __LINE__, #x); exit(1); } } while (0)

enum { W = 10, H = 4, P = 4 * W + 5, N = (H - 1) * P + 4 * W, CAP = 12 * W * H + (H + 1) * 8 };

static const rv_SdlRows rows = {{W, H, P}, true};
static const rv_SdlRows dest = {{W, H, P}, false};
static const rv_SdlRect full = {0, 0, W, H};
static const rv_SdlCopy op = {0x1010, 255, 0};
static uint8_t storage[CAP + 2], source[N + 2], target[N + 2], guard[N + 2];
static const RustV_View input = {source + 1, N};
static const RustV_Buffer output = {target + 1, N};

static void rejected(RustV_View cache, RustV_View df)
{
    memcpy(target, guard, sizeof target);
    CHECK(!rv_sdl_rle_draw(cache, W, H, 2, full, output, dest, df, 255));
    CHECK(!memcmp(target, guard, sizeof target));
}

static uint32_t expected(uint32_t color, uint32_t prior)
{
    const uint32_t a = color >> 24;
    if (a == 0) return prior;
    if (a == 255) return color;
    uint32_t result = 0xff000000;
    for (int shift = 0; shift < 24; shift += 8) {
        const uint32_t s = (color >> shift) & 255;
        const uint32_t d = (prior >> shift) & 255;
        result |= (s * a + d * (256 - a)) / 256 << shift;
    }
    return result;
}

int main(void)
{
    uint8_t detail[32];
    const uint32_t argb = 0x16362004;
    CHECK(rv_sdl_init_format((RustV_Buffer){detail, 32}, argb, rv_sdl_pixel_masks(argb)));
    const RustV_View fmt = {detail, 32};
    const RustV_Buffer empty = {NULL, 0};
    CHECK(rv_sdl_rle_mode(fmt, fmt, 0x1010, true) == 2);
    CHECK(rv_sdl_rle_mode(fmt, fmt, 0x1400, true) == 1);
    CHECK(!rv_sdl_rle_mode(fmt, fmt, 0x1400, false));
    CHECK(!rv_sdl_rle_mode(fmt, fmt, 0x1012, true));
    CHECK(!rv_sdl_rle_mode(fmt, fmt, 0x1011, true));
    CHECK(!rv_sdl_rle_mode(fmt, fmt, 0x1810, true));
    CHECK(!rv_sdl_rle_mode(fmt, fmt, 0x1000, true));

    // Empty rows consume only the row index.
    CHECK(rv_sdl_rle_encode(input, rows, fmt, fmt, op, true, empty) == (H + 1) * 8);
    uint8_t want[sizeof target];
    memset(guard, 0x62, sizeof guard);
    memcpy(want, guard, sizeof guard);
    for (unsigned y = 0; y < H; ++y) {
        for (unsigned x = 0; x < W; ++x) {
            const uint8_t a[] = {0, 255, 255, 165, 3, 0, 0, 0, 1, 255};
            const uint32_t color = (uint32_t)(y == 1 ? 0 : a[x]) << 24 | 0x716263 | (x << 8) | (y << 16);
            const uint32_t result = expected(color, 0x62626262);
            memcpy(source + 1 + P * (H - y - 1) + 4 * x, &color, 4);
            memcpy(want + 1 + P * y + 4 * x, &result, 4);
        }
    }
    const uint64_t n = rv_sdl_rle_encode(input, rows, fmt, fmt, op, true, empty);
    CHECK(n && n < CAP);
    memset(storage, 0x64, sizeof storage);
    for (unsigned i = 1; i < n; ++i) {
        RustV_Buffer window = {storage + 1, i};
        storage[i + 1] = 0x64;
        CHECK(!rv_sdl_rle_encode(input, rows, fmt, fmt, op, true, window));
        CHECK(storage[0] == 0x64 && storage[i + 1] == 0x64);
    }
    const RustV_Buffer space = {storage + 1, n};
    CHECK(rv_sdl_rle_encode(input, rows, fmt, fmt, op, true, space) == n);
    CHECK(storage[0] == 0x64 && storage[n + 1] == 0x64);
    const RustV_View cache = {storage + 1, n};
    for (unsigned i = 0; i < n; ++i) rejected((RustV_View){storage + 1, i}, fmt);
    // Corrupt a boundary and the last run of the last row independently.
    // Even a failure at the very end must leave earlier output unchanged.
    uint8_t *p = storage + 1;
    uint8_t saved[CAP];
    memcpy(saved, p, n);
    memset(p + 8, 0xff, 8);
    rejected(cache, fmt);
    memcpy(p, saved, n);
    uint64_t run = (UINT64_C(1) << 32) | UINT32_MAX;
    memcpy(p + n - 12, &run, 8);
    rejected(cache, fmt);
    memcpy(p, saved, n);
    run = W - 1;
    memcpy(p + n - 12, &run, 8);
    rejected(cache, fmt);
    memcpy(p, saved, n);
    CHECK(!rv_sdl_rle_draw(cache, W, H, 2, full, (RustV_Buffer){target + 1, N - 1}, dest, fmt, 255));
    CHECK(!rv_sdl_rle_draw(cache, W, H, 4, full, output, dest, fmt, 255));
    CHECK(!memcmp(target, guard, sizeof target));
    CHECK(rv_sdl_rle_draw(cache, W, H, 2, full, output, dest, fmt, 255));
    CHECK(!memcmp(target, want, sizeof target));
    puts("Verified cache bounds, empty rows, truncated and corrupt runs, reversed input and guard bytes");
    return 0;
}
