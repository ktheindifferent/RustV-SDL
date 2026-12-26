// Exercise SDL's internal converters, including in-place and unaligned SIMD tails.
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void SDL_ChooseAudioConverters(void);
extern void ConvertAudioToFloat(float *, const void *, int, SDL_AudioFormat);
extern void ConvertAudioFromFloat(void *, const float *, int, SDL_AudioFormat);
extern void ConvertAudioSwapEndian(void *, const void *, int, int);
extern void ConvertAudio(int, const void *, SDL_AudioFormat, int, const int *,
                         void *, SDL_AudioFormat, int, const int *, void *, float);
extern bool SDL_ChannelMapIsBogus(const int *, int);
extern bool SDL_ChannelMapIsDefault(const int *, int);
extern void SDL_SetupAudioResampler(void);
extern Sint64 SDL_GetResampleRate(int, int);
extern int SDL_GetResamplerHistoryFrames(void);
extern int SDL_GetResamplerPaddingFrames(Sint64);
extern Sint64 SDL_GetResamplerInputFrames(Sint64, Sint64, Sint64);
extern Sint64 SDL_GetResamplerOutputFrames(Sint64, Sint64, Sint64 *);
extern void SDL_ResampleAudio(int, const float *, int, float *, int, Sint64, Sint64 *);

#include "audio_data.h"

static int internal(int trial)
{
    enum { CAP = 1104 };
    Uint32 input[CAP / 4], output[CAP / 4], saved[CAP / 4];
    int op = trial % 3;
    int n = trial < 66 * 48 ? trial / 48 : (int)(word() % 257);
    const bool overlap = (trial / 3) % 2 != 0;
    SDL_AudioFormat f = formats[(trial / 6) % SDL_arraysize(formats)];
    if (op != 2 && f == SDL_AUDIO_F32) f = SDL_AUDIO_F32 ^ SDL_AUDIO_MASK_BIG_ENDIAN;
    if (op == 2 && SDL_AUDIO_BYTESIZE(f) == 1) f = SDL_AUDIO_S16;
    int first = 8 + 4 * (int)(word() % 4);
    int second = overlap ? first : 8 + 4 * (int)(word() % 4);
    Uint8 *src = (Uint8 *)input + first;
    Uint8 *buffer = (Uint8 *)(overlap ? input : output);
    Uint8 *dst = buffer + second;
    memset(input, 0xa3, CAP);
    memset(output, 0xd7, CAP);
    fill(src, n, op == 1 ? SDL_AUDIO_F32 : f, true);
    memcpy(saved, buffer, CAP);
    if (op == 0) ConvertAudioToFloat((float *)dst, src, n, f);
    if (op == 1) ConvertAudioFromFloat(dst, (const float *)src, n, f);
    if (op == 2) ConvertAudioSwapEndian(dst, src, n, SDL_AUDIO_BITSIZE(f));
    int size = n * (op == 0 ? 4 : SDL_AUDIO_BYTESIZE(f));
    int end = second + size;
    if (memcmp(saved, buffer, second) || memcmp((Uint8 *)saved + end, buffer + end, CAP - end)) {
        fprintf(stderr, "converter wrote outside its range at trial %d\n", trial);
        return 1;
    }
    printf("%d op=%d format=%04x n=%d overlap=%d\n", size, op, f, n, overlap);
    return fwrite(dst, 1, size, stdout) != (size_t)size;
}

static const int *make_map(int *map, int channels)
{
    const Uint32 choice = word() % 6;
    if (choice == 0) return NULL;
    for (int i = 0; i < channels; i++) {
        switch (choice) {
            case 1: map[i] = i; break;
            case 2: map[i] = channels - i - 1; break;
            case 3: map[i] = -1; break;
            default: map[i] = (int)(word() % (channels + 1)) - 1; break;
        }
    }
    return map;
}

