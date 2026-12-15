/* Compare SDL's internal type and name lookups for every listed device.
   SPDX-License-Identifier: Zlib */
#undef NDEBUG
#include <SDL3/SDL.h>
#include "joystick/controller_type.h"
#include "joystick/controller_list.h"
#include <assert.h>
#include <stdio.h>

static void probe(int vendor, int product)
{
    const char *name = GuessControllerName(vendor, product);
    printf("%08x %08x %d %s\n", (unsigned)vendor, (unsigned)product,
           (int)GuessControllerType(vendor, product), name ? name : "<null>");
}

int main(void)
{
    static const char *overrides[] = {
        "Xbox360", "XBOXONE", "ps3", "Ps4", "PS5", "SwitchPro", "sTeAm",
        "k_eControllerType_XBoxOneController", "SteamControllerV2", "PS4extra",
        "Switch", "PS", "unknown", " ps5", "", "k_econtrollertype_PS4"
    };
    char hint[128];
    assert(SDL_SetHintWithPriority(SDL_HINT_GAMECONTROLLERTYPE, "", SDL_HINT_OVERRIDE));
    for (size_t i = 0; i < SDL_arraysize(arrControllers); ++i) {
        const unsigned id = arrControllers[i].m_unDeviceID;
        int vendor = id >> 16, product = id & 0xffff;
        probe(vendor, product);
        probe(vendor, product - 1);
        probe(vendor, product + 1);
    }

    // A duplicate in the release table has different types. The first wins.
    assert(GuessControllerType(0x0f0d, 0x00ed) == k_eControllerType_XInputPS4Controller);
    probe(0, 0);
    probe(0xffff, 0xffff);
    probe(-1, -1);
    probe(0x10000, 0x11111);

    for (size_t i = 0; i < SDL_arraysize(overrides); ++i) {
        for (int upper = 0; upper <= 1; ++upper) {
            snprintf(hint, sizeof(hint), upper ? "other,0x0F0D/0x00ED=%s" : "0x0f0d/0x00ed=%s", overrides[i]);
            assert(SDL_SetHintWithPriority(SDL_HINT_GAMECONTROLLERTYPE, hint, SDL_HINT_OVERRIDE));
            probe(0x0f0d, 0x00ed);
            probe(0x0f0d, 0x00ee);
        }
    }
    static const char *cases[] = {
        "0x0F0D/0x00ED=PS4,0x0f0d/0x00ed=PS5",
        "0x0f0d/0x00ed=PS3,0x0f0d/0x00ed=PS4",
        "0x0f0d/0x00ED=PS4", "0X0F0D/0X00ED=PS4", "0xf0d/0xed=PS4",
        "0xffffffff/0xffffffff=PS4", "0x10000/0x11111=SwitchPro",
        "0x2563/0x0575=Steam"
    };
    for (size_t i = 0; i < SDL_arraysize(cases); ++i) {
        assert(SDL_SetHintWithPriority(SDL_HINT_GAMECONTROLLERTYPE, cases[i], SDL_HINT_OVERRIDE));
        probe(0x0f0d, 0x00ed);
        probe(-1, -1);
        probe(0x10000, 0x11111);
        probe(0x2563, 0x0575);  // Overrides leave the device name intact.
    }
    SDL_Quit();
    return 0;
}
