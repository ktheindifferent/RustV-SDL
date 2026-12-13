// Compare stream ownership, offsets and samples with the independent
// fixture generator. Only feed valid reference cases to upstream SDL.
#include "SDL_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned serial;
#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "WAVE case %u, line %d, %s. %s\n", serial, __LINE__, #expr, SDL_GetError()); exit(1); } } while (0)

static void policy(Uint32 bits, Uint32 max_chunks)
{
    const char *riff[] = { "ignorezero", "force", "ignore", "maximum" };
    const char *trunc[] = { "dropblock", "dropframe", "strict", "verystrict" };
    const char *fact[] = { "ignore", "truncate", "ignorezero", "strict" };
    char limit[16];
    SDL_snprintf(limit, sizeof(limit), "%u", max_chunks);
    CHECK(SDL_SetHint(SDL_HINT_WAVE_RIFF_CHUNK_SIZE, riff[bits & 3]));
    CHECK(SDL_SetHint(SDL_HINT_WAVE_TRUNCATION, trunc[(bits >> 2) & 3]));
    CHECK(SDL_SetHint(SDL_HINT_WAVE_FACT_CHUNK, fact[(bits >> 4) & 3]));
    CHECK(SDL_SetHint(SDL_HINT_WAVE_CHUNK_LIMIT, limit));
}

static void fixtures(void)
{
    FILE *f = fopen(FIXTURES, "rb");
    CHECK(f);
    Uint32 meta[9];
    while (fread(meta, sizeof(meta), 1, f) == 1) {
        ++serial;
        const Uint32 length = meta[0], count = meta[1];
        Uint8 *input = malloc(length + 1);
        Uint8 *expected = malloc(count + 1);
        CHECK(input && expected);
        CHECK(fread(input, 1, length, f) == length);
        CHECK(fread(expected, 1, count, f) == count);
#ifdef REFERENCE
        if (meta[8] == 0) {
            free(input);
            free(expected);
            continue;
        }
#endif
        policy(meta[5], meta[6]);
        SDL_AudioSpec spec;
        memset(&spec, 0x71, sizeof(spec));
        Uint8 *pcm = expected;
        Uint32 size = 123;
        SDL_IOStream *src = SDL_IOFromConstMem(input, length);
        if (length) CHECK(src);
        SDL_ClearError();
        const bool ok = SDL_LoadWAV_IO(src, false, &spec, &pcm, &size);
        if (meta[2]) {
            CHECK(ok);
            CHECK(size == count);
            CHECK((Uint32)spec.format == meta[2]);
            CHECK((Uint32)spec.channels == meta[3]);
            CHECK((Uint32)spec.freq == meta[4]);
            CHECK(SDL_TellIO(src) == (Sint64)meta[7]);
            if (count) {
                CHECK(pcm);
                CHECK(memcmp(pcm, expected, count) == 0);
                if (meta[8]) CHECK(fwrite(pcm, 1, size, stdout) == size);
            }
            SDL_free(pcm);
        } else {
            CHECK(!ok && SDL_GetError()[0]);
            CHECK(spec.format == 0 && spec.channels == 0 && spec.freq == 0);
            CHECK(!pcm && size == 0);
        }
        if (src) CHECK(SDL_CloseIO(src));
        free(input);
        free(expected);
    }
    CHECK(feof(f));
    CHECK(!fclose(f));
}


#ifndef REFERENCE
typedef struct {
    const Uint8 *mem;
    size_t size;
    size_t position;
    size_t packet;
    size_t stops;
    int fault;
    int closed;
    bool known;
} Reader;

static Sint64 SDLCALL file_size(void *data)
{
    Reader *r = data;
    return r->known ? (Sint64)r->size : -1;
}

static Sint64 SDLCALL file_seek(void *data, Sint64 offset, SDL_IOWhence whence)
{
    Reader *r = data;
    if (whence == SDL_IO_SEEK_CUR) offset += (Sint64)r->position;
    if (whence == SDL_IO_SEEK_END) offset += (Sint64)r->size;
    if (offset < 0 || (Uint64)offset > r->size) return -1;
    r->position = (size_t)offset;
    return offset;
}

static size_t SDLCALL file_read(void *data, void *dst, size_t size, SDL_IOStatus *status)
{
    Reader *r = data;
    if (r->position >= r->stops) {
        if (r->fault == 1) {
            SDL_SetError("Reader failed");
            *status = SDL_IO_STATUS_ERROR;
        } else if (r->fault == 2) {
            *status = SDL_IO_STATUS_NOT_READY;
        } else if (r->fault == 3) {
            *status = SDL_IO_STATUS_READY;
        } else {
            *status = SDL_IO_STATUS_EOF;
        }
        return 0;
    }
    const size_t count = SDL_min(SDL_min(r->stops - r->position, r->packet), size);
    CHECK(count && r->position + count <= r->size);
    memcpy(dst, r->mem + r->position, count);
    r->position += count;
    return count;
}

