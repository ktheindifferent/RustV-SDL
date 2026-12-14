/* Exercise the dynamic Wayland loader without opening any real libraries.
   SPDX-License-Identifier: Zlib */
#undef NDEBUG
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

extern bool SDL_WAYLAND_LoadSymbols(void);
extern void SDL_WAYLAND_UnloadSymbols(void);
extern int SDL_WAYLAND_HAVE_WAYLAND_LIBDECOR, SDL_WAYLAND_HAVE_WAYLAND_CLIENT;
extern void *WAYLAND_wl_display_connect, *WAYLAND_wl_surface_interface;

static const char *const libraries[] = {
    "libwayland-client.so.0", "libwayland-egl.so.1", "libwayland-cursor.so.0",
    "libxkbcommon.so.0", "libdecor-0.so.0"
};
static int opens, closes, clears, lookups, count;
static const char *symbols[256];
static bool live[5], decorator, enumerate;
static const char *missing;

static void stub(void) {}

void *SDL_LoadObject_REAL(const char *name)
{
    for (int i = 0; i < 5; i++) {
        if (strcmp(name, libraries[i]) == 0) {
            assert(!live[i]);
            live[i] = true;
            ++opens;
            return &live[i];
        }
    }
    assert(!"unexpected library");
    return NULL;
}

void SDL_UnloadObject_REAL(void *handle)
{
    assert(handle && *(bool *)handle);
    *(bool *)handle = false;
    ++closes;
}

void (*SDL_LoadFunction_REAL(void *handle, const char *name))(void)
{
    assert(handle && *(bool *)handle);
    ++lookups;
    if (enumerate) {
        assert(count < 256);
        symbols[count++] = name;
    }
    return missing && !strcmp(missing, name) ? NULL : stub;
}

bool SDL_GetHintBoolean_REAL(const char *name, bool fallback)
{
    assert(!strcmp(name, "SDL_VIDEO_WAYLAND_ALLOW_LIBDECOR") && fallback);
    return decorator;
}

bool SDL_ClearError_REAL(void)
{
    ++clears;
    return true;
}

int main(void)
{
    /* First discover all slots. Then withhold each function or interface
       in turn and compare the observable state with the original driver. */
    enumerate = true;
    assert(SDL_WAYLAND_LoadSymbols());
    SDL_WAYLAND_UnloadSymbols();
    assert(count == 129 && opens == closes);
    enumerate = false;
    for (int n = 0; n < 2; n++) {
        decorator = n;
        for (int i = -1; i < count; i++) {
            missing = i < 0 ? NULL : symbols[i];
            int previous = opens;
            bool ok = SDL_WAYLAND_LoadSymbols();
            assert(opens - previous == 4 + n);
            if (ok) {
                assert(SDL_WAYLAND_HAVE_WAYLAND_CLIENT);
                assert(WAYLAND_wl_display_connect && WAYLAND_wl_surface_interface);
                assert(SDL_WAYLAND_LoadSymbols());
                SDL_WAYLAND_UnloadSymbols();
                assert(opens - previous == 4 + n && closes == previous);
                assert(SDL_WAYLAND_HAVE_WAYLAND_CLIENT);
            }
            printf("%d %s %d %d %d %d %d %d\n", n, missing ? missing : "-",
                   ok, SDL_WAYLAND_HAVE_WAYLAND_LIBDECOR, opens, closes, lookups, clears);
            SDL_WAYLAND_UnloadSymbols();
            SDL_WAYLAND_UnloadSymbols();
            assert(!SDL_WAYLAND_HAVE_WAYLAND_CLIENT);
            assert(!WAYLAND_wl_display_connect && !WAYLAND_wl_surface_interface);
            assert(opens == closes);
        }
    }
    return 0;
}
