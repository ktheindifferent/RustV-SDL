// SPDX-License-Identifier: Zlib
// Check the shared library and its host dependencies before running all
// the target's SDL tests. No physical haptic device or display is required.
#include <SDL3/SDL.h>
#include <stdio.h>

int main(void)
{
    static const char text[] = "\xe2\x8c\xa8\xf0\x9f\x92\xbb";
    static const unsigned char utf16[] = { 0x28, 0x23, 0x3d, 0xd8, 0xbb, 0xdc, 0, 0 };
    char *converted = SDL_iconv_string("utf-16le", "utf-8", text, sizeof(text));

    if (!converted) {
        fprintf(stderr, "SDL conversion failed. Check the target glibc gconv modules "
                "including UTF-16.so and the guest GCONV_PATH.\n");
        return 1;
    }
    int mismatch = SDL_memcmp(utf16, converted, sizeof(utf16));
    SDL_free(converted);
    if (mismatch != 0) {
        fprintf(stderr, "Unexpected UTF-16LE bytes from SDL_iconv_string\n");
        return 1;
    }

    if (!SDL_Init(SDL_INIT_HAPTIC)) {
        fprintf(stderr, "SDL haptic startup failed (%s). Check the target libudev.so.1 "
                "and its shared library dependencies.\n", SDL_GetError());
        return 1;
    }
    SDL_QuitSubSystem(SDL_INIT_HAPTIC);
    if (SDL_WasInit(SDL_INIT_HAPTIC)) {
        fprintf(stderr, "SDL haptics stayed active after shutdown\n");
        SDL_Quit();
        return 1;
    }
    SDL_Quit();
    return 0;
}
