// SPDX-License-Identifier: Zlib
// Compare SDL's public text, including signed values, 64-bit IDs and a
// timestamp above the exact integer range of a JavaScript number.
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned int descriptions;
static unsigned int hash = 2166136261u;

static void describe(const SDL_Event *event)
{
    char whole[256];
    int length = SDL_GetEventDescription(event, whole, sizeof whole);
    if (length < 0 || length >= (int)sizeof whole || whole[length] || (int)strlen(whole) != length) {
        abort();
    }
    for (int i = 0; i <= length; i++) {
        hash = (hash ^ (unsigned char)whole[i]) * 16777619u;
    }
    ++descriptions;
    if (strncmp(whole, "UNKNOWN ", 8) == 0) {
        return;
    }
    const int sizes[] = { 0, 1, 2, 9, 63, length, length + 1, 256 };
    for (unsigned int i = 0; i < sizeof sizes / sizeof sizes[0]; ++i) {
        char output[257];
        int size = sizes[i];
        memset(output, 0x55, sizeof output);
        int written = SDL_GetEventDescription(event, output, size);
        int n = (size > length) ? length : size - 1;
        if (written != length || output[size] != 0x55 ||
            (size && (output[n] || memcmp(output, whole, (size_t)n)))) {
            abort();
        }
    }
    printf("%u %d %s\n", event ? event->type : 0, length, whole);
}

static void sample(Uint32 kind)
{
    SDL_Event e;
    memset(&e, 0, sizeof e);
    e.type = kind;
    e.common.timestamp = 0xf123456789abcde0ULL + kind;
    switch (kind) {
    case SDL_EVENT_TEXT_INPUT:
        e.text.text = "piano \xc3\xb1";
        break;
    case SDL_EVENT_TEXT_EDITING:
        e.edit.text = "composing";
        e.edit.start = -1;
        e.edit.length = 9;
        break;
    case SDL_EVENT_DROP_FILE:
    case SDL_EVENT_DROP_TEXT:
    case SDL_EVENT_DROP_BEGIN:
    case SDL_EVENT_DROP_COMPLETE:
    case SDL_EVENT_DROP_POSITION:
        e.drop.x = 17.5f;
        e.drop.y = -12.75f;
        e.drop.data = "map.png";
        break;
    case SDL_EVENT_WINDOW_MOVED:
        e.window.windowID = 4260000000u;
        e.window.data1 = -17;
        e.window.data2 = 90;
        break;
    case SDL_EVENT_KEY_DOWN:
        e.key.repeat = true;
        e.key.down = true;
        e.key.scancode = SDL_SCANCODE_A;
        e.key.key = SDLK_A;
        e.key.mod = SDL_KMOD_LSHIFT;
        break;
    case SDL_EVENT_FINGER_DOWN:
        e.tfinger.touchID = 0xfedcba9876543210ULL;
        e.tfinger.fingerID = 0x12345678abcdef10ULL;
        e.tfinger.pressure = 0.625f;
        break;
    case SDL_EVENT_PEN_AXIS:
        e.paxis.value = 0.75f;
        for (int axis = -1; axis <= 7; ++axis) {
            e.paxis.axis = (SDL_PenAxis)axis;
            describe(&e);
        }
        return;
    default:
        if (kind >= SDL_EVENT_USER && kind <= SDL_EVENT_LAST) {
            e.user.code = -33;
            e.user.windowID = 42;
        }
        break;
    }
    describe(&e);
}

int main(void)
{
    describe(NULL);
    for (Uint32 kind = 0; kind < 0x2100; ++kind) {
        sample(kind);
    }
    sample(SDL_EVENT_POLL_SENTINEL);
    sample(SDL_EVENT_USER);
    sample(SDL_EVENT_USER + 25);
    sample(SDL_EVENT_LAST);
    sample(0x10000u);
    sample(0xffffffffu);
    printf("Read %u event descriptions (%08x)\n", descriptions, hash);
    return 0;
}
