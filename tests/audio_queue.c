// SPDX-License-Identifier: Zlib
// Exercise SDL's private queue directly. The source oracle is a single
// unbroken recording with format-specific silence outside each segment.
#include "audio/SDL_audioqueue.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { clip_frames = 129, radius = 17, max_frames = 2 * radius + clip_frames, stride_max = 32 };
static Uint8 waveform[clip_frames * stride_max];
static Uint64 windows, bytes;

static void query(SDL_AudioQueue *q, const SDL_AudioSpec *spec, size_t count, bool flushed)
{
    assert(SDL_GetAudioQueueQueued(q) == count);
    void *cursor = SDL_BeginAudioQueueIter(q);
    SDL_AudioSpec current;
    int *map;
    bool stopped;
    assert(cursor);
    assert(SDL_NextAudioQueueIter(q, &cursor, &current, &map, &stopped) == count);
    assert(!cursor && !map && stopped == flushed);
    assert(current.format == spec->format && current.freq == spec->freq && current.channels == spec->channels);
}

static void matrix(SDL_AudioFormat format, int channels, int chunk, int step, bool own)
{
    const SDL_AudioSpec spec = {format, channels, 44100};
    const int stride = SDL_AUDIO_FRAMESIZE(spec);
    const Uint8 silence = format == SDL_AUDIO_U8 ? 128 : 0;
    SDL_AudioQueue *q = SDL_CreateAudioQueue(SDL_max(chunk, stride));
    assert(q && !SDL_GetAudioQueueQueued(q) && !SDL_BeginAudioQueueIter(q));
    assert(!SDL_ResetAudioQueueHistory(q, radius));
    assert(SDL_WriteToAudioQueue(q, &spec, NULL, waveform, 0));
    assert(!SDL_BeginAudioQueueIter(q));
    const int size = clip_frames * stride;
    for (int pos = 0; pos < size;) {
        const int n = SDL_min(1 + pos % 91, size - pos);
        assert(SDL_WriteToAudioQueue(q, &spec, NULL, waveform + pos, n));
        pos += n;
    }
    query(q, &spec, size, false);
    SDL_FlushAudioQueue(q);
    assert(SDL_ResetAudioQueueHistory(q, radius));
    query(q, &spec, size, true);

    Uint8 target[64 + max_frames * stride_max];
    Uint8 scratch[64 + max_frames * stride_max];
    for (int pos = 0; pos < clip_frames;) {
        const int past = (pos * 7 + step) % (radius + 1);
        const int present = SDL_min(step, clip_frames - pos);
        const int future = (pos * 3 + channels) % radius + 1;
        const int length = stride * (past + present + future);
        memset(target, 0xa5, sizeof(target));
        memset(scratch, 0xab, sizeof(scratch));
        const Uint8 *data = SDL_ReadFromAudioQueue(q, own ? target + 32 : NULL, format, channels, NULL,
                                                  past, present, future, scratch + 32, 1.0f);
        assert(data && (!own || data == target + 32));
        for (int i = 0; i < length; ++i) {
            const int offset = (pos - past) * stride + i;
            const Uint8 expected = offset < 0 || offset >= size ? silence : waveform[offset];
            assert(data[i] == expected);
        }
        for (int i = 0; i < 32; ++i) {
            assert(target[i] == 0xa5 && target[i + 32 + length] == 0xa5);
            assert(scratch[i] == 0xab && scratch[i + 32 + length] == 0xab);
        }
        ++windows;
        bytes += length;
        pos += present;
        query(q, &spec, size - pos * stride, true);
    }
    SDL_PopAudioQueueHead(q);
    assert(!SDL_BeginAudioQueueIter(q));
    SDL_DestroyAudioQueue(q);
}

typedef struct Segment {
    int number;
    int *next;
    Uint8 data[2];
} Segment;

static void SDLCALL release(void *user, const void *data, int length)
{
    Segment *segment = user;
    assert(length == 2 && data == segment->data && segment->number == *segment->next);
    ++*segment->next;
    memset(segment->data, 0xde, 2);
}

