// Link against a static SDL build so the test can attach a synthetic layout
// and submit physical events using the platform-independent input path.
#include <SDL3/SDL.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct SDL_Keymap SDL_Keymap;
extern SDL_Keymap *SDL_CreateKeymap(bool);
extern void SDL_DestroyKeymap(SDL_Keymap *);
extern void SDL_SetKeymapEntry(SDL_Keymap *, SDL_Scancode, SDL_Keymod, SDL_Keycode);
extern SDL_Keycode SDL_GetKeymapKeycode(SDL_Keymap *, SDL_Scancode, SDL_Keymod);
extern SDL_Scancode SDL_GetKeymapScancode(SDL_Keymap *, SDL_Keycode, SDL_Keymod *);
extern void SDL_SetKeymap(SDL_Keymap *, bool);
extern bool SDL_SendKeyboardKey(Uint64, SDL_KeyboardID, int, SDL_Scancode, bool);
extern bool SDL_SendKeyboardKeyIgnoreModifiers(Uint64, SDL_KeyboardID, int, SDL_Scancode, bool);
extern bool SDL_SendKeyboardKeyAutoRelease(Uint64, SDL_Scancode);
extern void SDL_ReleaseAutoReleaseKeys(void);

#define REQUIRE(c) do { if (!(c)) { fprintf(stderr, "line %d: %s (%s)\n", __LINE__, #c, SDL_GetError()); exit(1); } } while (0)
static Uint64 result = 0;
static void note(Uint32 x)
{
    result = (result ^ (Uint64)x) * UINT64_C(1099511628211);
}
static void finish(const char *what, int group)
{
    printf("%s %d %016" PRIx64 "\n", what, group, (uint64_t)result);
    result = 0;
}
static void reverse(SDL_Keymap *map, SDL_Keycode key)
{
    SDL_Keymod mods = (SDL_Keymod)0xffff;
    SDL_Scancode code = SDL_GetKeymapScancode(map, key, &mods);
    note(code);
    note(mods);
    note(SDL_GetKeymapScancode(map, key, NULL));
}

static void default_map(void)
{
    for (int scan = 0; scan < SDL_SCANCODE_COUNT; ++scan) {
        for (int mod = 0; mod < 65536; ++mod) {
            note(SDL_GetKeymapKeycode(NULL, (SDL_Scancode)scan, (SDL_Keymod)mod));
        }
        finish("default", scan);
        const char *name = SDL_GetScancodeName((SDL_Scancode)scan);
        if (name && *name) {
            note(SDL_GetKeyFromName(name));
            note(SDL_GetScancodeFromName(name));
        }
        reverse(NULL, SDL_SCANCODE_TO_KEYCODE(scan));
        reverse(NULL, SDLK_EXTENDED_MASK | scan);
        finish("names", scan);
    }
    for (int code = 0; code <= 0x10ffff; ++code) {
        reverse(NULL, (SDL_Keycode)code);
        if (code != 0 && (code < 0xd800 || code > 0xdfff)) {
            char name[5];
            *SDL_UCS4ToUTF8((Uint32)code, name) = 0;
            note(SDL_GetKeyFromName(name));
        }
        if ((code & 4095) == 4095) {
            finish("unicode", code / 4096);
        }
    }
    const char *names[] = { NULL, "", "\x80", "\xc0", "\xc0\x81", "\xfe\xff\xff\xff", "LeftTab",
                            "Right Meta", "Right Hyper", "lEfT MeTa", "Level5Shift", "Keypad 0", "not-a-key" };
    for (size_t i = 0; i < SDL_arraysize(names); ++i) {
        note(SDL_GetKeyFromName(names[i]));
    }
    for (int scan = -3; scan < SDL_SCANCODE_COUNT + 4; ++scan) {
        SDL_ClearError();
        note(SDL_GetKeymapKeycode(NULL, (SDL_Scancode)scan, SDL_KMOD_CAPS));
        note(SDL_GetError()[0] != '\0');
    }
    finish("special", 0);
}

static void layouts(void)
{
    const Uint16 layers[] = { 0, 1, 4, 0x4000, 0x4002, 0x2000, 0x2001, 0x2004, 0x6000, 0x6001, 0x100, 0x7007 };
    for (int layout = 0; layout < 32; ++layout) {
        SDL_Keymap *map = SDL_CreateKeymap(false);
        REQUIRE(map);
        for (size_t i = 0; i < SDL_arraysize(layers); ++i) {
            if (((layout * 179u + i * 17u) & 15) < 10) {
                SDL_SetKeymapEntry(map, SDL_SCANCODE_A, layers[i], (SDL_Keycode)(0x1000 + i));
                SDL_SetKeymapEntry(map, SDL_SCANCODE_B, layers[i], (SDL_Keycode)(0x1000 + i));
            }
        }
        for (int mod = 0; mod < 65536; ++mod) {
            note(SDL_GetKeymapKeycode(map, SDL_SCANCODE_A, (SDL_Keymod)mod));
        }
        for (size_t i = 0; i < SDL_arraysize(layers); ++i) {
            reverse(map, (SDL_Keycode)(0x1000 + i));
        }
        finish("custom", layout);
        SDL_DestroyKeymap(map);
    }
    SDL_Keymap *map = SDL_CreateKeymap(true);
    REQUIRE(map);
    for (int i = 0; i < 10; ++i) {
        SDL_SetKeymapEntry(map, (SDL_Scancode)(SDL_SCANCODE_1 + i), SDL_KMOD_NONE, (SDL_Keycode)(0x1200 + i));
        SDL_SetKeymapEntry(map, (SDL_Scancode)(SDL_SCANCODE_1 + i), SDL_KMOD_LSHIFT, (SDL_Keycode)('0' + i));
    }
    SDL_SetKeymap(map, false);
    const char *options[] = { "none", "french_numbers", "hide_numpad", "french_numbers,hide_numpad" };
    for (size_t i = 0; i < SDL_arraysize(options); ++i) {
        REQUIRE(SDL_SetHint(SDL_HINT_KEYCODE_OPTIONS, options[i]));
        for (int scan = 0; scan < SDL_SCANCODE_COUNT; ++scan) {
            for (int mod = 0; mod <= 0xffff; mod += 257) {
                note(SDL_GetKeyFromScancode((SDL_Scancode)scan, (SDL_Keymod)mod, true));
                note(SDL_GetKeyFromScancode((SDL_Scancode)scan, (SDL_Keymod)mod, false));
            }
        }
        finish("options", (int)i);
    }
    SDL_SetKeymap(NULL, false);
}

