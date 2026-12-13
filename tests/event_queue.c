// SPDX-License-Identifier: Zlib
// Deterministic queue and mask traces, plus an independent check of
// SDL_RegisterEvents' all-or-nothing allocation contract.
#include <SDL3/SDL.h>
#include <assert.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

enum { capacity = SDL_EVENT_LAST - SDL_EVENT_USER + 1, threads = 8 };
static unsigned used[threads];
static Uint32 claims[threads][capacity];
static bool taken[capacity];
static SDL_AtomicInt waiting, start;
static Uint32 state = 0x48c2910a;

static Uint32 random_word(void)
{
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

static void *reserve(void *argument)
{
    const unsigned thread = *(unsigned *)argument;
    SDL_AddAtomicInt(&waiting, 1);
    while (!SDL_GetAtomicInt(&start)) SDL_Delay(1);
    for (unsigned i = 0;; ++i) {
        Uint32 n = 1 + (i * 11 + 7 * thread) % 19;
        Uint32 base = SDL_RegisterEvents((int)n);
        if (!base) {
            n = 1;
            base = SDL_RegisterEvents(1);
        }
        if (!base) break;
        assert(base >= SDL_EVENT_USER && base + n - 1 <= SDL_EVENT_LAST);
        assert(used[thread] + n <= capacity);
        for (Uint32 j = 0; j < n; ++j) claims[thread][used[thread]++] = base + j;
    }
    return NULL;
}

static void registrations(void)
{
    pthread_t handles[threads];
    unsigned ids[threads];
    assert(SDL_RegisterEvents(-1) == 0);
    assert(SDL_RegisterEvents(0) == 0);
    assert(SDL_RegisterEvents(capacity + 1) == 0);
    assert(SDL_RegisterEvents(INT_MAX) == 0);
    assert(SDL_RegisterEvents(1) == SDL_EVENT_USER);
    taken[0] = true;
    assert(SDL_RegisterEvents(capacity) == 0);
    for (unsigned i = 0; i < threads; ++i) {
        ids[i] = i;
        assert(!pthread_create(&handles[i], NULL, reserve, &ids[i]));
    }
    while (SDL_GetAtomicInt(&waiting) < threads) SDL_Delay(1);
    SDL_SetAtomicInt(&start, 1);
    for (unsigned i = 0; i < threads; ++i) {
        assert(!pthread_join(handles[i], NULL));
        for (unsigned j = 0; j < used[i]; ++j) {
            const Uint32 index = claims[i][j] - SDL_EVENT_USER;
            assert(index < capacity && !taken[index]);
            taken[index] = true;
        }
    }
    for (unsigned i = 0; i < capacity; ++i) assert(taken[i]);
    assert(SDL_RegisterEvents(INT_MAX) == 0 && SDL_RegisterEvents(1) == 0);
    printf("allocated %d unique event IDs with %d threads\n", capacity, threads);
}

static void masks(void)
{
    // Exercise every page, word, sign bit and adjacent event.
    for (Uint32 type = 0; type <= 0xffff; ++type) {
        int before = SDL_EventEnabled(type);
        SDL_SetEventEnabled(type, false);
        assert(!SDL_EventEnabled(type));
        int adjacent = SDL_EventEnabled(type ^ 1);
        SDL_SetEventEnabled(type, true);
        assert(SDL_EventEnabled(type));
        printf("mask %u %d %d\n", type, before, adjacent);
    }
    for (Uint32 pad = SDL_EVENT_GAMEPAD_AXIS_MOTION; pad <= SDL_EVENT_GAMEPAD_STEAM_HANDLE_UPDATED; ++pad) {
        for (Uint32 j = SDL_EVENT_JOYSTICK_AXIS_MOTION; j <= SDL_EVENT_JOYSTICK_UPDATE_COMPLETE; ++j) {
            SDL_SetEventEnabled(j, false);
        }
        SDL_SetEventEnabled(pad, false);
        SDL_SetEventEnabled(pad, true);
        unsigned mask = 0;
        for (Uint32 j = SDL_EVENT_JOYSTICK_AXIS_MOTION; j <= SDL_EVENT_JOYSTICK_UPDATE_COMPLETE; ++j) {
            if (SDL_EventEnabled(j)) mask |= 1u << (j - SDL_EVENT_JOYSTICK_AXIS_MOTION);
        }
        printf("pad %u %u\n", pad, mask);
    }
}

static Uint32 kind(void)
{
    Uint32 k = random_word() % 14;
    return k < 3 ? SDL_EVENT_POLL_SENTINEL : k + SDL_EVENT_USER;
}

static void exercise(void)
{
    assert(SDL_Init(SDL_INIT_EVENTS));
    masks();
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    // A null destination counts without writing, even for SDL_GETEVENT.
    // A range miss must leave a caller's output buffer unchanged.
    SDL_Event sample = {0}, output = {0};
    sample.type = SDL_EVENT_USER;
    sample.user.code = 17;
    output.user.code = 999;
    assert(SDL_PushEvent(&sample));
    assert(SDL_PeepEvents(NULL, 0, SDL_PEEKEVENT, 0, SDL_EVENT_LAST) == 1);
    assert(SDL_PeepEvents(NULL, 0, SDL_GETEVENT, 0, SDL_EVENT_LAST) == 1);
    assert(SDL_PeepEvents(&output, 1, SDL_GETEVENT, 0, SDL_EVENT_USER - 1) == 0);
    assert(output.user.code == 999);
    assert(SDL_PeepEvents(&output, 1, SDL_GETEVENT, 0, SDL_EVENT_LAST) == 1);
    assert(output.user.code == 17);
    for (int i = 0; i < 30000; ++i) {
        SDL_Event events[16] = {0};
        const int size = (int)(random_word() % SDL_arraysize(events));
        const int task = (int)(random_word() % 10);
        const Uint32 low = (i % 3 == 0) ? 0 : kind();
        const Uint32 high = (i % 4 == 0) ? SDL_EVENT_LAST : kind();
        int count = 0;
        if (task < 4) {
            for (int n = 0; n < size; ++n) {
                events[n].type = kind();
                events[n].user.code = 16 * i + n;
            }
            count = SDL_PeepEvents(events, size, SDL_ADDEVENT, low, high);
            assert(count == size);
        } else if (task < 6) {
            count = SDL_PeepEvents(events, size, task == 4 ? SDL_PEEKEVENT : SDL_GETEVENT, low, high);
            assert(count >= 0 && count <= size);
        } else if (task == 6) {
            SDL_FlushEvents(low, high);
        } else if (task == 7) {
            SDL_SetEventEnabled(low, false);
            SDL_SetEventEnabled(low, true);
        } else if (task == 8) {
            count = SDL_PollEvent(&events[0]);
        } else {
            count = SDL_PollEvent(NULL);
        }
        int total = SDL_PeepEvents(NULL, 0, SDL_PEEKEVENT, 0, SDL_EVENT_LAST);
        int subset = SDL_PeepEvents(NULL, -1, SDL_GETEVENT, low, high);
        printf("queue %d %d %d %d %d %d", i, task, count, total, subset, SDL_HasEvents(low, high));
        if (task == 4 || task == 5 || task == 8) {
            for (int n = 0; n < count; ++n) {
                printf(" %u:%d", events[n].type, events[n].type >= SDL_EVENT_USER ? events[n].user.code : -1);
            }
        }
        putchar('\n');
    }
    SDL_Quit();
}

int main(int argc, char **argv)
{
    if (argc == 1) exercise();
    else if (!strcmp(argv[1], "reserve")) registrations();
    else if (!strcmp(argv[1], "oversized")) {
        const Uint32 big = SDL_RegisterEvents(capacity + 1);
        printf("%u %u\n", big, SDL_RegisterEvents(1));
    } else return 1;
    return 0;
}
