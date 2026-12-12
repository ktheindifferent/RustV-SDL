// Compare the real SDL joystick path, including SDL's event queue and polling.
// Skip device ids and timestamps. Both can vary between executions.
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>

#define REQUIRE(condition) do { if (!(condition)) { \
    fprintf(stderr, "line %d: %s (%s)\n", __LINE__, #condition, SDL_GetError()); \
    exit(1); \
} } while (0)

static void names(const char *key)
{
    printf("name %s %d %d %d\n", key ? key : "<null>", SDL_GetGamepadTypeFromString(key),
           SDL_GetGamepadButtonFromString(key), SDL_GetGamepadAxisFromString(key));
}

static void names_and_labels(void)
{
    const char *bad[] = { NULL, "", "+", "-", "a ", "xboX", "bac\xe2\x84\xaa", "++leftx", "joycon", "-b" };
    for (unsigned int i = 0; i < SDL_arraysize(bad); ++i) {
        names(bad[i]);
    }
    for (int group = 0; group < 3; ++group) {
        int count = group == 0 ? SDL_GAMEPAD_TYPE_COUNT : group == 1 ? SDL_GAMEPAD_AXIS_COUNT : SDL_GAMEPAD_BUTTON_COUNT;
        for (int id = 0; id < count; ++id) {
            const char *key = group == 0 ? SDL_GetGamepadStringForType((SDL_GamepadType)id)
                            : group == 1 ? SDL_GetGamepadStringForAxis((SDL_GamepadAxis)id)
                                         : SDL_GetGamepadStringForButton((SDL_GamepadButton)id);
            char scratch[64];
            if (group == 0 && id == SDL_GAMEPAD_TYPE_UNKNOWN) {
                REQUIRE(!key);
                key = "unknown";
            }
            REQUIRE(key && *key);
            names(key);
            SDL_snprintf(scratch, sizeof(scratch), "+%s", key);
            names(SDL_strupr(scratch + 1));
            names(scratch);
            scratch[0] = '-';
            names(scratch);
        }
    }
    for (int model = -1; model <= SDL_GAMEPAD_TYPE_COUNT; ++model) {
        for (int button = -1; button <= SDL_GAMEPAD_BUTTON_COUNT; ++button) {
            printf("label %d %d %d\n", model, button, SDL_GetGamepadButtonLabelForType(
                (SDL_GamepadType)model, (SDL_GamepadButton)button));
        }
    }
}

static void bindings(SDL_Gamepad *pad, int which)
{
    int n = 0;
    SDL_GamepadBinding **items = SDL_GetGamepadBindings(pad, &n);
    REQUIRE(items && n >= 3);
    printf("map %d %d %d\n", which, n, SDL_GetGamepadType(pad));
    for (int i = 0; i < n; ++i) {
        const unsigned char *row = (const unsigned char *)items[i];
        printf("row %d ", i);
        for (size_t j = 0; j < sizeof(*items[i]); ++j) {
            printf("%02x", row[j]);
        }
        putchar('\n');
    }
    SDL_free(items);
    for (int i = 0; i < SDL_GAMEPAD_AXIS_COUNT; ++i) {
        printf("axis %d %d\n", i, SDL_GamepadHasAxis(pad, (SDL_GamepadAxis)i));
    }
    for (int i = 0; i < SDL_GAMEPAD_BUTTON_COUNT; ++i) {
        printf("button %d %d %d\n", i, SDL_GamepadHasButton(pad, (SDL_GamepadButton)i),
               SDL_GetGamepadButtonLabel(pad, (SDL_GamepadButton)i));
    }
}

