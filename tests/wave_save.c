// Compare each emitted file with an independently assembled RIFF, then
// pass the same bytes to the SDL decoder and compare decoded samples.
#include "SDL_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned serial;
#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "WAVE save %u, line %d, %s. %s\n", serial, __LINE__, #expr, SDL_GetError()); exit(1); } } while (0)

#ifndef REFERENCE
#include "rustv_sdl.h"

static void limits(void)
{
    const rv_SdlAudioSpec good = { 8, 1, 44100 };
    const rv_SdlAudioSpec bad[] = {
        { 17, 1, 44100 }, { 8, 9, 44100 }, { 8, 0, 44100 },
        { 8, 1, 7999 }, { 8, 1, 192001 }, { 0x8010, 1, 44100 },
    };
    for (size_t i = 0; i < SDL_arraysize(bad); ++i) {
        CHECK(!rv_sdl_wave_size(3, bad[i]));
    }
    CHECK(rv_sdl_wave_size(0, good) == 44);
    CHECK(rv_sdl_wave_size(0xffffffd2, good) == 0xfffffffe);
    CHECK(!rv_sdl_wave_size(0xffffffd3, good));
    CHECK(!rv_sdl_wave_size(SDL_MAX_UINT64, good));
}

static void encode(Uint32 *meta, Uint8 *raw, Uint8 *file)
{
    const size_t count = meta[4], size = meta[5];
    const rv_SdlAudioSpec spec = { meta[2], meta[0], meta[1] };
    CHECK(rv_sdl_wave_size(count, spec) == size);
    Uint8 *block = malloc(size + 10);
    CHECK(block);
    memset(block, 0x39, size + 10);
    RustV_Buffer dst = { block + 5, size - 1 };
    RustV_View src = { raw, count };
    CHECK(!rv_sdl_wave_encode(dst, src, spec));
    dst.size = size + 1;
    CHECK(!rv_sdl_wave_encode(dst, src, spec));
    for (size_t i = 0; i < size + 10; ++i) CHECK(block[i] == 0x39);

    dst.size = size;
    CHECK(rv_sdl_wave_encode(dst, src, spec));
    CHECK(memcmp(file, dst.data, size) == 0);
    memset(dst.data, 0xff, size);
    memcpy(dst.data, raw, count);
    src.data = dst.data;
    CHECK(rv_sdl_wave_encode(dst, src, spec));
    CHECK(memcmp(file, dst.data, size) == 0);
    for (size_t i = 0; i < 5; ++i) CHECK(block[i] == 0x39 && block[size + 5 + i] == 0x39);
    free(block);
}
#endif

int main(void)
{
#ifndef REFERENCE
    limits();
#endif
    FILE *f = fopen(FIXTURES, "rb");
    CHECK(f);
    Uint32 meta[6];
    while (fread(meta, sizeof(meta), 1, f) == 1) {
        ++serial;
        const size_t n = meta[4], length = meta[5];
        Uint8 *record = malloc(n * 2 + length);
        CHECK(record && fread(record, n * 2 + length, 1, f) == 1);
        Uint8 *file = record + n;
#ifndef REFERENCE
        encode(meta, record, file);
#endif
        SDL_IOStream *io = SDL_IOFromConstMem(file, length);
        SDL_AudioSpec spec;
        Uint8 *pcm;
        Uint32 count;
        CHECK(io && SDL_LoadWAV_IO(io, true, &spec, &pcm, &count));
        CHECK((Uint32)spec.channels == meta[0] && (Uint32)spec.freq == meta[1]);
        CHECK((Uint32)spec.format == meta[3] && count == n);
        CHECK(!count || memcmp(pcm, file + length, count) == 0);
        SDL_free(pcm);
        free(record);
    }
    CHECK(feof(f) && !fclose(f));
    SDL_Quit();
    return 0;
}
