// Send deterministic backend input through the full SDL queue. Compare
// finger snapshots and synthetic mouse state as well as event delivery.
#include "SDL_internal.h"
#include "video/SDL_sysvideo.h"
#include "events/SDL_touch_c.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%d: %s (%s)\n", __LINE__, #c, SDL_GetError()); exit(1); } } while (0)
static const SDL_TouchID devices[] = { 37, 0x8000000000000025ull, SDL_MOUSE_TOUCHID, SDL_PEN_TOUCHID };
static const SDL_FingerID fingers[] = { 5, 0x100000005ull, 0xf000000000000005ull, 12 };
static Uint32 frame, snapshots, mouse_events, events[4];

static Uint32 bits(float value)
{
    Uint32 word;
    memcpy(&word, &value, 4);
    return word;
}

static void report(const Uint32 *fields)
{
    CHECK(fwrite(fields, sizeof(*fields), 12, stdout) == 12);
}

static void poll_state(void)
{
    SDL_Event e;
    while (SDL_PeepEvents(&e, 1, SDL_GETEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST) == 1) {
        Uint32 row[12] = { frame, e.type };
        if (e.type >= SDL_EVENT_FINGER_DOWN && e.type <= SDL_EVENT_FINGER_CANCELED) {
            ++events[e.type - SDL_EVENT_FINGER_DOWN];
            row[2] = (Uint32)e.tfinger.touchID;
            row[3] = (Uint32)(e.tfinger.touchID >> 32);
            row[4] = (Uint32)e.tfinger.fingerID;
            row[5] = (Uint32)(e.tfinger.fingerID >> 32);
            row[6] = bits(e.tfinger.x);
            row[7] = bits(e.tfinger.y);
            row[8] = bits(e.tfinger.dx);
            row[9] = bits(e.tfinger.dy);
            row[10] = bits(e.tfinger.pressure);
            row[11] = (e.tfinger.windowID != 0);
        } else if (e.type == SDL_EVENT_MOUSE_MOTION) {
            ++mouse_events;
            row[2] = e.motion.which;
            row[3] = bits(e.motion.x);
            row[4] = bits(e.motion.y);
            row[5] = bits(e.motion.xrel);
            row[6] = bits(e.motion.yrel);
            row[7] = e.motion.state;
        } else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_MOUSE_BUTTON_UP) {
            ++mouse_events;
            row[2] = e.button.which;
            row[3] = bits(e.button.x);
            row[4] = bits(e.button.y);
            row[5] = e.button.button;
            row[6] = e.button.down;
            row[7] = e.button.clicks;
        } else {
            continue;
        }
        report(row);
    }

    float x, y;
    Uint32 buttons = SDL_GetMouseState(&x, &y);
    Uint32 record[12] = { frame, 0, buttons, bits(x), bits(y) };
    report(record);
    for (size_t n = 0; n < 4; n++) {
        int count = -1;
        SDL_Finger **list = SDL_GetTouchFingers(devices[n], &count);
        CHECK(list && count >= 0 && count <= 4 && !list[count]);
        for (int i = 0; i < count; i++) {
            const SDL_Finger *f = list[i];
            Uint32 row[12] = { frame, 1, (Uint32)n, (Uint32)i, (Uint32)count,
                (Uint32)f->id, (Uint32)(f->id >> 32), bits(f->x), bits(f->y), bits(f->pressure) };
            report(row);
            ++snapshots;
        }
        SDL_free(list);
    }
    ++frame;
}

static void gesture(SDL_Window *w, int k)
{
    SDL_TouchID d = devices[k % 4];
    SDL_TouchID other = devices[(k + 1) % 2];
    SDL_FingerID f = fingers[(k / 4) % 4];
    SDL_FingerID second = fingers[(k / 4 + 1) % 4];
    SDL_Window *target = (k % 31) ? w : NULL;
    float x = (float)((k * 73) % 205 - 38) / 128.0f;
    float y = (float)((k * 47) % 313 - 30) / 256.0f;
    SDL_SendTouch(0, d, f, target, SDL_EVENT_FINGER_DOWN, x, y, 0.2f);
    SDL_SendTouch(0, other, f, w, SDL_EVENT_FINGER_DOWN, y, x, 0.75f);
    SDL_SendTouch(0, d, second, w, SDL_EVENT_FINGER_DOWN, 1, 0, 0.7f);
    poll_state();

    SDL_SendTouchMotion(0, d, f, target, x, y, 0.2f);  // Duplicate.
    SDL_SendTouchMotion(0, d, f, target, x, y, 0.8f);  // Pressure only.
    SDL_SendTouchMotion(0, d, second, w, x + 0.2f, y, 0.0f);
    SDL_SendTouchMotion(0, other, f, w, y, x + 0.6f, 1.0f);
    poll_state();

    if (k % 3 == 1) {
        SDL_SendTouch(0, d, f, w, SDL_EVENT_FINGER_DOWN, y, x, 0.3f);  // Lost up.
    }
    SDL_SendTouchMotion(0, d, f, w, 1, 1, 0.75f);
    SDL_SendTouch(0, other, f, w, SDL_EVENT_FINGER_UP, 0, 0, 0.1f);
    SDL_SendTouch(0, other, f, w, SDL_EVENT_FINGER_UP, 0, 0, 0.0f);
    poll_state();

    SDL_SendTouch(0, d, f, target, SDL_EVENT_FINGER_UP, -1, -1, 0);
    SDL_SendTouchMotion(0, other, f, w, 0.125f, 0.875f, 0.9f);  // Lost down.
    SDL_SendTouch(0, d, second, w, SDL_EVENT_FINGER_CANCELED, x, y, 0);
    SDL_SendTouch(0, other, f, w, SDL_EVENT_FINGER_UP, x, y, 0);
    poll_state();
}

int main(void)
{
    CHECK(SDL_SetHint(SDL_HINT_MOUSE_DOUBLE_CLICK_TIME, "1000000"));
    CHECK(SDL_SetHint(SDL_HINT_MOUSE_AUTO_CAPTURE, "0"));
    CHECK(SDL_Init(SDL_INIT_VIDEO));
    SDL_Window *w = SDL_CreateWindow("Touch", 319, 143, 0);
    CHECK(w);
    for (int mode = 0; mode < 8; mode++) {
        CHECK(SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, mode & 1 ? "1" : "0"));
        CHECK(SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, mode & 2 ? "1" : "0"));
        CHECK(SDL_SetHint(SDL_HINT_PEN_TOUCH_EVENTS, mode & 4 ? "1" : "0"));
        for (int i = 0; i < 4; i++) {
            CHECK(SDL_AddTouch(devices[i], SDL_TOUCH_DEVICE_DIRECT, "test") >= 0);
        }
        for (int k = 0; k < 512; k++) {
            SDL_SetEventEnabled(SDL_EVENT_FINGER_MOTION, k % 13 != 0);
            SDL_SetEventEnabled(SDL_EVENT_FINGER_UP, k % 17 != 0);
            SDL_SetEventEnabled(SDL_EVENT_FINGER_DOWN, k % 29 != 0);
            gesture(w, k);
        }
    }
    Uint32 row[12] = { frame, snapshots, mouse_events, events[0], events[1], events[2], events[3] };
    report(row);
    SDL_DestroyWindow(w);
    SDL_Quit();
    return 0;
}
