// SPDX-License-Identifier: Zlib
// Attach devices with holes in the abstract gamepad layout. Check the
// public mapping, initial trigger values, relative motion and detachment.
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "line %d: %s (case %u, %s)\n", __LINE__, #expr, index, SDL_GetError()); \
        exit(1); \
    } \
} while (0)

static void verify(unsigned index)
{
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.name = "Virtual sparse pad";
    desc.vendor_id = 0x1209;
    desc.product_id = (Uint16)(0xc400 + index);
    desc.naxes = (Uint16)(1 + index % 7);
    desc.axis_mask = index & 63;
    desc.nbuttons = (Uint16)(1 + index % 26);
    desc.button_mask = index % 3 ? 1u | ((1664525u * index) & 0x3ffffff) : 0;
    desc.nballs = 1;
    const SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
    if (!id && !index && SDL_strcmp(SDL_GetError(), "SDL not built with virtual-joystick support") == 0) {
        puts("No virtual joystick support in this profile");
        SDL_Quit();
        exit(0);
    }
    CHECK(id && SDL_IsJoystickVirtual(id));
    SDL_Gamepad *pad = SDL_OpenGamepad(id);
    CHECK(pad);
    SDL_Joystick *joy = SDL_GetGamepadJoystick(pad);
    CHECK(joy);
    SDL_UpdateJoysticks();
    char *mapping = SDL_GetGamepadMapping(pad);
    CHECK(mapping);
    printf("controls %u %s\n", index, mapping);
    SDL_free(mapping);
    for (int axis = 0; axis < desc.naxes; ++axis) {
        printf("rest %d %d\n", axis, SDL_GetJoystickAxis(joy, axis));
        CHECK(SDL_SetJoystickVirtualAxis(joy, axis, (Sint16)(30000 - axis * 3333)));
    }
    for (int button = 0; button < desc.nbuttons; ++button) {
        CHECK(SDL_SetJoystickVirtualButton(joy, button, button % 3 == 0));
    }
    CHECK(SDL_SetJoystickVirtualBall(joy, 0, 32000, -32000));
    CHECK(SDL_SetJoystickVirtualBall(joy, 0, 1000, -1000));
    SDL_UpdateJoysticks();
    int x = 0, y = 0;
    // 3.4.14 accepts virtual ball updates but does not publish nballs
    // when opening a virtual device. Compare the public result as well.
    const bool read = SDL_GetJoystickBall(joy, 0, &x, &y);
    printf("ball %d %d %d %d\n", SDL_GetNumJoystickBalls(joy), read, x, y);
    if (read) {
        CHECK(x == 32767 && y == -32768);
        CHECK(SDL_GetJoystickBall(joy, 0, &x, &y) && !x && !y);
    }
    SDL_ClearError();
    for (int i = 0; i < SDL_GAMEPAD_AXIS_COUNT; ++i) {
        const SDL_GamepadAxis axis = (SDL_GamepadAxis)i;
        printf("motion %d %d %d\n", i, SDL_GamepadHasAxis(pad, axis), SDL_GetGamepadAxis(pad, axis));
    }
    for (int i = 0; i < SDL_GAMEPAD_BUTTON_COUNT; ++i) {
        const SDL_GamepadButton button = (SDL_GamepadButton)i;
        printf("key %d %d %d\n", i, SDL_GamepadHasButton(pad, button), SDL_GetGamepadButton(pad, button));
    }
    CHECK(SDL_DetachVirtualJoystick(id));
    CHECK(!SDL_GamepadConnected(pad));
    SDL_CloseGamepad(pad);
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
}

int main(void)
{
    unsigned index = 0;
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    CHECK(SDL_Init(SDL_INIT_GAMEPAD));
    for (; index < 192; ++index) {
        verify(index);
    }
    puts("Read 192 virtual controller layouts");
    SDL_Quit();
    return 0;
}
