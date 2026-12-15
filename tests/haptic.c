// SPDX-License-Identifier: Zlib
// The real SDL joystick and haptic APIs drive a recording HID backend.
// Link this fixture with the --wrap options in haptic.py.
#include "SDL_internal.h"
#include "haptic/SDL_syshaptic.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%d: %s (%s)\n", __LINE__, #c, SDL_GetError()); exit(1); } } while (0)

static SDL_Joystick *stick;
static SDL_Haptic *device;
static SDL_HapticEffect current;
static Uint32 features;
static int gain, center;
static unsigned opened, closed, created, updated, played, stopped, destroyed, gains;
static bool reject, playing, paused, used, fail_update;

bool __wrap_SDL_HIDAPI_JoystickIsHaptic(SDL_Joystick *joystick)
{
    return joystick && joystick == stick;
}

bool __wrap_SDL_HIDAPI_JoystickSameHaptic(SDL_Haptic *h, SDL_Joystick *joystick)
{
    return h == device && joystick == stick;
}

bool __wrap_SDL_HIDAPI_HapticIsHidapi(SDL_Haptic *h)
{
    return h && h == device;
}

bool __wrap_SDL_HIDAPI_HapticOpenFromJoystick(SDL_Haptic *h, SDL_Joystick *joystick)
{
    CHECK(joystick == stick && h && !device);
    if (reject) return false;
    h->instance_id = 0x1234;
    h->naxes = 2;
    h->neffects = h->nplaying = 1;
    h->supported = features;
    h->effects = SDL_calloc(1, sizeof(*h->effects));
    h->name = SDL_strdup("Virtual feedback");
    CHECK(h->effects && h->name);
    gain = center = -1;
    device = h;
    opened++;
    return true;
}

void __wrap_SDL_HIDAPI_HapticClose(SDL_Haptic *h)
{
    CHECK(device == h);
    SDL_free(h->effects);
    device = NULL;
    used = playing = paused = false;
    closed++;
}

SDL_HapticEffectID __wrap_SDL_HIDAPI_HapticNewEffect(SDL_Haptic *h, const SDL_HapticEffect *e)
{
    CHECK(device == h && e);
    if (used) return -1;
    used = true;
    h->effects[0].effect = current = *e;
    created++;
    return 0;
}

bool __wrap_SDL_HIDAPI_HapticUpdateEffect(SDL_Haptic *h, SDL_HapticEffectID id, const SDL_HapticEffect *e)
{
    CHECK(h == device && id == 0 && e && used && current.type == e->type);
    if (fail_update) return false;
    current = *e;
    updated++;
    return true;
}

bool __wrap_SDL_HIDAPI_HapticRunEffect(SDL_Haptic *h, SDL_HapticEffectID id, Uint32 count)
{
    CHECK(device == h && id == 0 && count == 1 && used);
    playing = true;
    played++;
    return true;
}

bool __wrap_SDL_HIDAPI_HapticStopEffect(SDL_Haptic *h, SDL_HapticEffectID id)
{
    CHECK(device == h && id == 0 && used);
    playing = false;
    stopped++;
    return true;
}

void __wrap_SDL_HIDAPI_HapticDestroyEffect(SDL_Haptic *h, SDL_HapticEffectID id)
{
    CHECK(device == h && id == 0 && used);
    used = playing = false;
    destroyed++;
}

bool __wrap_SDL_HIDAPI_HapticGetEffectStatus(SDL_Haptic *h, SDL_HapticEffectID id)
{
    CHECK(device == h && id == 0 && used);
    return playing && !paused;
}

bool __wrap_SDL_HIDAPI_HapticSetGain(SDL_Haptic *h, int value)
{
    CHECK(device == h && value >= 0 && value <= 100);
    gain = value;
    gains++;
    return true;
}

bool __wrap_SDL_HIDAPI_HapticSetAutocenter(SDL_Haptic *h, int value)
{
    CHECK(device == h && value >= 0 && value <= 100);
    center = value;
    return true;
}

bool __wrap_SDL_HIDAPI_HapticPause(SDL_Haptic *h)
{
    CHECK(device == h);
    paused = true;
    return true;
}

