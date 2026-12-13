// Exercise the RustV entry points without an SDL library or a video device.
#include "rustv_sdl.h"
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "stretch:%d %s\n", __LINE__, #expr); exit(1); } } while (0)

static void windows(void)
{
    const rv_SdlPlane surface = { 43, 15, 12 };
    const rv_SdlRect r = { 7, 3, 16, 9 };
    const uint32_t fmt = 0x1c200200;
    const rv_SdlStretchWindow view = rv_sdl_stretch_window(surface, r, fmt);
    CHECK(view.p_leading == 3 && view.p_offset == 37 && view.p_length == 101);
    CHECK(view.p_pixels.p_width == 16 && view.p_pixels.p_height == 9 && view.p_pixels.p_pitch == 12);
    CHECK(!rv_sdl_stretch_window((rv_SdlPlane){43, 15, 10}, r, fmt).p_length);
    CHECK(!rv_sdl_stretch_window(surface, r, 0).p_length);
    CHECK(!rv_sdl_stretch_window(surface, (rv_SdlRect){7, 3, INT64_MAX, 9}, fmt).p_length);
    CHECK(!rv_sdl_stretch_window(surface, (rv_SdlRect){0, 0, 0, 0}, fmt).p_length);
    const rv_SdlPlane huge = { 110000000, 1000000000, 1800000000 };
    const rv_SdlRect end = { 109999999, 999999999, 1, 1 };
    const rv_SdlStretchWindow last = rv_sdl_stretch_window(huge, end, 0x1b208010);
    CHECK(last.p_offset == UINT64_C(999999999) * 1800000000 + 109999999 * 16);
    CHECK(last.p_length == 16 && last.p_leading == 0);
    CHECK(rv_sdl_stretch_route(huge, end, fmt, huge, end, fmt, 2) == 1);
    CHECK(rv_sdl_stretch_route(huge, (rv_SdlRect){0, 0, 65536, 3}, fmt, huge, end, fmt, 0) == 9);
}

static void indices(void)
{
    // Change two pixels in the middle of one byte on the second row.
    uint8_t input[] = { 0x81, 0x41, 0x37, 0x82 };
    uint8_t target[] = { 0x31, 0x1d, 0x72, 0x5c };
    uint8_t before[4];
    memcpy(before, target, sizeof target);
    const rv_SdlPlane from = { 1, 2, 2 }, to = { 2, 2, 2 };
    for (int n = 0; n < 3; ++n) {
        CHECK(!rv_sdl_scale_indices((RustV_View){input, n}, from, (rv_SdlBitmap){2, true, 0},
                                    (RustV_Buffer){target, 3}, to, 1));
        CHECK(!rv_sdl_scale_indices((RustV_View){input, 3}, from, (rv_SdlBitmap){2, true, 0},
                                    (RustV_Buffer){target, n}, to, 1));
    }
    const RustV_View src = { input, 3 };
    const RustV_Buffer dst = { target, 3 };
    CHECK(!rv_sdl_scale_indices(src, from, (rv_SdlBitmap){3, true, 0}, dst, to, 1));
    CHECK(!rv_sdl_scale_indices(src, from, (rv_SdlBitmap){0, true, 0}, dst, to, 1));
    CHECK(!rv_sdl_scale_indices(src, from, (rv_SdlBitmap){2, true, 4}, dst, to, 1));
    CHECK(!rv_sdl_scale_indices(src, from, (rv_SdlBitmap){2, true, 0}, dst, to, 4));
    CHECK(!rv_sdl_scale_indices(src, from, (rv_SdlBitmap){2, true, 0}, dst, (rv_SdlPlane){2, 2, 0}, 1));
    CHECK(!memcmp(target, before, sizeof target));
    CHECK(rv_sdl_scale_indices(src, from, (rv_SdlBitmap){2, true, 0}, dst, to, 1));
    CHECK(target[0] == 0x15 && target[2] == 0x7e);
    CHECK(target[1] == before[1] && target[3] == before[3]);
}

static void video(void)
{
    const uint32_t p010 = 0x30313050;
    const rv_SdlPlane a = { 5, 3, 10 }, b = { 5, 3, 14 };
    const rv_SdlVideoLayout half = rv_sdl_video_layout(p010, a);
    CHECK(half.p_chroma == 12 && half.p_u == 30 && half.p_v == 32 && half.p_length == 54);
    CHECK(!rv_sdl_video_layout(p010, (rv_SdlPlane){5, 3, 9}).p_kind);
    CHECK(!rv_sdl_video_layout(p010, (rv_SdlPlane){5, 3, 11}).p_kind);
    CHECK(!rv_sdl_video_layout(p010, (rv_SdlPlane){UINT64_MAX, 1, 0}).p_kind);
    CHECK(!rv_sdl_video_layout(0x3231564e, (rv_SdlPlane){INT_MAX, 1, 0}).p_kind);
    CHECK(!rv_sdl_video_layout(0x32595559, (rv_SdlPlane){INT_MAX, 1, 0}).p_kind);
    uint8_t src[54], dst[72], before[72];
    for (unsigned i = 0; i < sizeof src; ++i) src[i] = (uint8_t)i;
    memset(before, 0xdc, sizeof before);
    memcpy(dst, before, sizeof before);
    const rv_SdlRect corner = { 4, 2, 1, 1 };
    const RustV_View input = { src, 54 };
    const RustV_Buffer out = { dst + 1, 70 };
    for (unsigned n = 0; n < 54; ++n) {
        CHECK(!rv_sdl_video_patch(p010, (RustV_View){src, n}, a, out, b, corner));
    }
    for (unsigned n = 0; n < 70; ++n) {
        CHECK(!rv_sdl_video_patch(p010, input, a, (RustV_Buffer){dst + 1, n}, b, corner));
    }
    CHECK(!rv_sdl_video_patch(p010, input, a, out, b, (rv_SdlRect){4, 2, 2, 2}));
    CHECK(!memcmp(dst, before, sizeof dst));
    CHECK(rv_sdl_video_patch(p010, input, a, out, b, corner));
    memcpy(before + 1 + 36, src + 28, 2);
    memcpy(before + 1 + 64, src + 50, 4);
    CHECK(!memcmp(dst, before, sizeof dst));
}

int main(void)
{
    windows();
    indices();
    video();
    puts("Verified packed borders, short buffers, large offsets and P010 plane strides");
    return 0;
}
