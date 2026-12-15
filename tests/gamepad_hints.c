// SPDX-License-Identifier: Zlib
// Exercise the public mapping database without opening a device.
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(x) do { \
    if (!(x)) { \
        fprintf(stderr, "mapping check at line %d: %s (%s)\n", __LINE__, #x, SDL_GetError()); \
        exit(1); \
    } \
} while (0)

static void mapping(int n, const char *fields, int expected)
{
    char guid[33], definition[512];
    SDL_snprintf(guid, sizeof(guid), "03000000f00d0000%04x000001000000", n);
    SDL_snprintf(definition, sizeof(definition), "%s,Panel %d,a:b0,b:b1,leftx:a1,%s", guid, n, fields);
    const int result = SDL_AddGamepadMapping(definition);
    if (result != expected) {
        fprintf(stderr, "case %d returned %d, expected %d\n", n, result, expected);
        exit(1);
    }
    if (result == 1) {
        char *stored = SDL_GetGamepadMappingForGUID(SDL_StringToGUID(guid));
        CHECK(stored && !SDL_strncmp(stored, guid, 32) && SDL_strstr(stored, ",Panel "));
        SDL_free(stored);
        CHECK(SDL_AddGamepadMapping(definition) == 0);
    }
}

int main(void)
{
    CHECK(SDL_Init(0));
    CHECK(SDL_SetHint("RUSTV_PRESENT_PAD", "1"));
    CHECK(SDL_SetHint("RUSTV_ABSENT_PAD", "0"));
    mapping(1, "hint:RUSTV_PRESENT_PAD,", 1);
    mapping(2, "hint:RUSTV_ABSENT_PAD,", 0);
    mapping(3, "hint:!RUSTV_PRESENT_PAD,", 0);
    mapping(4, "hint:!RUSTV_ABSENT_PAD,", 1);
    mapping(5, "hint:RUSTV_UNUSED_PAD:=1,", 1);
    mapping(6, "hint:RUSTV_UNUSED_PAD:=0,", 0);
    mapping(7, "hint:!RUSTV_UNUSED_PAD:=1,", 0);
    mapping(8, "hint:!RUSTV_UNUSED_PAD:=0,", 1);
    mapping(9, "hint:RUSTV_PRESENT_PAD:=0,hint:RUSTV_ABSENT_PAD,", 1);
    mapping(10, "hint:RUSTV_ABSENT_PAD:=1,hint:RUSTV_PRESENT_PAD,", 0);
    mapping(11, "hint:RUSTV_UNUSED_PAD:=-3,", 1);
    mapping(12, "hint:RUSTV_UNUSED_PAD:=,", 0);
    mapping(13, "hint:SDL_GAMECONTROLLER_USE_GAMECUBE_LABELS:=1,", 1);
    mapping(14, "hint:!SDL_GAMECONTROLLER_USE_BUTTON_LABELS,", 1);
    mapping(15, "hint:SDL_GAMECONTROLLER_USE_BUTTON_LABELS,", 1);
    mapping(16, "hint:!SDL_GAMECONTROLLER_USE_GAMECUBE_LABELS,", 1);

#ifdef SDL_PLATFORM_WINDOWS
    CHECK(SDL_AddGamepadMapping("f00dfeef000000000000504944564944,Legacy,a:b1,") == 1);
    char *legacy = SDL_GetGamepadMappingForGUID(SDL_StringToGUID("03000000f00d0000feef000000000000"));
    CHECK(legacy && SDL_strstr(legacy, ",Legacy,"));
    SDL_free(legacy);
#endif
#ifdef SDL_PLATFORM_ANDROID
    mapping(17, "sdk>=:9999,", -1);
    mapping(18, "sdk<=:-1,", -1);
    mapping(19, "sdk>=:0,sdk<=:9999,", 1);
#endif
    CHECK(SDL_AddGamepadMapping("invalid") == -1);
    SDL_Quit();
    puts("Gamepad hint defaults, negation, precedence and remapping passed");
    return 0;
}