bool __wrap_SDL_HIDAPI_HapticResume(SDL_Haptic *h)
{
    CHECK(device == h);
    paused = false;
    return true;
}

bool __wrap_SDL_HIDAPI_HapticStopAll(SDL_Haptic *h)
{
    CHECK(device == h);
    playing = false;
    return true;
}

static SDL_Haptic *connect_device(const char *hint, int axes)
{
    CHECK(SDL_SetHint(SDL_HINT_JOYSTICK_HAPTIC_AXES, hint));
    SDL_Haptic *h = SDL_OpenHapticFromJoystick(stick);
    CHECK(h && h == device);
    CHECK(SDL_GetHapticID(h) == 0x1234 && SDL_GetHapticFromID(0x1234) == h);
    CHECK(SDL_strcmp(SDL_GetHapticName(h), "Virtual feedback") == 0);
    CHECK(SDL_GetHapticFeatures(h) == features && SDL_GetNumHapticAxes(h) == axes);
    CHECK(SDL_GetMaxHapticEffects(h) == 1 && SDL_GetMaxHapticEffectsPlaying(h) == 1);
    SDL_Haptic *alias = SDL_OpenHapticFromJoystick(stick);
    CHECK(alias == h && h->ref_count == 2);
    SDL_CloseHaptic(alias);
    CHECK(h->ref_count == 1 && device == h);
    return h;
}

static void test_limits(SDL_Haptic *h)
{
    CHECK(gain == 100 && center == 0);
    CHECK(!SDL_SetHapticGain(h, -1) && !SDL_SetHapticGain(h, 101));
    CHECK(SDL_SetHapticAutocenter(h, 73) && center == 73);
    CHECK(!SDL_SetHapticAutocenter(h, 101) && !SDL_SetHapticAutocenter(h, -1));
    CHECK(center == 73);
    for (int cap = -1; cap <= 101; cap++) {
        char limit[8];
        SDL_snprintf(limit, sizeof(limit), "%d", cap);
        CHECK(SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "SDL_HAPTIC_GAIN_MAX", limit, true));
        for (int i = 0; i <= 100; i++) {
            CHECK(SDL_SetHapticGain(h, i));
            CHECK(gain == (i * SDL_clamp(cap, 0, 100)) / 100);
            const Uint16 observed = (Uint16)gain;
            CHECK(fwrite(&observed, sizeof(observed), 1, stdout) == 1);
        }
    }
    CHECK(SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "SDL_HAPTIC_GAIN_MAX"));
}