static int pipeline(int trial)
{
    const float gains[] = {1.0f, 0.0f, 0.5f, 1.0f, 1.75f, 0.00001f, 1.0f, 2.5f};
    const int a = 1 + (trial >> 6) % 8;
    const int b = 1 + (trial >> 9) % 8;
    SDL_AudioFormat src = formats[trial & 7], dst = formats[trial >> 3 & 7];
    int frames = (int)(word() % 65);
    int from[8], to[8];
    const int *input_map = make_map(from, a), *output_map = make_map(to, b);
    const float gain = gains[word() % SDL_arraysize(gains)];
    const int pattern = word() % 6;
    enum { CAP = 66 * 8 };
    Uint32 in[CAP], out[CAP], work[CAP], saved[CAP];
    memset(in, 0x55, sizeof(in));
    memset(out, 0xdd, sizeof(out));
    memset(work, 0xaa, sizeof(work));
    Uint32 *input = in + 1;
    Uint32 *output = (pattern < 2 ? in : out) + 1;
    Uint32 *scratch = (pattern == 0 || pattern == 2) ? NULL :
                      (pattern == 3 ? input : pattern == 4 ? output : work + 1);
    fill((Uint8 *)input, frames * a, src, false);
    memcpy(saved, output - 1, sizeof(saved));
    ConvertAudio(frames, input, src, a, input_map, output, dst, b, output_map, scratch, gain);
    int size = frames * b * SDL_AUDIO_BYTESIZE(dst);
    int used = (!scratch || scratch == output) ? frames * SDL_max(a, b) * 4 : size;
    if (output[-1] != saved[0] || memcmp((Uint8 *)output + used, (Uint8 *)(saved + 1) + used,
                                         sizeof(saved) - 4 - used)) {
        fprintf(stderr, "pipeline overrun at trial %d\n", trial);
        return 1;
    }
    int slot = (int)(word() % a);
    from[slot] = (int)(word() % (a + 6)) - 3;
    printf("%d src=%04x/%d dst=%04x/%d frames=%d gain=%g alias=%d maps=%d%d%d%d\n",
           size, src, a, dst, b, frames, gain, pattern,
           SDL_ChannelMapIsBogus(input_map, a), SDL_ChannelMapIsDefault(input_map, a),
           SDL_ChannelMapIsBogus(output_map, b), SDL_ChannelMapIsDefault(output_map, b));
    return fwrite(output, 1, size, stdout) != (size_t)size;
}

static int rates(int trial)
{
    const int values[] = {1, 2, 3, 17, 1000, 8000, 16000, 44100, 48000, 192000, 1000000};
    const Sint64 lengths[] = {-7, -1, 0, 1, 2, 3, 4, 6, 7, 8, 65536, 2147483647, 2147483648LL,
                              4294967296LL, 0x7fffffffffffffffLL};
    const int count = SDL_arraysize(values);
    const int from = values[trial % count];
    const int to = values[(trial / count) % count];
    const Sint64 rate = SDL_GetResampleRate(from, to);
    const Sint64 n = trial < (int)SDL_arraysize(lengths) * count * count ?
                     lengths[trial / (count * count)] : (Sint64)word();
    Sint64 pos = (Sint64)word() - 0x100000000LL;
    if (trial & 1) pos = word();
    if (trial % 5 == 0) pos = 0;
    const Sint64 needed = SDL_GetResamplerInputFrames(n < 0 ? 0 : n, rate, pos);
    const Sint64 produced = SDL_GetResamplerOutputFrames(n, rate, &pos);
    printf("0 rate=%" SDL_PRIs64 " frames=%" SDL_PRIs64 ":%" SDL_PRIs64
           " pos=%" SDL_PRIs64 " pad=%d:%d:%d\n", rate, needed, produced, pos,
           SDL_GetResamplerHistoryFrames(), SDL_GetResamplerPaddingFrames(0),
           SDL_GetResamplerPaddingFrames(rate));
    return 0;
}

