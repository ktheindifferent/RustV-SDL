// SPDX-License-Identifier: Zlib
// Exercise the interleaved stereo stream used by a game. The direct client
// needs only SDL's public API. Never open the host's real playback device.
#include <SDL3/SDL.h>
#include <stdio.h>

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "Audio check failed on line %d (%s) %s\n", __LINE__, #expr, SDL_GetError()); \
        return false; \
    } \
} while (0)

enum { frames = 4800 };
static float pcm[frames][2];
static const SDL_AudioSpec spec = { SDL_AUDIO_F32, 2, 48000 };

typedef struct {
    const void *start;
    int bytes;
    int releases;
} Borrowed;

static void SDLCALL release(void *userdata, const void *data, int size)
{
    Borrowed *audio = userdata;
    audio->releases += (audio->start == data && audio->bytes == size) ? 1 : 2;
}

static bool stream(void)
{
    static float output[frames][2];
    const int swap[] = { 1, 0 };
    const int sizes[] = { 1, 113, 1600, 3086 };
    SDL_AudioStream *mix = SDL_CreateAudioStream(&spec, &spec);
    CHECK(mix);
    CHECK(SDL_SetAudioStreamGain(mix, 0.5f));
    CHECK(SDL_SetAudioStreamInputChannelMap(mix, swap, 2));
    CHECK(SDL_GetAudioStreamGain(mix) == 0.5f);
    for (int round = 0; round < 3; ++round) {
        Borrowed spans[SDL_arraysize(sizes)];
        int pos = 0;
        for (int i = 0; i < (int)SDL_arraysize(sizes); ++i) {
            spans[i] = (Borrowed){ &pcm[pos], sizes[i] * (int)sizeof(pcm[0]), 0 };
            CHECK(SDL_PutAudioStreamDataNoCopy(mix, spans[i].start, spans[i].bytes, release, &spans[i]));
            pos += sizes[i];
        }
        CHECK(pos == frames && SDL_GetAudioStreamQueued(mix) == (int)sizeof(pcm));
        if (round == 0) {
            CHECK(SDL_FlushAudioStream(mix));
            CHECK(SDL_GetAudioStreamAvailable(mix) == (int)sizeof(output));
            for (pos = 0; pos < frames; pos += 37) {
                int size = SDL_min(37, frames - pos) * (int)sizeof(pcm[0]);
                CHECK(SDL_GetAudioStreamData(mix, &output[pos], size) == size);
            }
            CHECK(SDL_GetAudioStreamQueued(mix) == 0);
            for (int i = 0; i < frames; ++i) {
                CHECK(output[i][0] == pcm[i][1] * 0.5f);
                CHECK(output[i][1] == pcm[i][0] * 0.5f);
            }
            // Zero queued bytes does not end the final lease. The stream
            // may retain sample history until the caller clears it.
            CHECK(SDL_ClearAudioStream(mix));
        } else if (round == 1) {
            CHECK(SDL_ClearAudioStream(mix));
            CHECK(SDL_GetAudioStreamQueued(mix) == 0);
        } else {
            SDL_DestroyAudioStream(mix);
        }
        for (int i = 0; i < (int)SDL_arraysize(spans); ++i) {
            CHECK(spans[i].releases == 1);
        }
    }
    return true;
}

#ifndef SDL_PLATFORM_EMSCRIPTEN
static bool playback(void)
{
    CHECK(SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy", SDL_HINT_OVERRIDE));
    CHECK(SDL_Init(SDL_INIT_AUDIO));
    const char *name = SDL_GetCurrentAudioDriver();
    CHECK(name && SDL_strcmp(name, "dummy") == 0);
    SDL_AudioStream *mix = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL);
    CHECK(mix);
    SDL_AudioDeviceID device = SDL_GetAudioStreamDevice(mix);
    CHECK(device && SDL_AudioStreamDevicePaused(mix));
    CHECK(SDL_AudioDevicePaused(device));
    CHECK(SDL_PutAudioStreamData(mix, pcm, sizeof(pcm)));
    CHECK(SDL_GetAudioStreamQueued(mix) == (int)sizeof(pcm));
    CHECK(SDL_ResumeAudioStreamDevice(mix));
    const Uint64 end = SDL_GetTicks() + 5000;
    while (SDL_GetAudioStreamQueued(mix) > 0 && SDL_GetTicks() < end) {
        SDL_Delay(5);
    }
    CHECK(SDL_GetAudioStreamQueued(mix) == 0);
    CHECK(SDL_PauseAudioStreamDevice(mix));
    CHECK(SDL_PutAudioStreamData(mix, pcm, sizeof(pcm)));
    CHECK(SDL_ClearAudioStream(mix) && SDL_GetAudioStreamQueued(mix) == 0);
    SDL_DestroyAudioStream(mix);
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    CHECK(!SDL_WasInit(SDL_INIT_AUDIO));
    return true;
}
#endif

int main(void)
{
    for (int i = 0; i < frames; ++i) {
        pcm[i][0] = (float)(i % 13 - 6) / 8;
        pcm[i][1] = (float)(i % 17 - 8) / 8;
    }
    if (!stream()) {
        return 1;
    }
    puts("Verified 4800 stereo frames and 12 buffer releases");
#ifndef SDL_PLATFORM_EMSCRIPTEN
    if (!playback() || !playback()) {
        return 1;
    }
    puts("Dummy playback, pause and restart passed");
#endif
    SDL_Quit();
    return 0;
}
