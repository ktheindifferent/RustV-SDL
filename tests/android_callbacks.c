/* The native Android wait protocol, exercised in the static Bionic harness.
   SPDX-License-Identifier: Zlib */
#undef NDEBUG
#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <assert.h>
#include <pthread.h>
#include <stdio.h>

/* Internal lifecycle ABI from src/core/android/SDL_android.h. The public
   SDL queue is independent of the semaphore used to wake its Android pump. */
typedef enum {
    WAKE, PAUSE, RESUME, LOW_MEMORY, DESTROY
} Lifecycle;
extern void Android_SendLifecycleEvent(Lifecycle kind);
extern bool Android_WaitLifecycleEvent(Lifecycle *kind, Sint64 timeout_ns);

static int seen, frames, finished;
static const Uint32 order[] = {
    SDL_EVENT_WILL_ENTER_FOREGROUND, SDL_EVENT_DID_ENTER_FOREGROUND,
    SDL_EVENT_LOW_MEMORY, SDL_EVENT_USER, SDL_EVENT_USER, SDL_EVENT_QUIT,
    SDL_EVENT_TERMINATING,
};

static void SDLCALL next_callback(void *step);

static void *queue_from_worker(void *step)
{
    assert(!SDL_IsMainThread());
    assert(SDL_RunOnMainThread(next_callback, step, false));
    return NULL;
}

static void enqueue(void *step)
{
    pthread_t worker;
    assert(pthread_create(&worker, NULL, queue_from_worker, step) == 0);
    assert(pthread_join(worker, NULL) == 0);
}

static void SDLCALL next_callback(void *step)
{
    assert(SDL_IsMainThread());
    if (step == NULL) {
        /* Queue a second callback after SDL has taken its work list and
           before Android consumes the lifecycle wakes. The loop must not
           sleep between draining those wakes and starting the next list. */
        enqueue(&frames);
    } else {
        assert(step == &frames);
        SDL_Event event = { .type = SDL_EVENT_USER };
        assert(SDL_PushEvent(&event));
    }
}

static SDL_AppResult SDLCALL start(void **state, int argc, char **argv)
{
    assert(SDL_SetHint(SDL_HINT_MAIN_CALLBACK_RATE, "waitevent"));
    assert(SDL_Init(SDL_INIT_EVENTS));
    SDL_PumpEvents(); /* consume the startup JNI resume */
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    SDL_SetEventEnabled(SDL_EVENT_POLL_SENTINEL, true);
    Lifecycle pending;
    while (Android_WaitLifecycleEvent(&pending, 0)) {}
    SDL_Event event;
    for (int i = 0; i < 128; ++i) {
        assert(!SDL_PollEvent(&event));
        /* No wall-clock sampling. An idle poll must never post a wake to
           itself. It would otherwise spin inside SDL_WaitEvent. */
        assert(!Android_WaitLifecycleEvent(&pending, 0));
    }
    SDL_Event batch[3] = {
        { .type = SDL_EVENT_POLL_SENTINEL }, { .type = SDL_EVENT_USER },
        { .type = SDL_EVENT_POLL_SENTINEL },
    };
    assert(SDL_PeepEvents(batch, 3, SDL_ADDEVENT, 0, 0) == 3);
    assert(Android_WaitLifecycleEvent(&pending, 0) && pending == WAKE);
    assert(!Android_WaitLifecycleEvent(&pending, 0));
    assert(SDL_WaitEventTimeout(&event, 100) && event.type == SDL_EVENT_USER);
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);

    /* There is no window. The only foreground notifications are delivered
       directly to the watcher. Neither of them enters the SDL queue. */
    *state = &frames;
    Android_SendLifecycleEvent(RESUME);
    return SDL_APP_CONTINUE;
}

static SDL_AppResult SDLCALL on_event(void *state, SDL_Event *event)
{
    assert(state == &frames && seen < SDL_arraysize(order));
    assert(event->type == order[seen++]);
    return SDL_APP_CONTINUE;
}

static SDL_AppResult SDLCALL render(void *state)
{
    assert(state == &frames);
    switch (++frames) {
    case 1:
        assert(seen == 2);
        Android_SendLifecycleEvent(LOW_MEMORY);
        break;
    case 2: {
        assert(seen == 3);
        SDL_Event event = { .type = SDL_EVENT_USER };
        assert(SDL_PushEvent(&event));
        break;
    }
    case 3:
        assert(seen == 4);
        enqueue(NULL);
        break;
    case 4:
        assert(seen == 5);
        /* The terminating watcher drains QUIT. The app must still exit,
           without another event or a final call to SDL_AppIterate. */
        Android_SendLifecycleEvent(DESTROY);
        break;
    default:
        assert(!"unexpected iteration");
    }
    return SDL_APP_CONTINUE;
}

static void SDLCALL finish(void *state, SDL_AppResult result)
{
    assert(state == &frames && frames == 4);
    assert(seen == SDL_arraysize(order) && result == SDL_APP_SUCCESS);
    ++finished;
}

int main(int argc, char **argv)
{
    SDL_SetMainReady();
    assert(SDL_EnterAppMainCallbacks(argc, argv, start, render, on_event, finish) == 0);
    assert(finished == 1);
    puts("Android callback wait passed 128 idle polls, a mixed batch, resume, low memory, input, worker callbacks and quit");
    return 0;
}
