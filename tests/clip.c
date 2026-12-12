// Exercise the standalone RustV object and unmodified SDL in one process.
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rustv_sdl.h"
#include "audio_data.h"

static int clip(int trial, int frames)
{
    const int rates[] = {8000, 11025, 22050, 32000, 44100, 48000, 88200, 96000, 192000};
    const int count = SDL_arraysize(rates);
    SDL_AudioSpec src = {formats[trial & 7], 1 + (trial >> 6) % 8, rates[word() % count]};
    SDL_AudioSpec dst = {formats[trial >> 3 & 7], 1 + (trial >> 9) % 8, rates[word() % count]};
    if (trial < 4096) dst.freq = src.freq;
    const rv_SdlAudioSpec from = {src.format, src.channels, src.freq};
    const rv_SdlAudioSpec to = {dst.format, dst.channels, dst.freq};
    const int size = SDL_AUDIO_FRAMESIZE(src) * frames;
    Uint8 *input = malloc(size), *expected = NULL;
    if (!input) return 1;
    fill(input, frames * src.channels, src.format, false);
    int bytes = 0;
    if (!SDL_ConvertAudioSamples(&src, input, size, &dst, &expected, &bytes)) {
        fprintf(stderr, "SDL failed: %s\n", SDL_GetError());
        return 1;
    }
    rv_SdlAudioPlan plan = rv_sdl_audio_plan(size, from, to);
    if (!plan.p_valid || plan.p_size != (Uint64)bytes || plan.p_work > 400000 ||
        plan.p_size != plan.p_frames * SDL_AUDIO_FRAMESIZE(dst)) {
        fprintf(stderr, "incorrect plan at trial %d, got %" SDL_PRIu64 " expected %d\n",
                trial, (Uint64)plan.p_size, bytes);
        return 1;
    }
    Uint8 *work = malloc(plan.p_work + 2);
    Uint8 *output = malloc(plan.p_size + 2);
    if (!work || !output) return 1;
    memset(work, 0xbc, plan.p_work + 2);
    memset(output, 0xa8, plan.p_size + 2);
    RustV_Buffer scratch = {work + 1, plan.p_work}, actual = {output + 1, plan.p_size};
    RustV_View data = {input, (Uint64)size};
    if (plan.p_work) {
        RustV_Buffer short_work = {work + 1, plan.p_work - 1};
        if (rv_sdl_convert_clip(actual, data, short_work, from, to)) return 1;
    }
    if (!rv_sdl_convert_clip(actual, data, scratch, from, to) || work[0] != 0xbc ||
        work[plan.p_work + 1] != 0xbc || output[0] != 0xa8 || output[plan.p_size + 1] != 0xa8) {
        fprintf(stderr, "buffer error at trial %d\n", trial);
        return 1;
    }
    if (memcmp(output + 1, expected, bytes)) {
        int k = 0;
        while (output[k + 1] == expected[k]) k++;
        fprintf(stderr, "clip %d, %04x/%d/%d to %04x/%d/%d (%d frames), byte %d expected %02x got %02x\n",
                trial, src.format, src.channels, src.freq, dst.format, dst.channels, dst.freq, frames,
                k, expected[k], output[k + 1]);
        return 1;
    }
    free(work);
    free(input);
    free(output);
    SDL_free(expected);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc != 3 || !SDL_Init(SDL_INIT_AUDIO)) return 2;
    const rv_SdlAudioSpec spec = {SDL_AUDIO_S16, 2, 44100};
    const rv_SdlAudioSpec invalid[] = {
        {0, 1, 8000}, {SDL_AUDIO_S8, 0, 8000}, {SDL_AUDIO_U8, 9, 8000},
        {SDL_AUDIO_S16, 2, 7999}, {SDL_AUDIO_F32, 8, 192001},
    };
    for (size_t i = 0; i < SDL_arraysize(invalid); i++) {
        if (rv_sdl_audio_plan(32, invalid[i], spec).p_valid ||
            rv_sdl_audio_plan(32, spec, invalid[i]).p_valid) return 1;
    }
    if (rv_sdl_audio_plan(2, spec, spec).p_valid ||
        rv_sdl_audio_plan(0x200000000ULL, spec, spec).p_valid ||
        !rv_sdl_audio_plan(0, spec, spec).p_valid) return 1;
    int short_count = atoi(argv[1]), long_count = atoi(argv[2]);
    for (int i = 0; i < short_count; i++) {
        if (clip(i, 1 + (int)(word() % 127))) return 1;
    }
    printf("%d clips match all eight source and destination formats\n", short_count);
    fflush(stdout);
    for (int i = 0; i < long_count; i++) {
        const int frames = 4095 + (i % 5 < 3 ? i % 5 : (int)(word() % 8193));
        if (clip(4096 + (int)(word() % 4096), frames)) return 1;
    }
    printf("%d long clips match across work buffer boundaries\n", long_count);
    SDL_Quit();
    return 0;
}