static int resample(int trial)
{
    const int channels = 1 + trial % 8;
    const int frequency[] = {8000, 11025, 22050, 32000, 44100, 48000, 88200, 96000, 192000};
    const int from = frequency[word() % SDL_arraysize(frequency)];
    const int to = frequency[word() % SDL_arraysize(frequency)];
    const int n = (int)(word() % 47) + 1;
    const Sint64 rate = SDL_GetResampleRate(from, to);
    Sint64 pos = (Sint64)word() - 0x100000000LL;
    if (trial % 4 == 1) pos = word();
    if (trial % 4 == 2) pos = rate - 1;
    if (trial % 4 == 3) pos = (trial / 4 % 8) * 0x20000000LL;
    const int frames = (int)SDL_GetResamplerInputFrames(n, rate, pos);
    const int padding = SDL_GetResamplerPaddingFrames(rate);
    const int total = (frames + 2 * padding) * channels;
    float input[1200 * 8], output[48 * 8];
    if (total > (int)SDL_arraysize(input) || frames < 0) return 1;
    fill((Uint8 *)input, total, SDL_AUDIO_F32, false);
    memset(output, 0xfa, sizeof(output));
    SDL_ResampleAudio(channels, input + padding * channels, frames, output + 1, n, rate, &pos);
    Uint32 before, after;
    memcpy(&before, output, 4);
    memcpy(&after, output + 1 + channels * n, 4);
    if (before != 0xfafafafa || after != before) return 1;
    const int size = 4 * n * channels;
    printf("%d ch=%d %dHz to %dHz frames=%d/%d pos=%" SDL_PRIs64 "\n",
           size, channels, from, to, frames, n, pos);
    return fwrite(output + 1, 1, size, stdout) != (size_t)size;
}

static int conversion(int trial)
{
    const int rates[] = {8000, 11025, 22050, 32000, 44100, 48000, 88200, 96000};
    SDL_AudioSpec src = {formats[trial & 7], 1 + (trial >> 6) % 8, 44100};
    SDL_AudioSpec dst = {formats[trial >> 3 & 7], 1 + (trial >> 9) % 8, 44100};
    int frames = 1 + (int)(word() % 89);
    if (trial >= 4096) {
        src.freq = rates[word() % SDL_arraysize(rates)];
        dst.freq = rates[word() % SDL_arraysize(rates)];
    }
    Uint32 input[89 * 8];
    Uint8 *data = NULL;
    int n = 0;
    fill((Uint8 *)input, frames * src.channels, src.format, false);
    if (!SDL_ConvertAudioSamples(&src, (const Uint8 *)input, SDL_AUDIO_FRAMESIZE(src) * frames,
                                 &dst, &data, &n)) {
        fprintf(stderr, "conversion failed at trial %d: %s\n", trial, SDL_GetError());
        return 1;
    }
    printf("%d src=%04x/%d/%d dst=%04x/%d/%d frames=%d\n", n, src.format, src.channels,
           src.freq, dst.format, dst.channels, dst.freq, frames);
    int rc = n && fwrite(data, 1, n, stdout) != (size_t)n;
    SDL_free(data);
    return rc;
}

static bool explicit_map;

