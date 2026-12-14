/* Check the public SDL dispatch ABI against the pinned procedure list.
   SPDX-License-Identifier: Zlib */
#define _GNU_SOURCE
#undef NDEBUG
#define SDL_MAIN_NOIMPL
#define SDL_SLOW_MEMCPY
#define SDL_SLOW_MEMMOVE
#define SDL_SLOW_MEMSET
#include "SDL_build_config.h"
#include "dynapi/SDL_dynapi_unsupported.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_vulkan.h>
#include "core/SDL_core_unsupported.h"
#include "video/SDL_video_unsupported.h"
#include <assert.h>
#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

#define SDL_DYNAPI_PROC(rc, fn, params, args, ret) extern rc SDLCALL fn##_REAL params;
#include "dynapi/SDL_dynapi_procs.h"
#undef SDL_DYNAPI_PROC

typedef struct Functions {
#define SDL_DYNAPI_PROC(rc, fn, params, args, ret) rc (SDLCALL *fn) params;
#include "dynapi/SDL_dynapi_procs.h"
#undef SDL_DYNAPI_PROC
} Functions;

extern Sint32 SDLCALL SDL_DYNAPI_entry(Uint32 version, void *out, Uint32 bytes);

static pthread_barrier_t ready;
static void *first_call(void *unused)
{
    (void)unused;
    int rc = pthread_barrier_wait(&ready);
    assert(rc == 0 || rc == PTHREAD_BARRIER_SERIAL_THREAD);
    for (int i = 0; i < 1000; ++i) {
        assert(SDL_GetVersion() == SDL_VERSION);
        assert(SDL_GetRevision() && !strcmp(SDL_GetPlatform(), "Linux"));
        char buf[40];
        assert(SDL_snprintf(buf, sizeof(buf), "%s %d", "SDL", 3) == 5);
        assert(!strcmp(buf, "SDL 3"));
    }
    return NULL;
}

static void race(void)
{
    pthread_t workers[12];
    assert(!pthread_barrier_init(&ready, NULL, SDL_arraysize(workers)));
    for (size_t i = 0; i < SDL_arraysize(workers); ++i) {
        assert(!pthread_create(&workers[i], NULL, first_call, NULL));
    }
    for (size_t i = 0; i < SDL_arraysize(workers); ++i) {
        assert(!pthread_join(workers[i], NULL));
    }
    assert(!pthread_barrier_destroy(&ready));
}

static void verify_slots(void)
{
    Functions local;
    size_t checked = 0;
    assert(SDL_DYNAPI_entry(2, &local, sizeof(local)) == 0);
#define SDL_DYNAPI_PROC(rc, fn, params, args, ret) assert(local.fn == fn##_REAL); ++checked;
#include "dynapi/SDL_dynapi_procs.h"
#undef SDL_DYNAPI_PROC
    assert(checked == 1270);
    assert(sizeof(local) == checked * sizeof(void *));
    Uint8 bytes[sizeof(local) + 1];
    memset(bytes, 0x5a, sizeof(bytes));
    assert(SDL_DYNAPI_entry(1, bytes, sizeof(local)) < 0);
    assert(SDL_DYNAPI_entry(3, bytes, sizeof(local)) < 0);
    assert(SDL_DYNAPI_entry(2, bytes, sizeof(bytes)) < 0);
    for (size_t i = 0; i < sizeof(bytes); ++i) {
        assert(bytes[i] == 0x5a);
    }
    for (size_t n = 0; n <= sizeof(local); ++n) {
        assert(SDL_DYNAPI_entry(2, bytes, (Uint32)n) == 0);
        assert(!memcmp(bytes, &local, n));
        assert(bytes[n] == 0x5a);
    }
    printf("Matched %zu API slots and %zu prefixes\n", checked, sizeof(local) + 1);
}

int main(int argc, char **argv)
{
    race();
    if (argc == 2) {
        /* A different SDL shared library owns a different static string.
           Check that the public trampoline selected that library. */
        void *handle = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
        assert(handle);
        const char *(*revision)(void) = (const char *(*)(void))dlsym(handle, "SDL_GetRevision");
        assert(revision && revision() != SDL_GetRevision_REAL());
        assert(SDL_GetRevision() == revision());
        dlclose(handle);
        puts("Selected external SDL provider");
    } else {
        assert(SDL_GetRevision() == SDL_GetRevision_REAL());
        verify_slots();
    }
    return 0;
}
