// SPDX-License-Identifier: Zlib
// Link once with stock SDL, once with the downstream static library.
#include "SDL_internal.h"
#include "SDL_utils_c.h"
#include "video/SDL_sysvideo.h"
#include "events/SDL_categories_c.h"
#include "events/SDL_windowevents_c.h"
#include "events/SDL_touch_c.h"
#include <assert.h>
#include <stdio.h>

static SDL_Window *windows[2];

static void category(Uint32 type)
{
    SDL_Event event = {0};
    event.type = type;
    event.window.windowID = windows[0]->id;
    event.tfinger.windowID = windows[1]->id;
    event.pinch.windowID = windows[1]->id;

    SDL_ClearError();
    int category = SDL_GetEventCategory(type);
    const bool unknown = category == SDL_EVENTCATEGORY_UNKNOWN;
    assert(!SDL_strcmp(SDL_GetError(), unknown ? "Unknown event type" : ""));
    SDL_ClearError();
    SDL_Window *target = SDL_GetWindowFromEvent(&event);
    if (type >= SDL_EVENT_PINCH_BEGIN && type <= SDL_EVENT_PINCH_END) {
        // SDL 3.4.14 populates pinch.windowID but doesn't look it up.
#ifdef REFERENCE
        assert(!target && !SDL_strcmp(SDL_GetError(), "Unknown event type"));
#else
        assert(target == windows[1] && !*SDL_GetError());
#endif
        printf("pinch %u %d\n", type, category);
    } else {
        assert(!target || target == windows[0] || target == windows[1]);
        printf("type %u %d %d %s\n", type, category,
               target == windows[0] ? 1 : target == windows[1] ? 2 : 0, SDL_GetError());
    }
}

static void pinches(void)
{
    for (int i = 0; i < 2; ++i) {
        for (int type = SDL_EVENT_PINCH_BEGIN; type <= SDL_EVENT_PINCH_END; ++type) {
            SDL_Event event;
            assert(SDL_SendPinch(type, 42, windows[i], 1.25f) == 1);
            assert(SDL_PeepEvents(&event, 1, SDL_GETEVENT, type, type) == 1);
            assert(event.pinch.windowID == windows[i]->id);
            SDL_ClearError();
#ifdef REFERENCE
            assert(SDL_GetWindowFromEvent(&event) == NULL);
            assert(!SDL_strcmp(SDL_GetError(), "Unknown event type"));
#else
            assert(SDL_GetWindowFromEvent(&event) == windows[i]);
            assert(!*SDL_GetError());
#endif
        }
    }
#ifndef REFERENCE
    SDL_ClearError();
    assert(!SDL_GetWindowFromEvent(NULL) && *SDL_GetError());
    SDL_ClearError();
#endif
}

static unsigned seen;
static Uint32 sequence;
static bool SDLCALL observe(void *stage, SDL_Event *event)
{
    ++seen;
    sequence = 31 * sequence + event->type * 2 + (stage != NULL);
    return true;
}