// Split one stream at arbitrary frame boundaries. Read some output before
// flushing, then drain the remainder a few frames at a time. This catches
// cursor errors hidden by one-shot conversions.
static int stream(int trial)
{
    const int frequency[] = {11025, 22050, 32000, 44100, 48000};
    const float gains[] = {0.0f, 0.3f, 1.0f, 1.25f};
    const float speeds[] = {0.75f, 0.9375f, 1.0f, 1.0625f, 1.25f};
    SDL_AudioSpec src = {formats[trial & 7], 1 + (trial >> 6) % 8, frequency[word() % 5]};
    SDL_AudioSpec dst = {formats[trial >> 3 & 7], 1 + (trial >> 9) % 8, frequency[word() % 5]};
    const int a = SDL_AUDIO_FRAMESIZE(src);
    const int b = SDL_AUDIO_FRAMESIZE(dst);
    const int frames = 1 + (int)(word() % 97);
    int from[8], to[8];
    const int *src_map = make_map(from, src.channels), *dst_map = make_map(to, dst.channels);
    const float gain = gains[word() % SDL_arraysize(gains)];
    const float speed = speeds[word() % SDL_arraysize(speeds)];
    Uint32 input[97 * 8], output[640 * 8];
    fill((Uint8 *)input, frames * src.channels, src.format, false);
    // Independently arrange native floats before stock SDL sees the samples.
    // A resampler's direct view can bypass the input map only if the
    // channel count is unchanged on entry. Downmixing always uses scratch.
    // Keep that path intact because its aliasing affects ARM64 rounding.
    if (explicit_map && src_map && src.format == SDL_AUDIO_F32 && src.channels <= dst.channels &&
        (int)(src.freq * speed) != dst.freq) {
        for (int i = 0; i < frames; ++i) {
            Uint32 original[8];
            Uint32 *frame = input + i * src.channels;
            memcpy(original, frame, (size_t)a);
            for (int lane = 0; lane < src.channels; ++lane) {
                const int index = src_map[lane];
                frame[lane] = index < 0 ? 0 : original[index];
            }
        }
        src_map = NULL;
    }
    SDL_AudioStream *s = SDL_CreateAudioStream(&src, &dst);
    if (!s || !SDL_SetAudioStreamGain(s, gain) || !SDL_SetAudioStreamFrequencyRatio(s, speed) ||
        (src_map && !SDL_SetAudioStreamInputChannelMap(s, src_map, src.channels)) ||
        (dst_map && !SDL_SetAudioStreamOutputChannelMap(s, dst_map, dst.channels))) goto failed;
    int position = 0, size = 0;
    Uint32 trace = 0;
    while (position < frames) {
        int block = 1 + (int)(word() % 29);
        if (block > frames - position) block = frames - position;
        if (!SDL_PutAudioStreamData(s, (Uint8 *)input + a * position, block * a)) goto failed;
        position += block;
        if (position == frames && !SDL_FlushAudioStream(s)) goto failed;
        do {
            int available = SDL_GetAudioStreamAvailable(s);
            if (available < 0 || available > (int)sizeof(output) - size) goto failed;
            trace = trace * 127u + (Uint32)available;
            if (!available) break;
            int request = (1 + (int)(word() % 17)) * b;
            int read = SDL_min(available, request);
            if (SDL_GetAudioStreamData(s, (Uint8 *)output + size, read) != read) goto failed;
            size += read;
        } while (position == frames);
    }
    SDL_DestroyAudioStream(s);
    printf("%d ch=%d/%d rates=%d/%d frames=%d gain=%g speed=%g trace=%08x\n",
           size, src.channels, dst.channels, src.freq, dst.freq, frames, gain, speed, trace);
    return fwrite(output, 1, size, stdout) != (size_t)size;
failed:
    fprintf(stderr, "stream failed at trial %d: %s\n", trial, SDL_GetError());
    SDL_DestroyAudioStream(s);
    return 1;
}

int main(int argc, char **argv)
{
    if (argc != 3 || !SDL_Init(SDL_INIT_AUDIO)) return 2;
    int n = atoi(argv[2]);
    SDL_ChooseAudioConverters();
    SDL_SetupAudioResampler();
    printf("0 sse2=%d neon=%d\n", SDL_HasSSE2(), SDL_HasNEON());
    int (*probe)(int) = conversion;
    if (!strcmp(argv[1], "internal")) probe = internal;
    if (!strcmp(argv[1], "pipeline")) probe = pipeline;
    if (!strcmp(argv[1], "rates")) probe = rates;
    if (!strcmp(argv[1], "resample")) probe = resample;
    if (!strcmp(argv[1], "stream")) probe = stream;
    if (!strcmp(argv[1], "mapped")) {
        explicit_map = true;
        probe = stream;
    }
    for (int i = 0; i < n; i++) {
        if (probe(i) != 0) return 1;
    }
    SDL_Quit();
    return ferror(stdout) != 0;
}
