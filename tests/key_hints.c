// SPDX-License-Identifier: Zlib
// Install a synthetic SDL layout so the same key-event checks can run on
// the dummy driver, including targets without a physical keyboard.
#include <SDL3/SDL.h>
#include <stdio.h>

typedef struct SDL_Keymap SDL_Keymap;
extern SDL_Keymap *SDL_CreateKeymap(bool);
extern void SDL_SetKeymapEntry(SDL_Keymap *, SDL_Scancode, SDL_Keymod, SDL_Keycode);
extern void SDL_SetKeymap(SDL_Keymap *, bool);

#define CHECK(x) do { \
    if (!(x)) { \
        fprintf(stderr, "key check at line %d: %s (%s)\n", __LINE__, #x, SDL_GetError()); \
        return 1; \
    } \
} while (0)

static SDL_Keymap *number_row(SDL_Keycode letter)
{
    SDL_Keymap *map = SDL_CreateKeymap(true);
    if (map) {
        for (int i = 0; i < 10; ++i) {
            const SDL_Scancode code = (SDL_Scancode)(SDL_SCANCODE_1 + i);
            SDL_SetKeymapEntry(map, code, SDL_KMOD_NONE, (SDL_Keycode)(0x1200 + i));
            SDL_SetKeymapEntry(map, code, SDL_KMOD_SHIFT, (SDL_Keycode)('0' + (i + 1) % 10));
        }
        for (int i = 0; i < 4; ++i) {
            SDL_SetKeymapEntry(map, (SDL_Scancode)(SDL_SCANCODE_A + i), SDL_KMOD_NONE, letter + i);
        }
    }
    return map;
}

int main(void)
{
    CHECK(SDL_Init(SDL_INIT_VIDEO));
    SDL_Keymap *map = number_row(SDLK_A);
    CHECK(map);
    SDL_SetKeymap(map, false);
    CHECK(SDL_SetHint(SDL_HINT_KEYCODE_OPTIONS, "french_numbers,hide_numpad"));
    CHECK(SDL_GetKeyFromScancode(SDL_SCANCODE_1, SDL_KMOD_NONE, true) == SDLK_1);
    CHECK(SDL_GetKeyFromScancode(SDL_SCANCODE_1, SDL_KMOD_NONE, false) == 0x1200);
    CHECK(SDL_GetKeyFromScancode(SDL_SCANCODE_KP_1, SDL_KMOD_NUM, true) == SDLK_1);
    CHECK(SDL_GetKeyFromScancode(SDL_SCANCODE_KP_1, SDL_KMOD_NONE, true) == SDLK_END);
    CHECK(SDL_SetHint(SDL_HINT_KEYCODE_OPTIONS, "hide_numpad,none,french_numbers"));
    CHECK(SDL_GetKeyFromScancode(SDL_SCANCODE_1, SDL_KMOD_SHIFT, true) == 0x1200);
    CHECK(SDL_GetKeyFromScancode(SDL_SCANCODE_KP_1, SDL_KMOD_NUM, true) == SDLK_KP_1);
    CHECK(SDL_SetHint(SDL_HINT_KEYCODE_OPTIONS, ""));
    CHECK(SDL_GetKeyFromScancode(SDL_SCANCODE_1, SDL_KMOD_NONE, true) == SDLK_1);

    map = number_row(0x400);
    CHECK(map);
    SDL_SetKeymap(map, false);
    CHECK(SDL_GetKeyFromScancode(SDL_SCANCODE_A, SDL_KMOD_NONE, true) == SDLK_A);
    CHECK(SDL_SetHint(SDL_HINT_KEYCODE_OPTIONS, "none"));
    CHECK(SDL_GetKeyFromScancode(SDL_SCANCODE_A, SDL_KMOD_NONE, true) == 0x400);
    map = number_row(0xe01);
    CHECK(map);
    SDL_SetKeymap(map, false);
    CHECK(SDL_GetKeyFromScancode(SDL_SCANCODE_A, SDL_KMOD_NONE, true) == SDLK_A);
    CHECK(SDL_GetKeyFromScancode(SDL_SCANCODE_A, SDL_KMOD_NONE, false) == 0xe01);
    SDL_SetKeymap(NULL, false);
    SDL_ResetHint(SDL_HINT_KEYCODE_OPTIONS);
    SDL_Quit();
    puts("Keyboard layout, event options and raw key lookups passed");
    return 0;
}