// Keep the first matching letter significant. A later Latin character
// must not undo a Thai choice and vice versa. Exercise both boundaries.
static void layout_hints(void)
{
    static const SDL_Keycode letters[][4] = {
        { 'a', 'b', 'c', 'd' },
        { 0x400, 0x401, 0x402, 0x403 },
        { 0xe00, 'b', 'c', 'd' },
        { 0xff, 0xe7f, 0x400, 0x403 },
        { 0x100, 0x101, 0xe7f, 'd' },
        { 0xdff, 0xe80, 0x100, 0xff },
        { 0xdff, 0xe80, 0x100, 0x400 },
        { 0x400, 0x401, 0x402, 0xe01 },
    };
    static const char *hints[] = {
        NULL, "", "none", "latin_letters", "french_numbers", "hide_numpad",
        "hide_numpad,latin_letters,french_numbers", "NONE", "unknown",
        "prefixhide_numpadsuffix", "french_numbersnone", "nonetheless,latin_letters",
        "latin_letters,none,hide_numpad", "french_numbers french_numbers"
    };
    for (size_t lang = 0; lang < SDL_arraysize(letters); ++lang) {
        // One French row, then ten rows with a single plain digit,
        // then ten rows with one non-digit under Shift.
        for (int row = 0; row <= 20; ++row) {
            SDL_Keymap *map = SDL_CreateKeymap(true);
            REQUIRE(map);
            for (int i = 0; i < 4; ++i) {
                SDL_SetKeymapEntry(map, (SDL_Scancode)(SDL_SCANCODE_A + i), SDL_KMOD_NONE, letters[lang][i]);
            }
            for (int i = 0; i < 10; ++i) {
                SDL_Scancode code = (SDL_Scancode)(SDL_SCANCODE_1 + i);
                SDL_SetKeymapEntry(map, code, SDL_KMOD_NONE, (SDL_Keycode)(row == i + 1 ? '9' : (0x1200 + i)));
                SDL_SetKeymapEntry(map, code, SDL_KMOD_LSHIFT, (SDL_Keycode)(row == i + 11 ? ':' : '0' + i));
            }
            SDL_SetKeymap(map, false);
            for (size_t j = 0; j < SDL_arraysize(hints); ++j) {
                if (hints[j]) {
                    REQUIRE(SDL_SetHint(SDL_HINT_KEYCODE_OPTIONS, hints[j]));
                } else {
                    SDL_ResetHint(SDL_HINT_KEYCODE_OPTIONS);
                }
                for (int scan = SDL_SCANCODE_A; scan <= SDL_SCANCODE_KP_PERIOD; ++scan) {
                    note(SDL_GetKeyFromScancode((SDL_Scancode)scan, SDL_KMOD_NONE, true));
                    note(SDL_GetKeyFromScancode((SDL_Scancode)scan, SDL_KMOD_NUM, true));
                    note(SDL_GetKeyFromScancode((SDL_Scancode)scan, SDL_KMOD_LSHIFT, false));
                }
            }
            finish("hints", (int)lang * 21 + row);
        }
    }
    SDL_ResetHint(SDL_HINT_KEYCODE_OPTIONS);
    SDL_SetKeymap(NULL, false);
}

static int events(void)
{
    SDL_Event event;
    int total = 0;
    const bool *state = SDL_GetKeyboardState(NULL);
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    for (int scan = 1; scan < SDL_SCANCODE_COUNT; ++scan) {
        SDL_Scancode key = (SDL_Scancode)scan;
        for (int j = 0; j < 8; ++j) {
            SDL_SetModState((SDL_Keymod)(j * 9361));
            for (int i = 0; i < 9; ++i) {
                if (i == 2 || i == 7) {
                    note(SDL_SendKeyboardKeyAutoRelease(1, key));
                } else if (i == 6) {
                    note(SDL_SendKeyboardKeyIgnoreModifiers(1, 1, scan, key, true));
                } else {
                    note(SDL_SendKeyboardKey(1, 1, scan, key, i == 0 || i == 1 || i == 3));
                }
                if (i == 7) {
                    SDL_ReleaseAutoReleaseKeys();
                }
                note(state[scan]);
                note(SDL_GetModState());
                while (SDL_PeepEvents(&event, 1, SDL_GETEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST) > 0) {
                    if (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP) {
                        note(event.type);
                        note(event.key.scancode);
                        note(event.key.key);
                        note(event.key.mod);
                        note(event.key.repeat);
                        note(event.key.down);
                        ++total;
                    }
                }
            }
        }
        finish("events", scan);
    }
    return total;
}

int main(void)
{
    REQUIRE(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS));
    SDL_SetKeymap(NULL, false);
    default_map();
    layouts();
    layout_hints();
    int count = events();
    REQUIRE(count > 10000);
    printf("events %d\n", count);
    SDL_Quit();
    return 0;
}
