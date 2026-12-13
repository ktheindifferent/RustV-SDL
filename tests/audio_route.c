// SPDX-License-Identifier: Zlib
// The same samples must reach the resampler whether a channel map is
// applied by the stream or the caller. Exercise whole, split and borrowed
// buffers without opening a device or depending on a host mixer.
#include <SDL3/SDL.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { frames = 497, maximum = 8, output_frames = frames * 3 };

typedef struct Lease {
    const void *bytes;
    int length;
    int releases;
} Lease;

static void SDLCALL done(void *userdata, const void *buf, int len)
{
    Lease *lease = userdata;
    assert(lease->bytes == buf && lease->length == len && !lease->releases);
    ++lease->releases;
}

static int resample(float *output, const float *input, int channels, const int *map,
                    int rate, int block, int step)
{
    const SDL_AudioSpec source = { SDL_AUDIO_F32, channels, 44100 };
    const SDL_AudioSpec target = { SDL_AUDIO_F32, channels, rate };
    SDL_AudioStream *stream = SDL_CreateAudioStream(&source, &target);
    assert(stream && (!map || SDL_SetAudioStreamInputChannelMap(stream, map, channels)));
    const int stride = channels * (int)sizeof(float);
    Lease parts[frames];
    int leases = 0;
    for (int pos = 0; pos < frames;) {
        const int n = block ? SDL_min(block, frames - pos) : frames;
        const float *start = input + pos * channels;
        if (!block) {
            assert(SDL_PutAudioStreamData(stream, start, n * stride));
        } else {
            Lease *lease = &parts[leases++];
            *lease = (Lease){start, n * stride, 0};
            assert(SDL_PutAudioStreamDataNoCopy(stream, start, n * stride, done, lease));
        }
        pos += n;
    }
    assert(SDL_GetAudioStreamQueued(stream) == frames * stride);
    assert(SDL_FlushAudioStream(stream));
    const int expected = SDL_GetAudioStreamAvailable(stream);
    assert(expected > 0 && expected <= output_frames * stride);
    int size = 0;
    while (size < expected) {
        const int amount = SDL_min(expected - size, step * stride);
        int actual = SDL_GetAudioStreamData(stream, (Uint8 *)output + size, amount);
        assert(actual == amount);
        size += actual;
    }
    assert(!SDL_GetAudioStreamAvailable(stream));
    SDL_DestroyAudioStream(stream);
    for (int i = 0; i < leases; ++i) assert(parts[i].releases == 1);
    return size;
}

int main(void)
{
    // Leave maps installed at teardown, including after a format change.
    {
        const SDL_AudioSpec spec = { SDL_AUDIO_F32, 2, 48000 };
        const SDL_AudioSpec mono = { SDL_AUDIO_U8, 1, 44100 };
        const int swap[] = {1, 0};
        SDL_AudioStream *stream = SDL_CreateAudioStream(&spec, &spec);
        assert(stream);
        assert(SDL_SetAudioStreamInputChannelMap(stream, swap, 2));
        assert(SDL_SetAudioStreamOutputChannelMap(stream, swap, 2));
        assert(SDL_SetAudioStreamFormat(stream, &mono, NULL));
        assert(SDL_SetAudioStreamFormat(stream, &spec, NULL));
        assert(SDL_SetAudioStreamInputChannelMap(stream, swap, 2));
        SDL_DestroyAudioStream(stream);
    }
    static float input[frames * maximum], mapped[frames * maximum];
    static float expected[output_frames * maximum], actual[output_frames * maximum];
    int map[maximum], total = 0, misses = 0;
    const int blocks[] = {0, 1, 7, 31, 128, frames};
    const int steps[] = {1, 5, 17, 113, output_frames};
    const int rates[] = {22050, 32000, 48000, 88200};
    for (int channels = 1; channels <= maximum; ++channels) {
        for (int i = 0; i < frames * channels; ++i) {
            input[i] = (float)((i * 719 + 173) % 2048 - 1024) / 1024.0f;
        }
        for (int kind = 0; kind < 3; ++kind) {
            for (int c = 0; c < channels; ++c) {
                map[c] = kind == 0 ? channels - 1 - c : (kind == 1 ? c / 2 : (c ? c - 1 : -1));
            }
            for (int i = 0; i < frames; ++i) {
                for (int c = 0; c < channels; ++c) {
                    mapped[i * channels + c] = map[c] < 0 ? 0.0f : input[i * channels + map[c]];
                }
            }
            for (size_t r = 0; r < SDL_arraysize(rates); ++r) {
                for (size_t s = 0; s < SDL_arraysize(steps); ++s) {
                    int size = resample(expected, mapped, channels, NULL, rates[r], 0, steps[s]);
                    for (size_t b = 0; b < SDL_arraysize(blocks); ++b) {
                        int count = resample(actual, input, channels, map, rates[r], blocks[b], steps[s]);
                        assert(count == size);
                        if (memcmp(expected, actual, size)) {
                            if (!misses) {
                                int i = 0;
                                while (!memcmp(&expected[i], &actual[i], sizeof(float))) ++i;
                                fprintf(stderr, "First difference at channel %d, frame %d, layout %d/%d, rate %d, chunks %d, reads %d\n",
                                        i % channels, i / channels, channels, kind, rates[r], blocks[b], steps[s]);
                            }
                            ++misses;
                        }
                        ++total;
                    }
                }
            }
        }
    }
    SDL_Quit();
    printf("%d of %d channel routing cases differ from prearranged PCM\n", misses, total);
#ifdef REFERENCE
    assert(misses > 0);
#else
    assert(misses == 0);
#endif
    return 0;
}