static int frame(SDL_Gamepad *pad, SDL_Joystick *joy, int i)
{
    SDL_Event e;
    Uint32 held = 0;
    int events = 0;
    const Uint8 hats[] = {0, 1, 2, 3, 4, 6, 8, 9, 12, 0};
    for (int j = 0; j < 6; ++j) {
        REQUIRE(SDL_SetJoystickVirtualAxis(joy, j, (Sint16)(((i * (j * 2 + 1) + j * 16383) & 65535) - 32768)));
    }
    for (int j = 0; j < 8; ++j) {
        REQUIRE(SDL_SetJoystickVirtualButton(joy, j, (i >> j) & 1));
    }
    REQUIRE(SDL_SetJoystickVirtualHat(joy, 0, hats[i % SDL_arraysize(hats)]));
    SDL_UpdateJoysticks();
    printf("tick %d", i);
    for (int j = 0; j < SDL_GAMEPAD_AXIS_COUNT; ++j) {
        printf(" %d", SDL_GetGamepadAxis(pad, (SDL_GamepadAxis)j));
    }
    for (int j = 0; j < SDL_GAMEPAD_BUTTON_COUNT; ++j) {
        held |= (Uint32)SDL_GetGamepadButton(pad, (SDL_GamepadButton)j) << j;
    }
    printf(" %x", held);
    while (SDL_PeepEvents(&e, 1, SDL_GETEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST) == 1) {
        if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION) {
            printf(" A%d=%d", e.gaxis.axis, e.gaxis.value);
            ++events;
        } else if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e.type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
            printf(" B%d=%d", e.gbutton.button, e.gbutton.down);
            ++events;
        }
    }
    putchar('\n');
    return events;
}

int main(int argc, char **argv)
{
    const char *mappings[] = {
        "type:ps5,leftx:a0,lefty:a1~,rightx:-a2,righty:+a3~,lefttrigger:a4,righttrigger:a5~,a:b0,b:b1,x:b2,y:b3,dpup:h0.1,dpdown:h0.4,dpleft:h0.8,dpright:h0.2",
        "type:switchpro,+leftx:+a0,-leftx:-a0,+lefty:-a1~,-lefty:+a1~,lefttrigger:+a2,righttrigger:-a2,a:a3,b:a4~,x:+a5,y:-a5,dpup:h0.3,dpdown:h0.12,back:b7,",
        "face:axby,leftx:b0,+lefty:b1,-lefty:b2,rightx:h0.2,-righty:h0.4,+righty:h0.1,lefttrigger:b3,righttrigger:h0.8,a:b0,a:b4,x:b5,y:b6,y:b6,leftshoulder:b7,",
        "face:abxy, LEFT X : +a0~,leftx:-a0~,righttrigger:b7,+x:b3,-y:b4,misC1:h0.9,back:-b0,dpup:+h0.1,unrecognized:q9,misc2:h12.7,start:j3,misc3:b,misc4:h1.,x:a-,",
        "type:gamecube,leftx:a0,rightx:a0~,a:b0,b:b1,y:b2,x:b3,hint:SDL_GAMECONTROLLER_USE_GAMECUBE_LABELS:=1,",
        "type:joyconpair,rightx:a1~,lefty:a1,righty:a1,leftx:b0,a:b0,b:b1,y:b2,x:b3,hint:SDL_GAMECONTROLLER_USE_BUTTON_LABELS:=1,"
    };
    int steps = argc == 2 ? atoi(argv[1]) : 65536;
    REQUIRE(steps >= 256 && steps <= 65536);
    names_and_labels();
    REQUIRE(SDL_Init(SDL_INIT_GAMEPAD));
    SDL_VirtualJoystickDesc d;
    SDL_INIT_INTERFACE(&d);
    d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    d.name = "RustV test pad";
    d.naxes = 6;
    d.nbuttons = 26;
    d.nhats = 1;
    d.vendor_id = 0x1209;
    d.product_id = 0xabc1;
    SDL_JoystickID id = SDL_AttachVirtualJoystick(&d);
    REQUIRE(id && SDL_IsJoystickVirtual(id));
    SDL_Joystick *joy = SDL_OpenJoystick(id);
    SDL_Gamepad *pad = SDL_OpenGamepad(id);
    REQUIRE(joy && pad);
    for (unsigned int m = 0; m < SDL_arraysize(mappings); ++m) {
        char mapping[1024];
        SDL_snprintf(mapping, sizeof(mapping), "ff00000009120000c1ab000000007601,Input %u,%s", m, mappings[m]);
        REQUIRE(SDL_SetGamepadMapping(id, mapping));
        bindings(pad, (int)m);
        SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
        int events = 0;
        int count = m < 2 ? steps : SDL_min(4096, steps);
        for (int tick = 0; tick < count; ++tick) {
            events += frame(pad, joy, tick);
        }
        REQUIRE(events > count);
        printf("events %u %d\n", m, events);
    }
    SDL_CloseGamepad(pad);
    SDL_CloseJoystick(joy);
    REQUIRE(SDL_DetachVirtualJoystick(id));
    SDL_Quit();
    return 0;
}
