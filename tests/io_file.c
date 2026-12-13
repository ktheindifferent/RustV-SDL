// SPDX-License-Identifier: Zlib
// Stream callbacks can make short progress repeatedly, or temporarily stall.
#include <SDL3/SDL.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    Uint8 bytes[8200];
    size_t capacity, pos, step;
    int calls, closed;
    bool wait, fail, unknown, fail_close;
} Chunks;

static Sint64 SDLCALL length(void *p)
{
    const Chunks *s = p;
    return s->unknown ? -1 : (Sint64)s->capacity;
}

static size_t SDLCALL block(Chunks *s, size_t want, SDL_IOStatus *status)
{
    ++s->calls;
    assert(s->calls < 10000);
    if (s->wait && (s->calls == 1 || s->calls == 4)) {
        *status = SDL_IO_STATUS_NOT_READY;
        return 0;
    }
    if (s->fail && s->calls == 3) {
        SDL_SetError("fixture stopped");
        *status = SDL_IO_STATUS_ERROR;
        return 0;
    }
    want = SDL_min(want, s->capacity - s->pos);
    if (!want) *status = SDL_IO_STATUS_EOF;
    return SDL_min(s->step, want);
}

static size_t SDLCALL read_chunk(void *p, void *ptr, size_t size, SDL_IOStatus *status)
{
    Chunks *s = p;
    const size_t n = block(s, size, status);
    memcpy(ptr, s->bytes + s->pos, n);
    s->pos += n;
    return n;
}

static size_t SDLCALL write_chunk(void *p, const void *ptr, size_t size, SDL_IOStatus *status)
{
    Chunks *s = p;
    const size_t n = block(s, size, status);
    memcpy(s->bytes + s->pos, ptr, n);
    s->pos += n;
    return n;
}

static bool SDLCALL closed(void *p)
{
    Chunks *s = p;
    ++s->closed;
    if (s->fail_close) return SDL_SetError("flush failed");
    return true;
}

static SDL_IOStream *open_chunks(Chunks *s)
{
    SDL_IOStreamInterface iface;
    SDL_INIT_INTERFACE(&iface);
    iface.size = length;
    iface.read = read_chunk;
    iface.write = write_chunk;
    iface.close = closed;
    SDL_IOStream *io = SDL_OpenIO(&iface, s);
    assert(io);
    return io;
}

#ifndef REFERENCE
static void transfer(size_t count, size_t step, bool unknown, bool wait)
{
    Uint8 expected[8200];
    for (size_t i = 0; i < count; ++i) expected[i] = (Uint8)((i * 13 + i / 255) & 255);
    Chunks s = { .capacity = count, .step = step, .wait = wait, .unknown = unknown };
    const bool closeio = (step & 1) != 0;
    SDL_IOStream *io = open_chunks(&s);
    assert(SDL_SaveFile_IO(io, count ? expected : NULL, count, closeio));
    assert(s.closed == closeio && s.pos == count && !memcmp(s.bytes, expected, count));
    if (!closeio) assert(SDL_CloseIO(io));
    assert(s.closed == 1);

    s.pos = 0;
    s.calls = 0;
    io = open_chunks(&s);
    size_t got = 0xfeca;
    char *data = SDL_LoadFile_IO(io, &got, !closeio);
    assert(data && got == count && !memcmp(data, expected, count) && !data[got]);
    SDL_free(data);
    assert(s.closed == 1 + !closeio);
    if (closeio) assert(SDL_CloseIO(io));
    assert(s.closed == 2);
}

static void failures(void)
{
    Chunks s = { .capacity = 16, .step = 2, .fail = true };
    assert(!SDL_SaveFile_IO(open_chunks(&s), "ABCDEFGH", 8, true));
    assert(s.closed == 1 && s.pos == 4 && !memcmp(s.bytes, "ABCD", 4));
    assert(!strcmp(SDL_GetError(), "fixture stopped"));
    s.pos = 0;
    s.calls = 0;
    size_t size = 77;
    assert(!SDL_LoadFile_IO(open_chunks(&s), &size, true));
    assert(s.closed == 2 && size == 0 && !strcmp(SDL_GetError(), "fixture stopped"));
    assert(!SDL_SaveFile_IO(open_chunks(&s), NULL, 1, true) && s.closed == 3);
    assert(!SDL_SaveFile_IO(NULL, "okay", 4, false));
    assert(!SDL_LoadFile_IO(NULL, &size, false) && !size);
    s.step = 0;
    s.fail = false;
    assert(!SDL_SaveFile_IO(open_chunks(&s), "XYZ", 3, true) && s.closed == 4);
    s.step = 1;
    s.fail_close = true;
    assert(!SDL_SaveFile_IO(open_chunks(&s), "XYZ", 3, true) && s.closed == 5);
    assert(!strcmp(SDL_GetError(), "flush failed"));
}

