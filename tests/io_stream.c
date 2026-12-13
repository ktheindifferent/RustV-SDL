// SPDX-License-Identifier: Zlib
// Record the public behavior of SDL memory streams, including partial words.
#include <SDL3/SDL.h>
#include <assert.h>
#include <stdio.h>

static Uint32 seed = 0x129b8731;
static unsigned freed;

static Uint32 pick(void)
{
    seed = seed * 1664525u + 1013904223u;
    return seed;
}

static void SDLCALL release(void *p)
{
    ++freed;
    SDL_free(p);
}

static void record(SDL_IOStream *io, Uint64 value, const void *bytes, size_t size)
{
    const char *why = SDL_GetError();
    const Uint64 fields[] = { value, SDL_GetIOStatus(io), (Uint64)SDL_TellIO(io),
                              (Uint64)SDL_GetIOSize(io), size, SDL_strlen(why) };
    assert(fwrite(fields, 1, sizeof(fields), stdout) == sizeof(fields));
    if (size) assert(fwrite(bytes, 1, size, stdout) == size);
    assert(fwrite(why, 1, (size_t)fields[5], stdout) == fields[5]);
}

#define WORD(name, type) do { \
    Uint8 storage[12]; \
    const type original = (type)(0xe17f994baddc5f83ULL); \
    for (size_t n = 0; n <= sizeof(type) + 1; ++n) { \
        SDL_memset(storage, 0xad, sizeof(storage)); \
        SDL_IOStream *io = SDL_IOFromMem(storage + 1, n); \
        assert(io); \
        SDL_ClearError(); \
        const bool ok = SDL_Write##name(io, original); \
        record(io, ok, storage, sizeof(storage)); \
        assert(ok == (n >= sizeof(type))); \
        assert(SDL_SeekIO(io, 0, SDL_IO_SEEK_SET) == 0); \
        type v = (type)19; \
        const bool got = SDL_Read##name(io, &v); \
        assert(got == ok && (!ok || v == original)); \
        record(io, got, &v, sizeof(v)); \
        assert(SDL_SeekIO(io, 0, SDL_IO_SEEK_SET) == 0); \
        const bool skip = SDL_Read##name(io, NULL); \
        assert(skip == ok); \
        record(io, skip, NULL, 0); \
        assert(SDL_CloseIO(io)); \
    } \
} while (0)

static void words(void)
{
    WORD(U8, Uint8); WORD(S8, Sint8);
    WORD(U16LE, Uint16); WORD(U16BE, Uint16);
    WORD(S16LE, Sint16); WORD(S16BE, Sint16);
    WORD(U32LE, Uint32); WORD(U32BE, Uint32);
    WORD(S32LE, Sint32); WORD(S32BE, Sint32);
    WORD(U64LE, Uint64); WORD(U64BE, Uint64);
    WORD(S64LE, Sint64); WORD(S64BE, Sint64);
}

static void trace(int kind, size_t size)
{
    Uint8 mem[136], src[40], dst[42];
    for (size_t i = 0; i < sizeof(mem); ++i) mem[i] = (Uint8)(pick() >> 17);
    for (size_t i = 0; i < sizeof(src); ++i) src[i] = (Uint8)(pick() >> 19);
    SDL_IOStream *io = kind == 0 ? SDL_IOFromMem(mem + 3, size)
                     : kind == 1 ? SDL_IOFromConstMem(mem + 3, size)
                                 : SDL_IOFromDynamicMem();
    assert(io);
    const SDL_PropertiesID props = SDL_GetIOProperties(io);
    assert(props);
    if (kind != 2) {
        assert(SDL_GetPointerProperty(props, SDL_PROP_IOSTREAM_MEMORY_POINTER, NULL) == mem + 3);
        assert(SDL_GetNumberProperty(props, SDL_PROP_IOSTREAM_MEMORY_SIZE_NUMBER, -1) == (Sint64)size);
    } else {
        assert(SDL_SetNumberProperty(props, SDL_PROP_IOSTREAM_DYNAMIC_CHUNKSIZE_NUMBER, size));
    }
    for (unsigned i = 0; i < 160; ++i) {
        const size_t count = pick() % 41;
        const unsigned op = (pick() >> 8) % 8;
        SDL_ClearError();
        if (op < 3) {
            const Sint64 by = (Sint64)(pick() % 401) - 180;
            record(io, (Uint64)SDL_SeekIO(io, by, (SDL_IOWhence)op), NULL, 0);
        } else if (op == 3) {
            size_t length = 0;
            void *all = SDL_LoadFile_IO(io, &length, false);
            assert(all && ((char *)all)[length] == 0);
            record(io, length, all, length + 1);
            SDL_free(all);
        } else if (op < 6) {
            SDL_memset(dst, 0x6b, sizeof(dst));
            const size_t got = SDL_ReadIO(io, dst + 1, count);
            assert(got <= count && dst[0] == 0x6b && dst[got + 1] == 0x6b);
            record(io, got, dst, sizeof(dst));
        } else {
            const size_t wrote = SDL_WriteIO(io, src, count);
            assert(wrote <= count && (kind != 2 || wrote == count));
            const void *storage = kind == 2 ?
                SDL_GetPointerProperty(props, SDL_PROP_IOSTREAM_DYNAMIC_MEMORY_POINTER, NULL) : mem;
            record(io, wrote, storage, kind == 2 ? (size_t)SDL_GetIOSize(io) : sizeof(mem));
        }
        assert(SDL_TellIO(io) >= 0 && SDL_TellIO(io) <= SDL_GetIOSize(io));
    }
    SDL_ClearError();
    record(io, (Uint64)SDL_SeekIO(io, 1, (SDL_IOWhence)123), NULL, 0);
    if (kind == 2 && (size & 1)) {
        void *data = SDL_GetPointerProperty(props, SDL_PROP_IOSTREAM_DYNAMIC_MEMORY_POINTER, NULL);
        assert(SDL_SetPointerProperty(props, SDL_PROP_IOSTREAM_DYNAMIC_MEMORY_POINTER, NULL));
        assert(SDL_CloseIO(io));
        SDL_free(data);
    } else {
        assert(SDL_CloseIO(io));
    }
}

int main(void)
{
    words();
    for (int k = 0; k < 3; ++k) {
        for (size_t size = 0; size <= 128; ++size) trace(k, size);
    }
    for (int k = 0; k < 2; ++k) {
        SDL_IOStream *io = k ? SDL_IOFromMem(NULL, 0) : SDL_IOFromConstMem(NULL, 0);
        assert(io && SDL_GetIOSize(io) == 0 && SDL_TellIO(io) == 0);
        Uint8 v = 1;
        assert(!SDL_ReadU8(io, &v) && !v);
        record(io, v, NULL, 0);
        assert(SDL_CloseIO(io));
        void *mem = SDL_malloc(4);
        io = k ? SDL_IOFromMem(mem, 4) : SDL_IOFromConstMem(mem, 4);
        assert(io && SDL_SetPointerProperty(SDL_GetIOProperties(io),
               SDL_PROP_IOSTREAM_MEMORY_FREE_FUNC_POINTER, (void *)release));
        assert(SDL_CloseIO(io));
    }
    assert(freed == 2);
    SDL_Quit();
    return 0;
}
