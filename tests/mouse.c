// Exercise SDL's platform-independent path with a deterministic device.
// The dummy driver cannot confine or capture, so install those flags here.
#include "SDL_internal.h"
#include "video/SDL_sysvideo.h"
#include "events/SDL_mouse_c.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%d: %s (%s)\n", __LINE__, #c, SDL_GetError()); exit(1); } } while (0)

static unsigned int frames, motions, clicks, wheels, transforms;
static Uint32 seed = 0xa7b3512d;
static Uint32 random_word(void)
{
    seed = seed * 1664525 + 1013904223;
    return seed;
}

static Uint32 bits(float value)
{
    Uint32 word;
    memcpy(&word, &value, 4);
    return word;
}

static void report(const Uint32 *fields, size_t count)
{
    CHECK(fwrite(fields, sizeof(*fields), count, stdout) == count);
}

// Compare complete records, excluding callback times, union padding and
// platform window identifiers. Also check the state seen by polling games.
static void sample(void)
{
    SDL_Event e;
    while (SDL_PeepEvents(&e, 1, SDL_GETEVENT, SDL_EVENT_MOUSE_MOTION, SDL_EVENT_MOUSE_WHEEL) == 1) {
        Uint32 record[12] = { frames, e.type };
        if (e.type == SDL_EVENT_MOUSE_MOTION) {
            ++motions;
            record[2] = e.motion.which;
            record[3] = e.motion.state;
            record[4] = bits(e.motion.x);
            record[5] = bits(e.motion.y);
            record[6] = bits(e.motion.xrel);
            record[7] = bits(e.motion.yrel);
        } else if (e.type == SDL_EVENT_MOUSE_WHEEL) {
            ++wheels;
            record[2] = e.wheel.which;
            record[3] = e.wheel.direction;
            record[4] = bits(e.wheel.x);
            record[5] = bits(e.wheel.y);
            record[6] = bits(e.wheel.mouse_x);
            record[7] = bits(e.wheel.mouse_y);
            record[8] = (Uint32)e.wheel.integer_x;
            record[9] = (Uint32)e.wheel.integer_y;
        } else {
            ++clicks;
            record[2] = e.button.which;
            record[3] = e.button.button;
            record[4] = bits(e.button.x);
            record[5] = bits(e.button.y);
            record[6] = e.button.down;
            record[7] = e.button.clicks;
        }
        report(record, 12);
    }
    SDL_Mouse *m = SDL_GetMouse();
    float x, y, dx, dy;
    Uint32 buttons = SDL_GetMouseState(&x, &y);
    Uint32 relative = SDL_GetRelativeMouseState(&dx, &dy);
    Uint32 record[12] = { frames, 0, buttons, relative, bits(x), bits(y), bits(dx), bits(dy),
        bits(m->integer_mode_residual_motion_x), bits(m->integer_mode_residual_motion_y),
        bits(m->residual_scroll_x), bits(m->residual_scroll_y) };
    report(record, 12);
    ++frames;
}

static void SDLCALL rotate(void *context, Uint64 time, SDL_Window *window, SDL_MouseID id, float *x, float *y)
{
    (void)context;
    (void)time;
    (void)window;
    (void)id;
    float before = *x;
    *x = -*y * 0.75f;
    *y = before * 1.25f;
    ++transforms;
}

static void trace(SDL_Window *win, int mode)
{
    const char *modes[] = { "0", "1", "2", "3" };
    const char *gain[] = { "0.75", "1.25", "1", "0.12" };
    const SDL_Rect clips[] = { { 0, 0, 0, 0 }, { 11, 9, 201, 142 }, { -80, 33, 109, 180 },
                               { 400, 240, 35, 85 }, { 92, 48, 1, 1 } };
    CHECK(SDL_SetHint("SDL_MOUSE_INTEGER_MODE", modes[mode]));
    CHECK(SDL_SetHint(SDL_HINT_MOUSE_NORMAL_SPEED_SCALE, gain[mode]));
    for (int batch = 0; batch < 20; ++batch) {
        win->mouse_rect = clips[batch % 5];
        if (batch == 4 || batch == 8) {
            win->flags |= SDL_WINDOW_MOUSE_CAPTURE;
        } else {
            win->flags &= ~SDL_WINDOW_MOUSE_CAPTURE;
        }
        CHECK(SDL_SetRelativeMouseMode(false));
        CHECK(SDL_SetRelativeMouseTransform(batch >= 15 ? rotate : NULL, NULL));
        CHECK(SDL_SetRelativeMouseMode(batch >= 10));
        for (int i = 0; i < 1200; ++i) {
            SDL_MouseID id = i % 11 == 0 ? SDL_TOUCH_MOUSEID : (SDL_MouseID)(1 + (i / 16) % 2);
            SDL_Window *window = i % 71 == 0 ? NULL : win;
            float x = ((int)(random_word() >> 16) - 32768) / 8192.0f;
            float y = ((int)(random_word() >> 16) - 32768) / 4096.0f;
            switch (i % 16) {
            case 0:
                SDL_SendMouseMotion(0, window, id, false, x * 45 + 160, y * 13 + 90);
                break;
            case 1:
                SDL_SendMouseMotion(0, win, id, false, 319.75f, 179.875f);
                break;
            case 2:
                SDL_SendMouseMotion(0, win, id, true, 1.0f, 1.0f);
                break;
            case 3: case 12:
                SDL_SendMouseButton(0, win, id, SDL_BUTTON_LEFT, i % 16 == 3);
                break;
            case 5: case 7: case 13:
                SDL_SendMouseWheel(0, window, id, x * 0.2f, y * 0.1f, (SDL_MouseWheelDirection)((i >> 5) & 1));
                break;
            case 6:
                SDL_SendMouseWheel(0, window, id, 0.0f, 0.0f, SDL_MOUSEWHEEL_NORMAL);
                SDL_SendMouseMotion(0, window, id, true, 0.0f, 0.0f);
                break;
            default:
                SDL_SendMouseMotion(0, window, id, true, x, y);
            }
            if (i % 3 == 0) {
                sample();
            }
        }
        sample();
        SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    }
    CHECK(SDL_SetRelativeMouseMode(false));
    CHECK(SDL_SetRelativeMouseTransform(NULL, NULL));
}