static void memory_edges(void)
{
    Uint8 example[] = "abcdefgh";
    SDL_IOStream *io = SDL_IOFromMem(example, 8);
    assert(io);
    assert(!SDL_ReadIO(io, example, SDL_SIZE_MAX) && SDL_GetIOStatus(io) == SDL_IO_STATUS_ERROR);
    assert(!SDL_WriteIO(io, example, SDL_SIZE_MAX) && SDL_GetIOStatus(io) == SDL_IO_STATUS_ERROR);
    assert(SDL_TellIO(io) == 0 && !memcmp(example, "abcdefgh", 8));
    assert(SDL_SeekIO(io, SDL_MIN_SINT64, SDL_IO_SEEK_CUR) == 0);
    assert(SDL_SeekIO(io, SDL_MAX_SINT64, SDL_IO_SEEK_END) == 8);
    assert(SDL_SeekIO(io, SDL_MIN_SINT64, SDL_IO_SEEK_END) == 0);
    assert(SDL_ReadIO(io, example + 1, 6) == 6 && !memcmp(example, "aabcdefh", 8));
    assert(SDL_SeekIO(io, 0, SDL_IO_SEEK_SET) == 0);
    assert(SDL_WriteIO(io, example + 1, 7) == 7 && !memcmp(example, "abcdefhh", 8));
    assert(SDL_CloseIO(io));

    io = SDL_IOFromDynamicMem();
    const SDL_PropertiesID props = SDL_GetIOProperties(io);
    assert(SDL_SetNumberProperty(props, SDL_PROP_IOSTREAM_DYNAMIC_CHUNKSIZE_NUMBER, 1));
    assert(SDL_WriteIO(io, "ice", 3) == 3);
    const void *part = SDL_GetPointerProperty(props, SDL_PROP_IOSTREAM_DYNAMIC_MEMORY_POINTER, NULL);
    assert(part && SDL_WriteIO(io, part, 3) == 3);
    part = SDL_GetPointerProperty(props, SDL_PROP_IOSTREAM_DYNAMIC_MEMORY_POINTER, NULL);
    assert(!memcmp(part, "iceice", 6));
    assert(SDL_SetNumberProperty(props, SDL_PROP_IOSTREAM_DYNAMIC_CHUNKSIZE_NUMBER, -1));
    assert(SDL_WriteIO(io, "salt", 4) == 0);
    assert(SDL_TellIO(io) == 6 && SDL_GetIOSize(io) == 6);
    assert(SDL_GetIOStatus(io) == SDL_IO_STATUS_ERROR);
    assert(SDL_GetPointerProperty(props, SDL_PROP_IOSTREAM_DYNAMIC_MEMORY_POINTER, NULL) == part);
    assert(!memcmp(part, "iceice", 6));
    assert(SDL_CloseIO(io));
}
#endif

int main(void)
{
    Chunks s = { .capacity = 8, .step = 2 };
    assert(SDL_SaveFile_IO(open_chunks(&s), "ABCDEFGH", 8, true));
    assert(s.pos == 8 && s.closed == 1 && s.calls == 4);
    assert(fwrite(s.bytes, 1, 8, stdout) == 8);
#ifndef REFERENCE
    assert(!memcmp(s.bytes, "ABCDEFGH", 8));
    const size_t sizes[] = { 0, 1, 3, 8, 63, 1023, 1024, 1025, 4097, 8199 };
    const size_t steps[] = { 1, 2, 3, 31, 1024, 4096 };
    for (size_t i = 0; i < SDL_arraysize(sizes); ++i) {
        for (size_t j = 0; j < SDL_arraysize(steps); ++j) {
            for (int mode = 0; mode < 4; ++mode) {
                transfer(sizes[i], steps[j], (mode & 1) != 0, (mode & 2) != 0);
            }
        }
    }
    failures();
    memory_edges();
#endif
    SDL_Quit();
    return 0;
}