// Snapshot an unlisted window. Its ID cannot resolve after the watchers,
// so the platform side effects after dispatch cannot alter this record.
// Exercise real, registered windows and their queue separately below.
static void transitions(void)
{
    const Uint64 bits[] = {SDL_WINDOW_FULLSCREEN, SDL_WINDOW_HIDDEN, SDL_WINDOW_MINIMIZED,
        SDL_WINDOW_MAXIMIZED, SDL_WINDOW_OCCLUDED, SDL_WINDOW_MOUSE_FOCUS, SDL_WINDOW_INPUT_FOCUS};
    const int pairs[][2] = {{0, 0}, {-33, -12}, {160, 90}, {320, 180}, {7, 5}, {-1, 653}};
    SDL_Window w;
    SDL_SetObjectValid(&w, SDL_OBJECT_TYPE_WINDOW, true);
    SDL_AddWindowEventWatch(SDL_WINDOW_EVENT_WATCH_EARLY, observe, NULL);
    SDL_AddWindowEventWatch(SDL_WINDOW_EVENT_WATCH_NORMAL, observe, &w);
    for (Uint32 type = SDL_EVENT_WINDOW_FIRST; type <= SDL_EVENT_WINDOW_LAST; ++type) {
        SDL_SetEventEnabled(type, false);
    }
    for (Uint32 type = SDL_EVENT_WINDOW_FIRST; type <= SDL_EVENT_WINDOW_LAST; ++type) {
        for (unsigned flags = 0; flags < 128; ++flags) {
            for (unsigned pending = 0; pending < 16; ++pending) {
                for (unsigned data = 0; data < SDL_arraysize(pairs); ++data) {
                    w = *windows[0];
                    w.id = SDL_MAX_UINT32 - 3;
                    w.x = -33; w.y = -12; w.w = 160; w.h = 90;
                    w.last_pixel_w = 320; w.last_pixel_h = 180;
                    w.windowed = (SDL_Rect){1, 2, 3, 4};
                    w.floating = (SDL_Rect){5, 6, 7, 8};
                    w.displayID = 7;
                    w.pending_displayID = 11;
                    w.update_fullscreen_on_display_changed = false;
                    w.undefined_x = w.undefined_y = w.last_size_pending = true;
                    w.last_position_pending = (pending & 1) != 0;
                    w.pending_flags = pending & 2 ? SDL_WINDOW_FULLSCREEN : 0;
                    w.tiled = (pending & 4) != 0;
                    w.is_destroying = (pending & 8) != 0;
                    w.flags = SDL_UINT64_C(0x8000000000000000);
                    for (unsigned i = 0; i < SDL_arraysize(bits); ++i) {
                        if (flags & (1u << i)) w.flags |= bits[i];
                    }
                    seen = 0;
                    sequence = 0;
                    assert(!SDL_SendWindowEvent(&w, type, pairs[data][0], pairs[data][1]));
                    printf("window %u %u %u %u %u %u %" SDL_PRIu64
                           " %d %d %d %d %d %d %u %u %d%d%d%d%d %d %d %d %d %d %d %d %d\n",
                           type, flags, pending, data, seen, sequence, w.flags,
                           w.x, w.y, w.w, w.h, w.last_pixel_w, w.last_pixel_h, w.displayID,
                           w.pending_displayID, w.update_fullscreen_on_display_changed, w.undefined_x,
                           w.undefined_y, w.last_position_pending, w.last_size_pending,
                           w.windowed.x, w.windowed.y, w.windowed.w, w.windowed.h,
                           w.floating.x, w.floating.y, w.floating.w, w.floating.h);
                }
            }
        }
    }
    SDL_RemoveWindowEventWatch(SDL_WINDOW_EVENT_WATCH_NORMAL, observe, &w);
    SDL_RemoveWindowEventWatch(SDL_WINDOW_EVENT_WATCH_EARLY, observe, NULL);
    SDL_SetObjectValid(&w, SDL_OBJECT_TYPE_WINDOW, false);
    for (Uint32 type = SDL_EVENT_WINDOW_FIRST; type <= SDL_EVENT_WINDOW_LAST; ++type) {
        SDL_SetEventEnabled(type, true);
    }
}

static void queue(void)
{
    SDL_Event events[128];
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    const Uint32 kinds[] = {SDL_EVENT_WINDOW_EXPOSED, SDL_EVENT_WINDOW_MOVED, SDL_EVENT_WINDOW_RESIZED,
                           SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED, SDL_EVENT_WINDOW_SAFE_AREA_CHANGED,
                           SDL_EVENT_WINDOW_OCCLUDED, SDL_EVENT_WINDOW_HIT_TEST};
    for (unsigned i = 0; i < SDL_arraysize(kinds); ++i) {
        for (int k = 0; k < 20; ++k) {
            SDL_Window *w = windows[k % 2];
            SDL_SendWindowEvent(w, kinds[i], 240 + k, 112 + k);
        }
        int count = SDL_PeepEvents(events, SDL_arraysize(events), SDL_GETEVENT, kinds[i], kinds[i]);
        assert(count == (kinds[i] == SDL_EVENT_WINDOW_HIT_TEST ? 20 : 2));
        for (int j = 0; j < count; ++j) {
            SDL_Window *w = SDL_GetWindowFromEvent(&events[j]);
            assert(w == windows[j % 2]);
            printf("queue %u %d %d %d\n", kinds[i], j, events[j].window.data1, events[j].window.data2);
        }
    }
    assert(!SDL_SendWindowEvent(NULL, SDL_EVENT_WINDOW_EXPOSED, 0, 0));
}

int main(void)
{
    assert(SDL_Init(SDL_INIT_VIDEO));
    SDL_SetHint(SDL_HINT_QUIT_ON_LAST_WINDOW_CLOSE, "0");
    for (int i = 0; i < 2; ++i) {
        windows[i] = SDL_CreateWindow("test", 160, 90, SDL_WINDOW_HIDDEN);
        assert(windows[i]);
    }
    for (Uint32 type = 0; type <= 0xffff; ++type) category(type);
    category(0x10000);
    category(0x80000000u);
    category(SDL_MAX_UINT32);
    pinches();
    transitions();
    queue();
    SDL_DestroyWindow(windows[0]);
    SDL_DestroyWindow(windows[1]);
    SDL_Quit();
    return 0;
}
