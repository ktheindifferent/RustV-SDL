// Replay stylus input for two tablets against static SDL and RustV-SDL.
#include "SDL_internal.h"
#include "video/SDL_sysvideo.h"
#include "events/SDL_pen_c.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%d: %s (%s)\n", __LINE__, #c, SDL_GetError()); exit(1); } } while (0)

static Uint32 frame, proximity, tip, motion, axes, buttons, touch, mouse;
static SDL_PenID pens[2];
static Uint32 bits(float f)
{
    Uint32 word;
    memcpy(&word, &f, 4);
    return word;
}

static void report(const Uint32 *record)
{
    CHECK(fwrite(record, sizeof(*record), 12, stdout) == 12);
}

static void poll_state(void)
{
    SDL_Event e;
    while (SDL_PeepEvents(&e, 1, SDL_GETEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST) == 1) {
        Uint32 row[12] = { frame, e.type };
        if (e.type >= SDL_EVENT_PEN_DOWN && e.type <= SDL_EVENT_PEN_AXIS) {
            // The four SDL3.4 pen data events have this common prefix.
            row[2] = e.pmotion.which;
            row[3] = e.pmotion.pen_state;
            row[4] = bits(e.pmotion.x);
            row[5] = bits(e.pmotion.y);
            row[6] = e.pmotion.windowID != 0;
            if (e.type == SDL_EVENT_PEN_AXIS) {
                ++axes;
                row[7] = e.paxis.axis;
                row[8] = bits(e.paxis.value);
            } else if (e.type == SDL_EVENT_PEN_MOTION) {
                ++motion;
            } else if (e.type == SDL_EVENT_PEN_DOWN || e.type == SDL_EVENT_PEN_UP) {
                ++tip;
                row[7] = e.ptouch.eraser;
                row[8] = e.ptouch.down;
            } else {
                ++buttons;
                row[7] = e.pbutton.button;
                row[8] = e.pbutton.down;
            }
        } else if (e.type == SDL_EVENT_PEN_PROXIMITY_IN || e.type == SDL_EVENT_PEN_PROXIMITY_OUT) {
            ++proximity;
            row[2] = e.pproximity.which;
            row[3] = e.pproximity.windowID != 0;
        } else if (e.type >= SDL_EVENT_FINGER_DOWN && e.type <= SDL_EVENT_FINGER_CANCELED) {
            ++touch;
            row[2] = (Uint32)e.tfinger.touchID;
            row[3] = (Uint32)e.tfinger.fingerID;
            row[4] = bits(e.tfinger.x);
            row[5] = bits(e.tfinger.y);
            row[6] = bits(e.tfinger.pressure);
            row[7] = bits(e.tfinger.dx);
            row[8] = bits(e.tfinger.dy);
        } else if (e.type == SDL_EVENT_MOUSE_MOTION) {
            ++mouse;
            row[2] = e.motion.which;
            row[3] = e.motion.state;
            row[4] = bits(e.motion.x);
            row[5] = bits(e.motion.y);
            row[6] = bits(e.motion.xrel);
            row[7] = bits(e.motion.yrel);
        } else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_MOUSE_BUTTON_UP) {
            ++mouse;
            row[2] = e.button.which;
            row[3] = e.button.button;
            row[4] = bits(e.button.x);
            row[5] = bits(e.button.y);
            row[6] = e.button.down;
            row[7] = e.button.clicks;
        } else {
            continue;
        }
        report(row);
    }
    for (size_t k = 0; k < 2; ++k) {
        float values[SDL_PEN_AXIS_COUNT + 1];
        Uint32 flags = SDL_GetPenStatus(pens[k], values, SDL_arraysize(values));
        Uint32 row[12] = { frame, 0, (Uint32)k, flags };
        for (size_t i = 0; i < SDL_arraysize(values); i++) {
            row[4 + i] = bits(values[i]);
        }
        report(row);
    }
    ++frame;
}