static void transitions(void)
{
    SDL_AudioQueue *q = SDL_CreateAudioQueue(128);
    const SDL_AudioSpec a = {SDL_AUDIO_U8, 2, 48000};
    const SDL_AudioSpec b = {SDL_AUDIO_S16LE, 1, 44100};
    int order[2] = {1, 0};
    int next = 0;
    Segment parts[40];
    for (size_t i = 0; i < SDL_arraysize(parts); ++i) {
        parts[i] = (Segment){ (int)i, &next, {(Uint8)i, (Uint8)(127 - i)} };
        const bool first = i < 33;
        SDL_AudioTrack *track = SDL_CreateAudioTrack(q, first ? &a : &b, first ? order : NULL,
                                                     parts[i].data, 2, 2, release, &parts[i]);
        assert(track);
        SDL_AddTrackToAudioQueue(q, track);
    }
    order[0] = 0;
    void *iter = SDL_BeginAudioQueueIter(q);
    SDL_AudioSpec current;
    int *map;
    bool flushed;
    assert(SDL_NextAudioQueueIter(q, &iter, &current, &map, &flushed) == 66);
    assert(flushed && current.freq == 48000 && map && map[0] == 1 && map[1] == 0);
    assert(SDL_NextAudioQueueIter(q, &iter, &current, &map, &flushed) == 14);
    assert(!flushed && !iter && current.format == SDL_AUDIO_S16LE && !map);
    assert(SDL_GetAudioQueueQueued(q) == 80);
    assert(SDL_ResetAudioQueueHistory(q, 3));
    Uint8 output[256], scratch[512];
    assert(!SDL_ReadFromAudioQueue(q, output, SDL_AUDIO_U8, 2, NULL, 2, 34, 0, scratch, 1.0f));
    assert(!next && SDL_GetAudioQueueQueued(q) == 80);
    const Uint8 *result = SDL_ReadFromAudioQueue(q, output, SDL_AUDIO_U8, 2, NULL, 2, 32, 3, scratch, 1.0f);
    assert(result == output && next == 31);
    for (int i = 0; i < 37; ++i) {
        const int index = i - 2;
        const bool quiet = index < 0 || index >= 33;
        assert(output[2 * i] == (quiet ? 128 : 127 - index));
        assert(output[2 * i + 1] == (quiet ? 128 : index));
    }
    SDL_PopAudioQueueHead(q);
    assert(next == 33 && SDL_GetAudioQueueQueued(q) == 14);
    assert(SDL_ResetAudioQueueHistory(q, 5));
    assert(!SDL_ReadFromAudioQueue(q, output, b.format, 1, NULL, 1, 3, 5, scratch, 1.0f));
    assert(!SDL_ReadFromAudioQueue(q, output, b.format, 1, NULL, 1, 8, 0, scratch, 1.0f));
    assert(next == 33 && SDL_GetAudioQueueQueued(q) == 14);
    assert(SDL_ReadFromAudioQueue(q, output, b.format, 1, NULL, 5, 1, 0, scratch, 1.0f) == output);
    for (int i = 0; i < 10; ++i) assert(output[i] == 0);
    assert(output[10] == 33 && output[11] == 94);
    SDL_ClearAudioQueue(q);
    assert(next == 40 && !SDL_BeginAudioQueueIter(q));
    SDL_DestroyAudioQueue(q);
    assert(next == 40);
}

static void invalid(void)
{
    SDL_AudioQueue *small = SDL_CreateAudioQueue(8);
    const SDL_AudioSpec surround = { SDL_AUDIO_F32, 8, 44100 };
    assert(!SDL_WriteToAudioQueue(small, &surround, NULL, waveform, 32));
    assert(!SDL_BeginAudioQueueIter(small));
    SDL_DestroyAudioQueue(small);
    SDL_AudioQueue *q = SDL_CreateAudioQueue(64);
    const SDL_AudioSpec spec = { SDL_AUDIO_U8, 1, 44100 };
    Uint8 scratch[64];
    assert(SDL_WriteToAudioQueue(q, &spec, NULL, waveform, 4));
    assert(!SDL_ResetAudioQueueHistory(q, -1));
    assert(SDL_ResetAudioQueueHistory(q, 1));
    assert(!SDL_ReadFromAudioQueue(q, NULL, spec.format, 1, NULL, -1, 2, 0, scratch, 1.0f));
    assert(!SDL_ReadFromAudioQueue(q, NULL, spec.format, 1, NULL, 2, 2, 0, scratch, 1.0f));
    assert(!SDL_ReadFromAudioQueue(q, NULL, spec.format, 1, NULL, 0, 0, 10, scratch, 1.0f));
    assert(!SDL_ReadFromAudioQueue(q, NULL, spec.format, 1, NULL, 0, 2, 0, NULL, 0.5f));
    assert(SDL_GetAudioQueueQueued(q) == 4);
    SDL_FlushAudioQueue(q);
    assert(!SDL_ReadFromAudioQueue(q, NULL, spec.format, 1, NULL, 0, 5, 0, scratch, 1.0f));
    assert(SDL_GetAudioQueueQueued(q) == 4);
    SDL_DestroyAudioQueue(q);
}

int main(void)
{
    const SDL_AudioFormat formats[] = { SDL_AUDIO_U8, SDL_AUDIO_S8, SDL_AUDIO_S16LE, SDL_AUDIO_S16BE,
                                        SDL_AUDIO_S32LE, SDL_AUDIO_S32BE, SDL_AUDIO_F32LE, SDL_AUDIO_F32BE };
    const int chunks[] = {8, 13, 51, 256, 8192};
    const int reads[] = {1, 7, 18, 65, clip_frames};
    for (size_t i = 0; i < sizeof(waveform); ++i) waveform[i] = (Uint8)((i * 137) ^ (i >> 3));
    for (size_t f = 0; f < SDL_arraysize(formats); ++f) {
        for (int channels = 1; channels <= 8; ++channels) {
            for (size_t b = 0; b < SDL_arraysize(chunks); ++b) {
                for (size_t r = 0; r < SDL_arraysize(reads); ++r) {
                    matrix(formats[f], channels, chunks[b], reads[r], false);
                    matrix(formats[f], channels, chunks[b], reads[r], true);
                }
            }
        }
    }
    transitions();
    invalid();
    printf("Validated %llu windows and %llu bytes, flush boundaries and 40 releases\n",
           (unsigned long long)windows, (unsigned long long)bytes);
    return 0;
}
