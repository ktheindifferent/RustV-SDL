// SPDX-License-Identifier: Zlib
// Link just the RustV object and the original SDL. Every drain must have
// the same length and bytes as SDL, including the last, flushed block.
#include <SDL3/SDL.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rustv_sdl.h"
#include "audio_data.h"

static Uint8 filter[1536];
static Uint64 pushed, compared, high_water;

static int compare(int trial, int frames)
{
    const int rates[] = {8000, 11025, 22050, 32000, 44100, 48000, 88200, 96000, 192000};
    const int count = SDL_arraysize(rates);
    SDL_AudioSpec src = {formats[trial & 7], 1 + (trial >> 6) % 8, rates[word() % count]};
    SDL_AudioSpec dst = {formats[trial >> 3 & 7], 1 + (trial >> 9) % 8, rates[word() % count]};
    if (trial < 4096) dst.freq = src.freq;
    const int stride = SDL_AUDIO_FRAMESIZE(src);
    const rv_SdlAudioSpec from = {src.format, src.channels, src.freq};
    const rv_SdlAudioSpec to = {dst.format, dst.channels, dst.freq};
    const int size = frames * stride;
    Uint8 *data = malloc(size), *whole = NULL;
    assert(data);
    fill(data, frames * src.channels, src.format, false);
    int bytes = 0;
    assert(SDL_ConvertAudioSamples(&src, data, size, &dst, &whole, &bytes));
    SDL_AudioStream *s = SDL_CreateAudioStream(&src, &dst);
    assert(s);
    Uint64 keep = 0, origin = 0;
    int at = 0, out = 0;
    for (int part = 0;; ++part) {
        const bool finish = at == frames;
        if (finish) {
            assert(SDL_FlushAudioStream(s));
        } else {
            int n = (part == 0 || trial % 11 == 0) ? 1 : 1 + (int)(word() % 19);
            if (frames >= 4096 && part >= 2) n = 1 + (int)(word() % 6144);
            n = SDL_min(n, frames - at);
            assert(SDL_PutAudioStreamData(s, data + at * stride, n * stride));
            at += n;
            keep += (Uint64)n * stride;
        }
        const int available = SDL_GetAudioStreamAvailable(s);
        const rv_SdlAudioBatch batch = rv_sdl_audio_batch(keep, from, to, origin, finish);
        const rv_SdlAudioPlan plan = batch.p_output;
        if (available < 0 || !plan.p_valid || plan.p_size != (Uint64)available ||
            available > bytes - out || plan.p_work > 400000) {
            fprintf(stderr, "Trial %d block %d at %d of %d frames, rates %d to %d, flush %d, "
                    "got %" SDL_PRIu64 " bytes, SDL reports %d\n",
                    trial, part, at, frames, src.freq, dst.freq, finish, (Uint64)plan.p_size, available);
            return 1;
        }
        assert(plan.p_size == plan.p_frames * SDL_AUDIO_FRAMESIZE(dst));
        assert(batch.p_keep <= keep && batch.p_keep <= (Uint64)(13 * stride));
        if (batch.p_keep / stride > high_water) high_water = batch.p_keep / stride;
        assert(!finish || (batch.p_keep == 0 && batch.p_next == 0));
        assert(src.freq != dst.freq || (batch.p_keep == 0 && batch.p_next == 0));

        Uint8 *expected = malloc(available + 1);
        Uint8 *work = malloc(plan.p_work + 2);
        Uint8 *output = malloc(available + 2);
        assert(expected && work && output);
        assert(SDL_GetAudioStreamData(s, expected, available) == available);
        assert(SDL_GetAudioStreamAvailable(s) == 0);
        memset(output, 0x84, available + 2);
        memset(work, 0x2d, plan.p_work + 2);
        RustV_Buffer scratch = {work + 1, plan.p_work}, actual = {output + 1, plan.p_size};
        RustV_View input = {data + at * stride - keep, keep};
        RustV_View table = {filter, (trial % 8 == 0) ? 0 : sizeof(filter)};
        if (plan.p_work) {
            RustV_Buffer short_work = {work + 1, plan.p_work - 1};
            assert(!rv_sdl_push_audio(actual, input, short_work, from, to, origin, finish, table));
        }
        assert(rv_sdl_push_audio(actual, input, scratch, from, to, origin, finish, table));
        assert(output[0] == 0x84 && output[available + 1] == 0x84);
        assert(work[0] == 0x2d && work[plan.p_work + 1] == 0x2d);
        if (memcmp(output + 1, expected, available) || memcmp(output + 1, whole + out, available)) {
            int k = 0;
            while (output[1 + k] == expected[k] && output[1 + k] == whole[out + k]) ++k;
            fprintf(stderr, "Trial %d block %d at %d of %d, %04x/%d/%d to %04x/%d/%d, byte %d, "
                    "stream %02x whole %02x RustV %02x\n", trial, part, at, frames,
                    src.format, src.channels, src.freq, dst.format, dst.channels, dst.freq,
                    out + k, expected[k], whole[out + k], output[1 + k]);
            return 1;
        }
        ++pushed;
        compared += available;
        out += available;
        origin = batch.p_next;
        keep = batch.p_keep;
        free(expected);
        free(work);
        free(output);
        if (finish) break;
    }
    assert(out == bytes);
    free(data);
    SDL_free(whole);
    SDL_DestroyAudioStream(s);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc != 3 || !SDL_Init(SDL_INIT_AUDIO)) return 2;
    const RustV_Buffer coefficients = {filter, sizeof(filter)};
    assert(rv_sdl_resample_filter(coefficients, 6));
    int short_count = atoi(argv[1]), long_count = atoi(argv[2]);
    for (int i = 0; i < short_count; ++i) {
        if (compare(i, 1 + (int)(word() % 137))) return 1;
    }
    for (int i = 0; i < long_count; ++i) {
        if (compare(4096 + (int)(word() % 4096), 4096 + (int)(word() % 8193))) return 1;
    }
    printf("%d streams, %" SDL_PRIu64 " blocks and %" SDL_PRIu64
           " bytes match SDL streams and whole clips. Peak carry %" SDL_PRIu64 " frames\n",
           short_count + long_count, pushed, compared, high_water);
    SDL_Quit();
    return 0;
}