static void stroke(SDL_Window *win, int i)
{
    SDL_PenID a = pens[i % 2], b = pens[(i + 1) % 2];
    SDL_Window *w = i % 53 == 0 ? NULL : win;
    float x = (float)((i * 73) % 4100 - 200) / 10;
    float y = (float)((i * 97) % 2048) / 10;
    Uint8 button = (Uint8)((i / 2) % 8);
    bool eraser = i % 3 == 0;
    SDL_SendPenProximity(0, a, w, false, i % 2 == 0);
    SDL_SendPenButton(0, a, w, button, true);
    SDL_SendPenButton(0, a, w, button, true);
    SDL_SendPenMotion(0, a, w, x, y);
    SDL_SendPenMotion(0, a, w, x, y);
    SDL_SendPenTouch(0, a, w, eraser, true);
    SDL_SendPenTouch(0, a, w, eraser, true);
    poll_state();

    SDL_SendPenMotion(0, b, w, y, x);
    SDL_SendPenTouch(0, b, w, false, true);
    SDL_SendPenButton(0, b, w, 3, true);
    for (int j = 0; j < SDL_PEN_AXIS_COUNT; ++j) {
        float v = (float)((i * 7 + j * 3) % 71) / 70.0f;
        if (j == 1 || j == 2 || j == 4) {
            v = v * 180.0f - 90.0f;
        }
        SDL_SendPenAxis(0, a, w, (SDL_PenAxis)j, v);
        SDL_SendPenAxis(0, a, w, (SDL_PenAxis)j, v);
    }
    SDL_SendPenAxis(0, b, w, SDL_PEN_AXIS_PRESSURE, 0.5f);
    SDL_SendPenProximity(0, a, w, false, false);
    SDL_SendPenMotion(0, a, w, x + 0.5f, y - 1.0f);
    SDL_SendPendingPenProximity();
    poll_state();

    SDL_SendPenButton(0, a, w, button, false);
    if (i % 5 == 0) {
        SDL_SendPenTouch(0, a, w, !eraser, true);  // Tip changes during contact.
    }
    SDL_SendPenTouch(0, a, w, eraser, false);
    SDL_SendPenMotion(0, b, w, x, y);
    SDL_SendPenButton(0, b, w, 3, false);
    SDL_SendPenTouch(0, b, w, false, false);
    SDL_SendPenProximity(0, a, w, false, false);
    SDL_SendPenProximity(0, b, w, false, true);
    poll_state();
    SDL_SendPendingPenProximity();
    poll_state();
}

int main(void)
{
    int handles[2] = { 1, 2 };
    CHECK(SDL_SetHint(SDL_HINT_MOUSE_AUTO_CAPTURE, "0"));
    CHECK(SDL_SetHint(SDL_HINT_MOUSE_DOUBLE_CLICK_TIME, "1000000"));
    CHECK(SDL_Init(SDL_INIT_VIDEO));
    SDL_Window *w = SDL_CreateWindow("Pen", 321, 181, 0);
    CHECK(w);
    for (int i = -1; i <= SDL_PEN_AXIS_COUNT; ++i) {
        Uint32 row[12] = { (Uint32)i, SDL_GetPenCapabilityFromAxis((SDL_PenAxis)i) };
        report(row);
    }
    for (int i = 0; i < 2; i++) {
        pens[i] = SDL_AddPenDevice(0, "Brush", w, NULL, &handles[i], i == 0);
        CHECK(pens[i]);
    }
    for (int mode = 0; mode < 4; ++mode) {
        CHECK(SDL_SetHint(SDL_HINT_PEN_MOUSE_EVENTS, mode & 1 ? "1" : "0"));
        CHECK(SDL_SetHint(SDL_HINT_PEN_TOUCH_EVENTS, mode & 2 ? "1" : "0"));
        for (int i = 0; i < 1024; ++i) {
            SDL_SetEventEnabled(SDL_EVENT_PEN_MOTION, i % 11 != 0);
            SDL_SetEventEnabled(SDL_EVENT_PEN_AXIS, i % 13 != 0);
            SDL_SetEventEnabled(SDL_EVENT_PEN_DOWN, i % 23 != 0);
            SDL_SetEventEnabled(SDL_EVENT_PEN_BUTTON_DOWN, i % 17 != 0);
            stroke(w, i);
        }
    }
    Uint32 row[12] = { frame, proximity, tip, motion, axes, buttons, touch, mouse };
    report(row);
    SDL_RemovePenDevice(0, w, pens[0]);
    SDL_RemovePenDevice(0, w, pens[1]);
    SDL_DestroyWindow(w);
    SDL_Quit();
    return 0;
}
