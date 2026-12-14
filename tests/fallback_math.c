// SPDX-License-Identifier: Zlib
// Test the internal math entry points directly, including the implementations
// that a host providing libm normally leaves unused.
#include <stdint.h>
#include <stdio.h>
#include <string.h>

extern double SDL_uclibc_atan(double);
extern double SDL_uclibc_atan2(double, double);
extern double SDL_uclibc_copysign(double, double);
extern double SDL_uclibc_cos(double);
extern double SDL_uclibc_exp(double);
extern double SDL_uclibc_fabs(double);
extern double SDL_uclibc_floor(double);
extern double SDL_uclibc_fmod(double, double);
extern int SDL_uclibc_isinf(double);
extern int SDL_uclibc_isinff(float);
extern int SDL_uclibc_isnan(double);
extern int SDL_uclibc_isnanf(float);
extern double SDL_uclibc_log(double);
extern double SDL_uclibc_log10(double);
extern double SDL_uclibc_modf(double, double *);
extern double SDL_uclibc_pow(double, double);
extern double SDL_uclibc_scalbln(double, long);
extern double SDL_uclibc_scalbn(double, int);
extern double SDL_uclibc_sin(double);
extern double SDL_uclibc_sqrt(double);
extern double SDL_uclibc_tan(double);

static uint64_t bits = UINT64_C(0x1397ab1e928b6413);

static uint64_t random_word(void)
{
    bits ^= bits << 13;
    bits ^= bits >> 7;
    bits ^= bits << 17;
    return bits;
}

static double number(uint64_t word)
{
    double value;
    memcpy(&value, &word, sizeof(value));
    return value;
}

int main(int argc, char **argv)
{
    // Node treats its normal stdout as text. Write to a binary file when
    // comparing the WebAssembly implementations through Emscripten.
    FILE *out = argc == 2 ? fopen(argv[1], "wb") : stdout;
    if (!out) {
        return 2;
    }
    static const uint64_t edge[] = {
        0, 1, 0x8000000000000000u, 0x8000000000000001u,
        0x000fffffffffffffu, 0x0010000000000000u, 0x8010000000000000u,
        0x3fefffffffffffffu, 0x3ff0000000000000u, 0x3ff0000000000001u,
        0xbff0000000000000u, 0x400921fb54442d18u, 0x7fefffffffffffffu,
        0xffefffffffffffffu, 0x7ff0000000000000u, 0xfff0000000000000u,
        0x7ff8000000000000u, 0x7ff8000000010041u
    };
    const size_t n = sizeof(edge) / sizeof(edge[0]);
    for (size_t i = 0; i < n * n + 32768; ++i) {
        double x = number(i < n * n ? edge[i / n] : random_word());
        double y = number(i < n * n ? edge[i % n] : random_word());
        int exponent = (int)(random_word() % 6001) - 3000;
        if (i >= n * n && (i & 1)) {
            x = ((int)(random_word() & 0x1fffff) - 1048576) / 1024.0;
            y = ((int)(random_word() & 0x1ffff) - 65536) / 4096.0;
        }
        double whole;
        double fraction = SDL_uclibc_modf(x, &whole);
        const double values[] = {
            x, y, exponent,
            SDL_uclibc_atan(x), SDL_uclibc_atan2(x, y), SDL_uclibc_copysign(x, y),
            SDL_uclibc_cos(x), SDL_uclibc_exp(x), SDL_uclibc_fabs(x), SDL_uclibc_floor(x),
            SDL_uclibc_fmod(x, y), SDL_uclibc_isinf(x), SDL_uclibc_isinff((float)x),
            SDL_uclibc_isnan(x), SDL_uclibc_isnanf((float)x), SDL_uclibc_log(x),
            SDL_uclibc_log10(x), fraction, whole, SDL_uclibc_pow(x, y),
            SDL_uclibc_scalbln(x, exponent), SDL_uclibc_scalbn(x, exponent),
            SDL_uclibc_sin(x), SDL_uclibc_sqrt(x), SDL_uclibc_tan(x)
        };
        if (fwrite(values, sizeof(values), 1, out) != 1) {
            return 1;
        }
    }
    return (out == stdout ? fflush(out) : fclose(out)) != 0;
}