static bool SDLCALL file_close(void *data)
{
    Reader *r = data;
    ++r->closed;
    return true;
}

static SDL_IOStream *open_reader(Reader *r, bool seekable)
{
    SDL_IOStreamInterface ops;
    SDL_INIT_INTERFACE(&ops);
    ops.read = file_read;
    if (seekable) ops.seek = file_seek;
    ops.size = file_size;
    ops.close = file_close;
    SDL_IOStream *src = SDL_OpenIO(&ops, r);
    CHECK(src);
    return src;
}
#endif

static void streams(void)
{
    size_t length;
    const Uint8 *data = SDL_LoadFile(SAMPLE, &length);
    CHECK(data && length > 2 * 65536);
    const size_t n = length - 44;
    const size_t prefix = 13;
    const size_t total = prefix + length + 4;
    Uint8 *block = calloc(total, 1);
    CHECK(block);
    memcpy(block + prefix, data, length);
    memcpy(block + prefix + length, "next", 4);
    SDL_AudioSpec spec;
    Uint8 *pcm;
    Uint32 got;
    policy(0, 10000);
    CHECK(SDL_LoadWAV(SAMPLE, &spec, &pcm, &got));
    CHECK(got == n && spec.format == SDL_AUDIO_S16LE && spec.freq == 48000 && spec.channels == 1);
    CHECK(memcmp(pcm, data + 44, n) == 0);
    SDL_free(pcm);

    // Read a WAVE inside a container. Leave the next record intact.
    SDL_IOStream *src = SDL_IOFromConstMem(block, total);
    CHECK(src && SDL_SeekIO(src, prefix, SDL_IO_SEEK_SET) == (Sint64)prefix);
    CHECK(SDL_LoadWAV_IO(src, false, &spec, &pcm, &got));
    CHECK(got == n && memcmp(pcm, data + 44, n) == 0);
    SDL_free(pcm);
    char tail[4];
    CHECK(SDL_ReadIO(src, tail, 4) == 4 && memcmp(tail, "next", 4) == 0);
    CHECK(SDL_CloseIO(src));
#ifndef REFERENCE
    // A RIFF-less WAVE is also relative to the stream's original offset.
    for (int i = 0; i < 16; ++i) {
        ++serial;
        const size_t packets[] = { 1, 3, 29, 65537 };
        Reader r = { block, total, prefix + ((i & 4) ? 8 : 0), packets[i % 4], total, 0, 0, (i & 8) != 0 };
        SDL_IOStream *input = open_reader(&r, true);
        CHECK(SDL_LoadWAV_IO(input, false, &spec, &pcm, &got));
        CHECK(got == n && memcmp(pcm, data + 44, n) == 0);
        CHECK(!r.closed && r.position == prefix + length);
        CHECK(SDL_CloseIO(input) && r.closed == 1);
        SDL_free(pcm);
    }
    for (int fault = 0; fault <= 3; ++fault) {
        const size_t stops[] = { 0, 5, 9, 17, 23, 41, 67, 130199, length - 1 };
        for (size_t i = 0; i < SDL_arraysize(stops); ++i) {
            for (int strict = 0; strict < 2; ++strict) {
                ++serial;
                policy(strict ? 8 : 0, 10000);
                Reader r = { data, length, 0, 41, stops[i], fault, 0, false };
                const bool ok = SDL_LoadWAV_IO(open_reader(&r, true), true, &spec, &pcm, &got);
                CHECK(r.closed == 1);
                if (!fault && !strict && stops[i] >= 44) {
                    CHECK(ok && got == (stops[i] - 44) / 2 * 2);
                    CHECK(memcmp(pcm, data + 44, got) == 0);
                    SDL_free(pcm);
                } else {
                    CHECK(!ok && SDL_GetError()[0] && !pcm && !got && !spec.freq);
                }
            }
        }
    }
    for (int i = 0; i < 4; ++i) {
        Reader r = { data, length, 0, 1024, length, 0, 0, true };
        CHECK(!SDL_LoadWAV_IO(open_reader(&r, i != 0), true, i == 1 ? NULL : &spec,
                              i == 2 ? NULL : &pcm, i == 3 ? NULL : &got));
        CHECK(r.closed == 1 && SDL_GetError()[0]);
    }
    pcm = block;
    got = 99;
    CHECK(!SDL_LoadWAV_IO(NULL, false, &spec, &pcm, &got) && !pcm && !got && SDL_GetError()[0]);
    CHECK(!SDL_LoadWAV(SAMPLE ".missing", &spec, &pcm, &got) && !pcm && !got && SDL_GetError()[0]);
#endif
    free(block);
    SDL_free((void *)data);
}

int main(void)
{
    fixtures();
    streams();
    SDL_Quit();
    return 0;
}
