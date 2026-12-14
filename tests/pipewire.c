// SPDX-License-Identifier: Zlib
// Compare SPA wire formats without opening a camera, microphone or daemon.
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <spa/param/audio/raw-utils.h>
#include <spa/param/video/raw.h>

extern struct spa_pod *RustV_TestAudioBuild(struct spa_pod_builder *, uint32_t, const struct spa_audio_info_raw *);
extern int RustV_TestAudioParse(const struct spa_pod *, struct spa_audio_info_raw *);
extern const struct spa_pod *RustV_TestVideoBuild(struct spa_pod_builder *, bool, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "SPA case %u line %d failed %s\n", cases, __LINE__, #condition); \
        exit(1); \
    } \
} while (0)

static unsigned int cases, parsed;
static uint64_t reference[128], result[128];
static struct spa_pod_builder first, second;

static void reset(uint32_t capacity)
{
    memset(reference, 0x33, sizeof(reference));
    memset(result, 0x33, sizeof(result));
    spa_pod_builder_init(&first, reference, capacity);
    spa_pod_builder_init(&second, result, capacity);
}

static void compare(const struct spa_pod *a, const struct spa_pod *b)
{
    CHECK((a == NULL) == (b == NULL));
    CHECK(!a || (a == (void *)reference && b == (void *)result));
    CHECK(first.state.offset == second.state.offset);
    CHECK(first.state.flags == second.state.flags);
    CHECK(first.state.frame == NULL && second.state.frame == NULL);
    CHECK(!memcmp(reference, result, sizeof(result)));
    ++cases;
}

static void parse(const struct spa_pod *pod)
{
    struct spa_audio_info_raw a, b;
    memset(&a, 0x13, sizeof(a));
    memset(&b, 0x13, sizeof(b));
    int status = spa_format_audio_raw_parse(pod, &a);
    CHECK(RustV_TestAudioParse(pod, &b) == status);
    CHECK(!memcmp(&a, &b, sizeof(a)));
    ++parsed;
}

static void audio(void)
{
    for (uint32_t channels = 0; channels <= SPA_AUDIO_MAX_CHANNELS; ++channels) {
        for (unsigned int i = 0; i < 8; ++i) {
            struct spa_audio_info_raw info = {
                .format = (i & 1) ? SPA_AUDIO_FORMAT_F32 : SPA_AUDIO_FORMAT_UNKNOWN,
                .rate = (i & 2) ? 48000 : 0,
                .flags = (i & 4) ? SPA_AUDIO_FLAG_UNPOSITIONED : 0,
                .channels = channels,
            };
            for (uint32_t j = 0; j < channels; ++j) {
                info.position[j] = SPA_AUDIO_CHANNEL_AUX0 + j;
            }
            for (uint32_t size = 0; size <= 512; size += 8) {
                reset(size);
                const struct spa_pod *a = spa_format_audio_raw_build(&first, SPA_PARAM_EnumFormat, &info);
                const struct spa_pod *b = RustV_TestAudioBuild(&second, SPA_PARAM_EnumFormat, &info);
                compare(a, b);
                if (a && first.state.offset <= size) {
                    parse(a);
                }
            }
        }
    }
    struct spa_audio_info_raw oversized = { .channels = SPA_AUDIO_MAX_CHANNELS + 1 };
    reset(sizeof(result));
    CHECK(!RustV_TestAudioBuild(&second, SPA_PARAM_EnumFormat, &oversized));
    CHECK(second.state.frame == NULL);
}

static void attributes(void)
{
    const uint32_t positions[2] = { SPA_AUDIO_CHANNEL_FL, SPA_AUDIO_CHANNEL_FR };
    reset(sizeof(reference));
    parse(spa_pod_builder_add_object(&first, SPA_TYPE_OBJECT_Format, SPA_PARAM_Format,
        SPA_FORMAT_AUDIO_position, SPA_POD_Array(sizeof(uint32_t), SPA_TYPE_Id, 2, positions),
        SPA_FORMAT_AUDIO_channels, SPA_POD_Int(2),
        SPA_FORMAT_AUDIO_rate, SPA_POD_Int(44100),
        SPA_FORMAT_AUDIO_format, SPA_POD_Id(SPA_AUDIO_FORMAT_S16)));
    reset(sizeof(reference));
    parse(spa_pod_builder_add_object(&first, SPA_TYPE_OBJECT_Format, SPA_PARAM_Format,
        SPA_FORMAT_AUDIO_rate, SPA_POD_CHOICE_RANGE_Int(48000, 8000, 96000),
        SPA_FORMAT_AUDIO_format, SPA_POD_Int(11),
        SPA_FORMAT_AUDIO_channels, SPA_POD_Id(42),
        SPA_FORMAT_AUDIO_position, SPA_POD_Array(sizeof(uint32_t), SPA_TYPE_Int, 2, positions)));
    reset(sizeof(reference));
    parse(spa_pod_builder_add_object(&first, SPA_TYPE_OBJECT_Format, SPA_PARAM_Format,
        SPA_FORMAT_AUDIO_rate, "?ni", 1, 96000,
        SPA_FORMAT_AUDIO_channels, SPA_POD_Int(3),
        SPA_FORMAT_AUDIO_channels, SPA_POD_Int(5)));
    reset(sizeof(reference));
    parse(spa_pod_builder_add_object(&first, SPA_TYPE_OBJECT_Props, 0,
        SPA_FORMAT_AUDIO_rate, SPA_POD_Int(8000)));
}

static void camera(void)
{
    for (unsigned int i = 0; i < 32; ++i) {
        bool compressed = (i & 1) != 0;
        uint32_t format = (i & 2) ? SPA_VIDEO_FORMAT_RGBA : SPA_VIDEO_FORMAT_I420;
        struct spa_rectangle size = SPA_RECTANGLE((i & 4) ? 1920 : 641, 480);
        struct spa_fraction rate = SPA_FRACTION((i & 8) ? 30000 : 60, (i & 16) ? 1001 : 1);
        for (uint32_t capacity = 0; capacity <= 256; capacity += 8) {
            reset(capacity);
            struct spa_pod *a;
            if (compressed) {
                a = spa_pod_builder_add_object(&first, SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat,
                    SPA_FORMAT_mediaType, SPA_POD_Id(SPA_MEDIA_TYPE_video),
                    SPA_FORMAT_mediaSubtype, SPA_POD_Id(SPA_MEDIA_SUBTYPE_mjpg),
                    SPA_FORMAT_VIDEO_size, SPA_POD_Rectangle(&size),
                    SPA_FORMAT_VIDEO_framerate, SPA_POD_Fraction(&rate));
            } else {
                a = spa_pod_builder_add_object(&first, SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat,
                    SPA_FORMAT_mediaType, SPA_POD_Id(SPA_MEDIA_TYPE_video),
                    SPA_FORMAT_mediaSubtype, SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw),
                    SPA_FORMAT_VIDEO_format, SPA_POD_Id(format),
                    SPA_FORMAT_VIDEO_size, SPA_POD_Rectangle(&size),
                    SPA_FORMAT_VIDEO_framerate, SPA_POD_Fraction(&rate));
            }
            compare(a, RustV_TestVideoBuild(&second, compressed, format, size.width, size.height,
                                            rate.num, rate.denom));
        }
    }
}

int main(void)
{
    audio();
    attributes();
    camera();
    printf("Matched %u PipeWire audio and camera formats and %u parsed audio records\n", cases, parsed);
    return 0;
}
