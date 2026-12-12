// Time actual conversion calls, excluding initialization and allocation.
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>

extern void SDL_SetupAudioResampler(void);
extern void SDL_ChooseAudioConverters(void);
extern Sint64 SDL_GetResampleRate(int, int);
extern Sint64 SDL_GetResamplerInputFrames(Sint64, Sint64, Sint64);
extern void SDL_ResampleAudio(int, const float *, int, float *, int, Sint64, Sint64 *);
extern void ConvertAudio(int, const void *, SDL_AudioFormat, int, const int *,
                         void *, SDL_AudioFormat, int, const int *, void *, float);

enum { FRAMES = 1024, REPEAT = 120 };
static float input[(FRAMES + 32) * 8], output[FRAMES * 8], scratch[FRAMES * 8];

static double elapsed(Uint64 start)
{
    return 1e6 * (double)(SDL_GetPerformanceCounter() - start) /
        (double)SDL_GetPerformanceFrequency() / REPEAT;
}

static void resample(int channels)
{
    const Sint64 rate = SDL_GetResampleRate(44100, 48000);
    const int needed = (int)SDL_GetResamplerInputFrames(FRAMES, rate, 0);
    const Uint64 start = SDL_GetPerformanceCounter();
    for (int j = 0; j < REPEAT; j++) {
        Sint64 pos = 0;
        SDL_ResampleAudio(channels, input + 8 * channels, needed, output, FRAMES, rate, &pos);
    }
    printf("resample-%d %.6f\n", channels, elapsed(start));
}

static void convert(const char *name, SDL_AudioFormat from, int a, SDL_AudioFormat to, int b)
{
    const Uint64 start = SDL_GetPerformanceCounter();
    for (int j = 0; j < REPEAT; j++) {
        ConvertAudio(FRAMES, input, from, a, NULL, output, to, b, NULL, scratch, 1.0f);
    }
    printf("%s %.6f\n", name, elapsed(start));
}

int main(void)
{
    if (!SDL_Init(SDL_INIT_AUDIO)) return 1;
    SDL_ChooseAudioConverters();
    SDL_SetupAudioResampler();
    for (size_t i = 0; i < SDL_arraysize(input); i++) {
        input[i] = (float)(int)(i % 200) / 100.0f - 1.0f;
    }
    for (int i = 0; i < 9; i++) {
        convert("f32-s16", SDL_AUDIO_F32, 2, SDL_AUDIO_S16, 2);
        convert("s16-f32", SDL_AUDIO_S16, 2, SDL_AUDIO_F32, 2);
        convert("stereo-mono", SDL_AUDIO_F32, 2, SDL_AUDIO_F32, 1);
        convert("7.1-stereo", SDL_AUDIO_F32, 8, SDL_AUDIO_F32, 2);
        resample(1);
        resample(2);
        resample(8);
    }
    SDL_Quit();
    return 0;
}
