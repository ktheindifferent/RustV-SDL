/* Exercise the Android battery intent through SDL's public API.
   SPDX-License-Identifier: Zlib */
#undef NDEBUG
#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <assert.h>
#include <stdio.h>

extern void AndroidTestBattery(int source, int present, int status, int level);

static void check(SDL_PowerState expected, int percent)
{
    int seconds = 0;
    int value = 0;
    assert(SDL_GetPowerInfo(&seconds, &value) == expected);
    assert(seconds == -1 && value == percent);
    assert(SDL_GetPowerInfo(NULL, NULL) == expected);
}

int main(void)
{
    AndroidTestBattery(0, 1, 3, 75);
    check(SDL_POWERSTATE_ON_BATTERY, 75);
    AndroidTestBattery(2, 1, 2, 34);
    check(SDL_POWERSTATE_CHARGING, 34);
    AndroidTestBattery(1, 1, 5, 100);
    check(SDL_POWERSTATE_CHARGED, 100);
    AndroidTestBattery(1, 0, 1, 0);
    check(SDL_POWERSTATE_NO_BATTERY, -1);
    puts("Android power, charging, full and missing battery passed");
    return 0;
}
