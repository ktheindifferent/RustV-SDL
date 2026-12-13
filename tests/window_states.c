// SPDX-License-Identifier: Zlib
// Requires a window manager with EWMH state transitions or another
// backend that supports raising, minimizing and maximizing windows.
#include <SDL3/SDL.h>
#include <assert.h>
#include <stdio.h>

static void expect(SDL_Window *window, Uint32 type, SDL_WindowFlags mask, SDL_WindowFlags state)
{
    const SDL_WindowID id = SDL_GetWindowID(window);
    const Uint64 deadline = SDL_GetTicks() + 5000;
    bool delivered = false;
    do {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == type && event.window.windowID == id) {
                assert(SDL_GetWindowFromEvent(&event) == window);
                delivered = true;
            }
        }
        if (delivered && (SDL_GetWindowFlags(window) & mask) == state) {
            printf("window %u event %u state %" SDL_PRIu64 "\n", id, type, state);
            fflush(stdout);
            return;
        }
        SDL_Delay(5);
    } while (SDL_GetTicks() < deadline);
    fprintf(stderr, "Expected window %u event %u (received %d), flags %" SDL_PRIu64
            " under mask %" SDL_PRIu64 ", got %" SDL_PRIu64 ". %s\n",
            id, type, delivered, state, mask, SDL_GetWindowFlags(window), SDL_GetError());
    assert(false);
}

int main(void)
{
    assert(SDL_Init(SDL_INIT_VIDEO));
    const SDL_WindowFlags mode = SDL_WINDOW_MINIMIZED | SDL_WINDOW_MAXIMIZED | SDL_WINDOW_FULLSCREEN;
    SDL_Window *w = SDL_CreateWindow("First", 320, 180, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN);
    SDL_Window *other = SDL_CreateWindow("Second", 200, 160, SDL_WINDOW_HIDDEN);
    assert(w && other);
    assert(SDL_ShowWindow(w));
    expect(w, SDL_EVENT_WINDOW_SHOWN, SDL_WINDOW_HIDDEN, 0);
    assert(SDL_ShowWindow(other));
    expect(other, SDL_EVENT_WINDOW_SHOWN, SDL_WINDOW_HIDDEN, 0);
    for (int i = 0; i < 3; ++i) {
        SDL_Window *target = (i & 1) ? other : w;
        SDL_Window *previous = (i & 1) ? w : other;
        // Give the previous window focus first if the manager placed it
        // elsewhere. Drain any automatic focus events before requesting it.
        if (!(SDL_GetWindowFlags(previous) & SDL_WINDOW_INPUT_FOCUS)) {
            assert(SDL_RaiseWindow(previous));
            expect(previous, SDL_EVENT_WINDOW_FOCUS_GAINED, SDL_WINDOW_INPUT_FOCUS, SDL_WINDOW_INPUT_FOCUS);
        }
        assert(SDL_RaiseWindow(target));
        expect(target, SDL_EVENT_WINDOW_FOCUS_GAINED, SDL_WINDOW_INPUT_FOCUS, SDL_WINDOW_INPUT_FOCUS);
        assert(!(SDL_GetWindowFlags(previous) & SDL_WINDOW_INPUT_FOCUS));
    }
    assert(SDL_SetWindowSize(w, 410, 263));
    expect(w, SDL_EVENT_WINDOW_RESIZED, mode, 0);
    assert(SDL_MaximizeWindow(w));
    expect(w, SDL_EVENT_WINDOW_MAXIMIZED, mode, SDL_WINDOW_MAXIMIZED);
    assert(SDL_RestoreWindow(w));
    expect(w, SDL_EVENT_WINDOW_RESTORED, mode, 0);
    assert(SDL_MinimizeWindow(w));
    expect(w, SDL_EVENT_WINDOW_MINIMIZED, mode, SDL_WINDOW_MINIMIZED);
    assert(SDL_RestoreWindow(w));
    expect(w, SDL_EVENT_WINDOW_RESTORED, mode, 0);
    assert(SDL_SetWindowFullscreen(w, true));
    expect(w, SDL_EVENT_WINDOW_ENTER_FULLSCREEN, mode, SDL_WINDOW_FULLSCREEN);
    assert(SDL_SetWindowFullscreen(w, false));
    expect(w, SDL_EVENT_WINDOW_LEAVE_FULLSCREEN, mode, 0);
    assert(SDL_SyncWindow(w));
    int width, height;
    assert(SDL_GetWindowSize(w, &width, &height));
    assert(width == 410 && height == 263);
    assert(SDL_HideWindow(w));
    expect(w, SDL_EVENT_WINDOW_HIDDEN, SDL_WINDOW_HIDDEN, SDL_WINDOW_HIDDEN);
    SDL_DestroyWindow(other);
    SDL_DestroyWindow(w);
    SDL_Quit();
    return 0;
}