#ifdef CHECK_RUSTV
#include "rustv_sdl.h"
static void boundaries(void)
{
    // The timeout is exclusive. Movement exactly on the radius is allowed.
    CHECK(rv_sdl_pointer_clicks(109, 100, 10, 2, -7, 7, 7) == 3);
    CHECK(rv_sdl_pointer_clicks(110, 100, 10, 2, -7, 7, 7) == 1);
    CHECK(rv_sdl_pointer_clicks(109, 100, 10, 2, -7.00000001, 0, 7) == 1);
    CHECK(rv_sdl_pointer_clicks(109, 100, 10, 2, 0, 7.00000001, 7) == 1);
    CHECK(rv_sdl_pointer_clicks(105, 100, 10, 255, 0, 0, 7) == 255);
    CHECK(rv_sdl_pointer_clicks(0, UINT64_MAX, 2, 2, 0, 0, 7) == 3);
    rv_SdlPoint2 zero = { 0, 0 }, steps = { -1.0f, 1.0f };
    rv_SdlWheel wheel = rv_sdl_wheel(zero, steps, false);
    CHECK(bits(wheel.p_residual.p_x) == 0x80000000u);
    CHECK(bits(wheel.p_residual.p_y) == 0);
    rv_SdlPoint2 tiny = { 0.25f, -0.25f };
    rv_SdlRect area = { 0, 0, 100, 60 };
    rv_SdlPointerState state = { 0 };
    state.p_known = true;
    for (int i = 1; i <= 4000; ++i) {
        rv_SdlPointerEvent e = rv_sdl_pointer_motion(state, tiny, 1.0f, true, true, false, true, area);
        CHECK(e.p_send == (i % 4 == 0));
        state = e.p_state;
    }
    CHECK(state.p_position.p_x == 99.0f && state.p_position.p_y == 0.0f);
    CHECK(state.p_accumulated.p_x == 1000.0f && state.p_accumulated.p_y == -1000.0f);
    CHECK(state.p_travel_x == 1000.0 && state.p_travel_y == -1000.0);
}
#endif

int main(void)
{
#ifdef CHECK_RUSTV
    boundaries();
#endif
    CHECK(SDL_SetHint(SDL_HINT_MOUSE_DOUBLE_CLICK_TIME, "1000000"));
    CHECK(SDL_SetHint(SDL_HINT_MOUSE_DOUBLE_CLICK_RADIUS, "7"));
    CHECK(SDL_SetHint(SDL_HINT_MOUSE_RELATIVE_SPEED_SCALE, "1.3"));
    CHECK(SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "1"));
    CHECK(SDL_SetHint(SDL_HINT_MOUSE_AUTO_CAPTURE, "0"));
    CHECK(SDL_Init(SDL_INIT_VIDEO));
    SDL_Window *win = SDL_CreateWindow("Pointer", 320, 180, 0);
    CHECK(win);
    SDL_SetMouseFocus(win);
    SDL_SendMouseMotion(0, win, 1, false, 160, 90);
    for (int i = 0; i < 300; ++i) {
        SDL_SendMouseButton(0, win, 1, SDL_BUTTON_RIGHT, true);
        SDL_SendMouseButton(0, win, 1, SDL_BUTTON_RIGHT, false);
        sample();
    }
    for (int mode = 0; mode < 4; ++mode) {
        trace(win, mode);
    }
    Uint32 total[12] = { frames, motions, clicks, wheels, transforms };
    report(total, 12);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
