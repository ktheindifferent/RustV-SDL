// SPDX-License-Identifier: Zlib
// Check the public APIs in two static builds with identical inputs.
#include <SDL3/SDL.h>
#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>

extern Sint64 SDL_CivilToDays(int year, int month, int day, int *weekday, int *ordinal);

static uint64_t state = UINT64_C(0x61caf9ce38fdea70);

static uint64_t random64(void)
{
    state ^= state << 13;
    state ^= state >> 7;
    state ^= state << 17;
    return state;
}

static void civil(void)
{
    // Start before year zero and reach the known epoch by counting days.
    Sint64 cursor = SDL_CivilToDays(-800, 1, 1, NULL, NULL);
    int days = 0, midday = 0;
    const int lengths[] = { 31,28,31,30,31,30,31,31,30,31,30,31 };
    for (int y = -800; y < 2400; ++y) {
        const int leap = !(y % 4) && (y % 100 || !(y % 400));
        int ordinal = 0;
        if (y == 1970) assert(cursor == 0);
        for (int m = 1; m <= 12; ++m) {
            const int length = lengths[m - 1] + (m == 2 && leap);
            assert(SDL_GetDaysInMonth(y, m) == length);
            for (int d = 1; d <= length; ++d, ++cursor, ++ordinal, ++days) {
                const int weekday = (int)((cursor % 7 + 11) % 7);
                int got_weekday = -1, got_ordinal = -1;
                assert(SDL_CivilToDays(y, m, d, &got_weekday, &got_ordinal) == cursor);
                assert(got_weekday == weekday && got_ordinal == ordinal);
                assert(SDL_GetDayOfWeek(y, m, d) == weekday);
                assert(SDL_GetDayOfYear(y, m, d) == ordinal);
                if (cursor < -106751 || cursor > 106751) continue;
                // Check a signed offset, fractional seconds and leap second 60.
                const int offset = (int)(random64() % 79201) - 39600;
                const int second = (int)(random64() % 61);
                const int ns = (int)(random64() % 1000000000);
                const SDL_DateTime date = {y, m, d, 12, 0, second, ns, 900, offset};
                const Sint64 seconds = cursor * 86400 + 43200 + second - offset;
                if (seconds > 9223372035 || seconds < -9223372035) continue;
                SDL_Time ticks;
                assert(SDL_DateTimeToTime(&date, &ticks));
                assert(ticks == seconds * 1000000000 + ns);
                SDL_DateTime back;
                const SDL_Time noon = (cursor * 86400 + 43200) * 1000000000LL;
                assert(SDL_TimeToDateTime(noon, &back, false));
                assert(back.year == y && back.month == m && back.day == d);
                assert(back.hour == 12 && back.minute == 0 && back.second == 0);
                assert(back.day_of_week == weekday && !back.nanosecond && !back.utc_offset);
                ++midday;
            }
        }
        assert(ordinal == 365 + leap);
    }
    printf("%d Gregorian dates and %d noon conversions\n", days, midday);
}

static void files(void)
{
    const Sint64 bounds[] = {INT64_MIN, INT64_MIN+1, -101, -100, -99, -1, 0, 1, 99,
                              100, 101, INT64_MAX-1, INT64_MAX};
    for (int i = 0; i < 100000; ++i) {
        const Sint64 nanos = i < (int)SDL_arraysize(bounds) ? bounds[i] : (Sint64)random64();
        Uint32 low, high;
        SDL_TimeToWindows(nanos, &low, &high);
        assert((((Uint64)high << 32) | low) == (Uint64)(nanos / 100 + 116444736000000000LL));
        assert(SDL_TimeFromWindows(low, high) == (nanos / 100) * 100);
        Uint32 x, y;
        SDL_TimeToWindows(nanos, &x, NULL);
        SDL_TimeToWindows(nanos, NULL, &y);
        SDL_TimeToWindows(nanos, NULL, NULL);
        assert(x == low && y == high);
        const Uint64 raw = random64();
        const SDL_Time got = SDL_TimeFromWindows((Uint32)raw, (Uint32)(raw >> 32));
        const Sint64 clipped = raw > UINT64_C(208678456368547758) ? INT64_MAX / 100 :
                               raw < UINT64_C(24211015631452242) ? INT64_MIN / 100 :
                               (Sint64)raw - 116444736000000000LL;
        assert(got == clipped * 100);
    }
    puts("100000 FILETIME pairs");
}

static void invalid(void)
{
    SDL_DateTime date = {2024, 2, 29, 0, 0, 0, 0, -1, 0};
    SDL_Time ticks = 51;
    SDL_DateFormat fmt;
    SDL_TimeFormat clock;
    assert(SDL_GetDateTimeLocalePreferences(&fmt, &clock));
    assert(SDL_GetDateTimeLocalePreferences(NULL, NULL));
    assert(!SDL_TimeToDateTime(0, NULL, false));
    assert(!SDL_DateTimeToTime(NULL, &ticks));
    assert(!SDL_DateTimeToTime(&date, NULL));
    int *fields[] = { &date.month, &date.day, &date.hour, &date.minute, &date.second, &date.nanosecond };
    int minimum[] = { 1, 1, 0, 0, 0, 0 };
    int maximum[] = { 12, 29, 23, 59, 60, 999999999 };
    for (int i = 0; i < 6; ++i) {
        const int previous = *fields[i];
        int bad[] = { INT_MIN, minimum[i] - 1, maximum[i] + 1, INT_MAX };
        for (int j = 0; j < 4; ++j) {
            *fields[i] = bad[j];
            SDL_ClearError();
            assert(!SDL_DateTimeToTime(&date, &ticks));
            assert(*SDL_GetError() && ticks == 51);
        }
        *fields[i] = previous;
    }
    assert(SDL_GetDaysInMonth(2000, -1) == -1 && SDL_GetDaysInMonth(2000, 13) == -1);
    assert(SDL_GetDayOfYear(1900, 2, 29) == -1);
    assert(SDL_GetDayOfWeek(2000, 2, 30) == -1);
    assert(SDL_GetDayOfYear(2000, 0, 0) == -1);
    assert(SDL_GetDayOfWeek(2000, 13, 1) == -1);
#ifndef REFERENCE
    assert(SDL_GetDayOfYear(INT_MIN, 2, 29) == 59);
    assert(SDL_GetDayOfYear(INT_MAX, 12, 31) == 364);
    date.year = INT_MIN;
    assert(!SDL_DateTimeToTime(&date, &ticks) && ticks == INT64_MIN);
    date.year = INT_MAX;
    date.month = 12;
    assert(!SDL_DateTimeToTime(&date, &ticks) && ticks == INT64_MAX);
    date.year = 1970;
    date.utc_offset = INT_MIN;
    assert(SDL_DateTimeToTime(&date, &ticks) && ticks == (362LL * 86400 - INT_MIN) * 1000000000LL);
#endif
    puts("Malformed fields, null pointers and locale defaults");
}

int main(void)
{
    civil();
    files();
    invalid();
    return 0;
}