static void rumble(Uint32 kind)
{
    features = kind | SDL_HAPTIC_GAIN | SDL_HAPTIC_AUTOCENTER | SDL_HAPTIC_PAUSE | SDL_HAPTIC_STATUS;
    SDL_Haptic *h = connect_device("0xffff/0xffff/1,0x1209/0xabcd/5,0x1209/0xabcd/2", 4);
    test_limits(h);
    CHECK(SDL_HapticRumbleSupported(h));
    CHECK(!SDL_PlayHapticRumble(h, 1, 1) && !SDL_StopHapticRumble(h));
    CHECK(SDL_InitHapticRumble(h) && SDL_InitHapticRumble(h));
    CHECK(current.type == kind && SDL_HapticEffectSupported(h, &current));
    if (kind == SDL_HAPTIC_SINE) {
        CHECK(current.periodic.period == 1000 && current.periodic.direction.type == SDL_HAPTIC_CARTESIAN);
        CHECK(current.periodic.magnitude == 0x4000 && current.periodic.length == 5000);
    } else {
        CHECK(current.leftright.large_magnitude == 0x4000 && current.leftright.small_magnitude == 0x4000);
        CHECK(current.leftright.length == 5000);
    }
    SDL_HapticEffect wrong;
    SDL_zero(wrong);
    wrong.type = SDL_HAPTIC_RAMP;
    CHECK(!SDL_HapticEffectSupported(h, &wrong) && !SDL_HapticEffectSupported(h, NULL));
    CHECK(SDL_CreateHapticEffect(h, &wrong) < 0 && SDL_CreateHapticEffect(h, NULL) < 0);
    CHECK(!SDL_UpdateHapticEffect(h, 0, &wrong) && !SDL_UpdateHapticEffect(h, 1, &current));
    CHECK(!SDL_UpdateHapticEffect(h, -1, &current) && !SDL_UpdateHapticEffect(h, 0, NULL));
    fail_update = true;
    CHECK(!SDL_PlayHapticRumble(h, 1, 100) && !playing);
    fail_update = false;
    for (int n = -2; n <= 65537; n++) {
        float strength = (float)n / 65535.0f;
        Uint32 ms = (Uint32)n * 65537u;
        CHECK(SDL_PlayHapticRumble(h, strength, ms));
        Uint16 level;
        if (kind == SDL_HAPTIC_SINE) {
            CHECK(current.periodic.length == ms);
            level = (Uint16)current.periodic.magnitude;
        } else {
            CHECK(current.leftright.length == ms);
            CHECK(current.leftright.large_magnitude == current.leftright.small_magnitude);
            level = current.leftright.large_magnitude;
        }
        CHECK(level == (Uint16)(SDL_clamp(strength, 0.0f, 1.0f) * 32767.0f));
        CHECK(fwrite(&level, sizeof(level), 1, stdout) == 1);
    }
    CHECK(SDL_GetHapticEffectStatus(h, 0));
    CHECK(SDL_PauseHaptic(h) && !SDL_GetHapticEffectStatus(h, 0));
    CHECK(SDL_ResumeHaptic(h) && SDL_GetHapticEffectStatus(h, 0));
    CHECK(SDL_StopHapticRumble(h) && !playing);
    CHECK(SDL_RunHapticEffect(h, 0, 1) && SDL_StopHapticEffects(h) && !playing);
    SDL_DestroyHapticEffect(h, 0);
    CHECK(!used);
    SDL_CloseHaptic(h);
    CHECK(!device && !SDL_GetHapticFromID(0x1234));
}

int main(void)
{
    CHECK(SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI, "0"));
    CHECK(SDL_Init(SDL_INIT_JOYSTICK | SDL_INIT_HAPTIC));
    SDL_VirtualJoystickDesc d;
    SDL_INIT_INTERFACE(&d);
    d.type = SDL_JOYSTICK_TYPE_FLIGHT_STICK;
    d.name = "Feedback recorder";
    d.naxes = 4;
    d.nbuttons = 2;
    d.vendor_id = 0x1209;
    d.product_id = 0xabcd;
    const SDL_JoystickID id = SDL_AttachVirtualJoystick(&d);
    CHECK(id && SDL_IsJoystickVirtual(id));
    stick = SDL_OpenJoystick(id);
    CHECK(stick && SDL_IsJoystickHaptic(stick));
    CHECK(SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "SDL_HAPTIC_GAIN_MAX"));
    reject = true;
    CHECK(!SDL_OpenHapticFromJoystick(stick) && !device);
    reject = false;
    features = 0;
    SDL_Haptic *h = connect_device("0xffff/0xffff/3,0xffff/0xffff/1", 3);
    CHECK(!SDL_HapticRumbleSupported(h) && !SDL_InitHapticRumble(h));
    CHECK(!SDL_SetHapticGain(h, 1) && !SDL_SetHapticAutocenter(h, 1));
    CHECK(!SDL_PauseHaptic(h) && SDL_ResumeHaptic(h));
    SDL_CloseHaptic(h);
    SDL_CloseHaptic(connect_device("bad,0x1209/0xabcd/4", 2));
    SDL_CloseHaptic(connect_device("0xffff/0xffff/1,0x1209/0xabcd/3", 3));
    SDL_CloseHaptic(connect_device("0x1209/0xabcd/0", 2));
    rumble(SDL_HAPTIC_SINE);
    rumble(SDL_HAPTIC_LEFTRIGHT);
    CHECK(opened == 6 && closed == opened && created == 2 && destroyed == 2);
    CHECK(updated == 131080 && played == updated + 2 && stopped == 2 && gains == 20808);
    SDL_CloseJoystick(stick);
    CHECK(SDL_DetachVirtualJoystick(id));
    SDL_Quit();
    return 0;
}
