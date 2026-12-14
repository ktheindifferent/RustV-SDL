// SPDX-License-Identifier: Zlib
// Substitute only the clock and sleep primitives. All conversions and
// precise delay decisions run through the actual SDL timer implementation.
#include <SDL3/SDL.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#ifdef TEST_FIXED_RATE
#include "rustv_sdl.h"

extern rv_SdlTickRate __real_rv_sdl_tick_rate(uint64_t, bool, bool);
rv_SdlTickRate __wrap_rv_sdl_tick_rate(uint64_t hz, bool milliseconds, bool fixed)
{
    (void)fixed;
    return __real_rv_sdl_tick_rate(hz, milliseconds, true);
}
#endif

extern void SDL_InitTicks(void);
extern void SDL_QuitTicks(void);
extern Uint64 SDL_GetTicks_REAL(void);
extern Uint64 SDL_GetTicksNS_REAL(void);
extern void SDL_Delay_REAL(Uint32);
extern void SDL_DelayNS_REAL(Uint64);
extern void SDL_DelayPrecise_REAL(Uint64);

static Uint64 counter, frequency, step, overshoot, last_request;
static unsigned sleeps, reads;
static Uint64 digest = UINT64_C(0xc0ffeed);
static Uint64 seed = UINT64_C(0x726e61564c4453);

static Uint64 random_bits(void)
{
    seed ^= seed << 13;
    seed ^= seed >> 7;
    seed ^= seed << 17;
    return seed;
}

static void hash(Uint64 n)
{
    digest = (digest ^ n) * UINT64_C(0x100000001b3);
}

Uint64 __wrap_SDL_GetPerformanceFrequency_REAL(void)
{
    return frequency;
}

Uint64 __wrap_SDL_GetPerformanceCounter_REAL(void)
{
    assert(++reads < 20000);
    const Uint64 result = counter;
    counter += step;
    return result;
}

void __wrap_SDL_SYS_DelayNS(Uint64 ns)
{
    assert(++sleeps < 500);
    last_request = ns;
    hash(ns);
    // Include early returns, exact sleeps and irregular wake-up delays.
    if (overshoot == UINT64_MAX) {
        counter += ns / 2;
    } else {
        counter += ns + (overshoot ? random_bits() % overshoot : 0);
    }
}

static Uint64 expected(Uint64 elapsed, Uint64 units)
{
#ifdef USE_128BIT_MATH
    const Uint64 scale = (units << 32) / frequency;
    return (Uint64)(((__uint128_t)elapsed * scale) >> 32);
#else
    return (Uint64)((__uint128_t)elapsed * units / frequency);
#endif
}

static void rates(void)
{
    const Uint64 common[] = {1, 2, 3, 24, 60, 120, 1000, 32768, 44100, 48000, 1000000, 3579545,
                              10000000, 24000000, 1000000000, 3500000000, 4294967295};
    for (unsigned i = 0; i < 4096; ++i) {
        SDL_QuitTicks();
        frequency = i < SDL_arraysize(common) ? common[i] : 1 + random_bits() % UINT32_MAX;
        counter = i == 0 ? 0 : (i & 1 ? UINT64_MAX - i : random_bits());
        reads = 0;
        const Uint64 start = counter ? counter : UINT64_MAX;
        SDL_InitTicks();
        const Uint64 edges[] = {0, 1, 2, frequency - 1, frequency, frequency + 1,
                                UINT32_MAX - 1, UINT32_MAX, UINT32_MAX + UINT64_C(1),
                                UINT64_MAX / 2, UINT64_MAX / 2 + 1, UINT64_MAX - 1, UINT64_MAX};
        for (unsigned j = 0; j < 128; ++j) {
            const Uint64 delta = j < SDL_arraysize(edges) ? edges[j] : random_bits();
            counter = start + delta;
            const Uint64 ms = SDL_GetTicks_REAL(), ns = SDL_GetTicksNS_REAL();
            assert(ms == expected(delta, 1000));
            assert(ns == expected(delta, 1000000000));
            hash(ms);
            hash(ns);
        }
    }
    SDL_QuitTicks();
    printf("1048576 conversions %016llx\n", (unsigned long long)digest);
}

static void delays(void)
{
    frequency = 1000000000;
    counter = 123;
    SDL_InitTicks();
    SDL_Delay_REAL(UINT32_MAX);
    assert(last_request == UINT32_MAX * UINT64_C(1000000));
    SDL_DelayNS_REAL(0);
    assert(last_request == 0);

    const Uint64 durations[] = {0, 1, 10, 999999, 1000000, 1000001, 1999999, 2000000, 2000001};
    const Uint64 wake[] = {0, 1234, 350000, 1900000, 8000000, UINT64_MAX};
    for (unsigned i = 0; i < 24000; ++i) {
        step = 500 + random_bits() % 7000;
        const unsigned k = i / SDL_arraysize(wake);
        const Uint64 duration = k < SDL_arraysize(durations) ? durations[k] : random_bits() % 50000000;
        overshoot = wake[i % SDL_arraysize(wake)];
        sleeps = reads = 0;
        const Uint64 before = counter;
        SDL_DelayPrecise_REAL(duration);
        assert(counter - before - step >= duration);
        hash(counter - before);
        hash(sleeps);
        hash(reads);
    }
    printf("24000 precise waits %016llx\n", (unsigned long long)digest);

#ifndef REFERENCE
    // An absolute deadline overflows here in the original implementation.
    // The port measures time elapsed since start, including across wrap.
    step = 1500;
    for (unsigned i = 0; i < 1024; ++i) {
        const Uint64 duration = (Uint64)(i + 1) * 8000;
        overshoot = wake[i % SDL_arraysize(wake)];
        sleeps = reads = 0;
        counter = 123 - duration / 2;
        const Uint64 before = counter;
        SDL_DelayPrecise_REAL(duration);
        assert(counter - before - step >= duration);
    }
#endif
    SDL_QuitTicks();
}

int main(void)
{
    rates();
    delays();
    return 0;
}
