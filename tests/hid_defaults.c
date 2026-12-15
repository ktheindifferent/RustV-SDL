// SPDX-License-Identifier: Zlib
// Consume the real target's internal header from an independent C client.
// Every driver is probed by its table. No device is opened or claimed.
#define SDL_MAIN_HANDLED
#include "SDL_internal.h"
#include "joystick/hidapi/SDL_hidapijoystick_c.h"
#include <stdio.h>

int main(void)
{
    static SDL_HIDAPI_DeviceDriver *const drivers[] = {
        &SDL_HIDAPI_Driver8BitDo,
        &SDL_HIDAPI_DriverCombined,
        &SDL_HIDAPI_DriverFlydigi,
        &SDL_HIDAPI_DriverGameCube,
        &SDL_HIDAPI_DriverGIP,
        &SDL_HIDAPI_DriverLg4ff,
        &SDL_HIDAPI_DriverLuna,
        &SDL_HIDAPI_DriverPS3,
        &SDL_HIDAPI_DriverPS3SonySixaxis,
        &SDL_HIDAPI_DriverPS3ThirdParty,
        &SDL_HIDAPI_DriverPS4,
        &SDL_HIDAPI_DriverPS5,
        &SDL_HIDAPI_DriverShield,
        &SDL_HIDAPI_DriverSInput,
        &SDL_HIDAPI_DriverStadia,
        &SDL_HIDAPI_DriverSteam,
        &SDL_HIDAPI_DriverSteamDeck,
        &SDL_HIDAPI_DriverSteamHori,
        &SDL_HIDAPI_DriverSteamTriton,
        &SDL_HIDAPI_DriverSwitch,
        &SDL_HIDAPI_DriverJoyCons,
        &SDL_HIDAPI_DriverNintendoClassic,
        &SDL_HIDAPI_DriverWii,
        &SDL_HIDAPI_DriverXbox360,
        &SDL_HIDAPI_DriverXbox360W,
        &SDL_HIDAPI_DriverXboxOne,
        &SDL_HIDAPI_DriverZUIKI,
    };
    static const char *const values[] = { NULL, "0", "1" };
    static const Uint16 ids[][2] = {
        {0x057e, 0x0337}, {0x057e, 0x2009}, {0x054c, 0x0268}, {0x054c, 0x05c4},
        {0x054c, 0x0ce6}, {0x045e, 0x028e}, {0x045e, 0x02ea}, {0x045e, 0x0719},
        {0x18d1, 0x9400}, {0x1949, 0x0419}, {0x28de, 0x1102}, {0x28de, 0x1205},
        {0x2dc8, 0x6001}, {0x0955, 0x7210}, {0x046d, 0xc29b}, {0x33dd, 0x0006}
    };
    char *const paths[] = { "test", "DevSrvsID", "\\\\?\\HID#gamepad" };
    SDL_HIDAPI_Device device = { 0 };
    device.name = "Controller";

    for (size_t i = 0; i < SDL_arraysize(drivers); ++i) {
        const SDL_HIDAPI_DeviceDriver *driver = drivers[i];
        unsigned enabled = 0;
        for (int a = 0; a < 3; ++a) {
            for (int b = 0; b < 3; ++b) {
                SDL_ResetHints();
                if (values[a] && !SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI, values[a])) {
                    return 1;
                }
                if (values[b] && driver->name && !SDL_SetHint(driver->name, values[b])) {
                    return 2;
                }
                enabled = (enabled << 1) | (unsigned)driver->IsEnabled();
            }
        }
        SDL_ResetHints();
        printf("%u %s %03x", (unsigned)i, driver->name ? driver->name : "-", enabled);
        for (size_t path = 0; path < SDL_arraysize(paths); ++path) {
            device.path = paths[path];
            for (int radio = 0; radio <= 1; ++radio) {
                device.is_bluetooth = (radio != 0);
                for (size_t id = 0; id < SDL_arraysize(ids); ++id) {
                    unsigned accepted = 0;
                    device.vendor_id = ids[id][0];
                    device.product_id = ids[id][1];
                    for (unsigned k = 0; k <= 12; ++k) {
                        device.type = (SDL_GamepadType)k;
                        accepted = (accepted << 1) | (unsigned)driver->IsSupportedDevice(
                            &device, device.name, device.type, device.vendor_id, device.product_id,
                            0, 0, 0, 0, 0);
                    }
                    printf(" %04x", accepted);
                }
            }
        }
        putchar('\n');
    }
    SDL_Quit();
    puts("Checked 27 HID driver tables, 243 hint settings and 33696 device probes");
    return 0;
}
