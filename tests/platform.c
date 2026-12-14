// SPDX-License-Identifier: Zlib
#define _POSIX_C_SOURCE 200809L
#include <SDL3/SDL.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "%s failed at line %d. %s\n", #expr, __LINE__, SDL_GetError()); \
        return 1; \
    } \
} while (0)

static volatile sig_atomic_t application_calls;

static void application_handler(int signum)
{
    application_calls = signum;
}

static int SDLCALL signal_from_worker(void *unused)
{
    (void)unused;
    return raise(SIGINT);
}

static bool SDLCALL count_quit(void *userdata, SDL_Event *event)
{
    if (event->type == SDL_EVENT_QUIT) {
        ++*(int *)userdata;
    }
    return true;
}

static int check_signals(void)
{
    // These dispositions are local to this short-lived process. Never
    // signal a parent, a process group or another running SDL application.
    struct sigaction action = {0};
    sigemptyset(&action.sa_mask);
    action.sa_handler = SIG_DFL;
    CHECK(sigaction(SIGINT, &action, NULL) == 0);
    action.sa_handler = SIG_IGN;
    CHECK(sigaction(SIGTERM, &action, NULL) == 0);
    CHECK(SDL_SetHintWithPriority(SDL_HINT_NO_SIGNAL_HANDLERS, "0", SDL_HINT_OVERRIDE));
    CHECK(SDL_Init(SDL_INIT_EVENTS));
    CHECK(sigaction(SIGTERM, NULL, &action) == 0 && action.sa_handler == SIG_IGN);
    CHECK(sigaction(SIGINT, NULL, &action) == 0 && action.sa_handler != SIG_DFL);
    int calls = 0, status = -1;
    CHECK(SDL_AddEventWatch(count_quit, &calls));
    SDL_Thread *worker = SDL_CreateThread(signal_from_worker, "events worker", NULL);
    CHECK(worker);
    SDL_WaitThread(worker, &status);
    CHECK(status == 0 && calls == 0);
    CHECK(raise(SIGINT) == 0 && calls == 0);
    SDL_PumpEvents();
    CHECK(calls == 1 && SDL_HasEvent(SDL_EVENT_QUIT));
    SDL_FlushEvent(SDL_EVENT_QUIT);
    SDL_PumpEvents();
    CHECK(calls == 1 && !SDL_HasEvent(SDL_EVENT_QUIT));
    SDL_RemoveEventWatch(count_quit, &calls);
    SDL_Quit();
    CHECK(sigaction(SIGINT, NULL, &action) == 0 && action.sa_handler == SIG_DFL);
    CHECK(sigaction(SIGTERM, NULL, &action) == 0 && action.sa_handler == SIG_IGN);

    action.sa_handler = application_handler;
    CHECK(sigaction(SIGINT, &action, NULL) == 0);
    CHECK(SDL_Init(SDL_INIT_EVENTS));
    CHECK(raise(SIGINT) == 0 && application_calls == SIGINT);
    CHECK(sigaction(SIGINT, NULL, &action) == 0 && action.sa_handler == application_handler);
    SDL_Quit();
    CHECK(sigaction(SIGINT, NULL, &action) == 0 && action.sa_handler == application_handler);

    action.sa_handler = SIG_DFL;
    CHECK(sigaction(SIGINT, &action, NULL) == 0);
    CHECK(SDL_SetHintWithPriority(SDL_HINT_NO_SIGNAL_HANDLERS, "1", SDL_HINT_OVERRIDE));
    CHECK(SDL_Init(SDL_INIT_EVENTS));
    CHECK(sigaction(SIGINT, NULL, &action) == 0 && action.sa_handler == SIG_DFL);
    SDL_Quit();
    return 0;
}

static int check_async(const char *path)
{
    unsigned char data[4099];
    for (size_t i = 0; i < sizeof(data); ++i) {
        data[i] = (unsigned char)(i * 87 + i / 8);
    }
    CHECK(SDL_Init(0));
    CHECK(SDL_SaveFile(path, data, sizeof(data)));
    SDL_AsyncIOQueue *queue = SDL_CreateAsyncIOQueue();
    CHECK(queue);
    CHECK(!SDL_AsyncIOFromFile(path, "unknown"));
    SDL_ClearError();
    CHECK(SDL_LoadFileAsync(path, queue, data));
    SDL_AsyncIOOutcome event;
    const Uint64 deadline = SDL_GetTicks() + 10000;
    while (!SDL_WaitAsyncIOResult(queue, &event, 250)) {
        CHECK(SDL_GetTicks() < deadline);
    }
    CHECK(event.type == SDL_ASYNCIO_TASK_READ && event.result == SDL_ASYNCIO_COMPLETE);
    CHECK(event.userdata == data && event.bytes_transferred == sizeof(data));
    CHECK(event.buffer && memcmp(event.buffer, data, sizeof(data)) == 0);
    CHECK(((unsigned char *)event.buffer)[sizeof(data)] == 0);
    SDL_free(event.buffer);
    SDL_DestroyAsyncIOQueue(queue);
    SDL_Quit();
    return 0;
}

static int check_paths(int fd, const char *path)
{
    SDL_PathInfo info;
    struct stat st;
    /* A sparse file also checks the width of the size and offset fields. */
    const off_t length = ((off_t)1 << 33) + 19;
    const struct timespec times[2] = { { 1234567890, 123456789 }, { 1700000000, 876543210 } };
    CHECK(ftruncate(fd, length) == 0);
    CHECK(futimens(fd, times) == 0);
    CHECK(fstat(fd, &st) == 0);
    CHECK(SDL_GetPathInfo(path, &info));
    CHECK(info.type == SDL_PATHTYPE_FILE && info.size == (Uint64)length);
    CHECK(info.access_time == st.st_atim.tv_sec * SDL_NS_PER_SECOND + st.st_atim.tv_nsec);
    CHECK(info.modify_time == st.st_mtim.tv_sec * SDL_NS_PER_SECOND + st.st_mtim.tv_nsec);
    CHECK(SDL_GetPathInfo("/tmp", &info));
    CHECK(info.type == SDL_PATHTYPE_DIRECTORY);
    CHECK(ftruncate(fd, 0) == 0);
    return 0;
}

static int check_process(const char *self)
{
    /* With user-mode emulation a spawned child may need its own interpreter. */
    const char *runner = getenv("RUSTV_SDL_TEST_EMULATOR");
    const char *args[] = { runner, self, "--echo", NULL };
    struct sigaction disposition = {0};
    sigemptyset(&disposition.sa_mask);
    disposition.sa_handler = application_handler;
    CHECK(sigaction(SIGPIPE, &disposition, NULL) == 0);
    CHECK(SDL_Init(0));
    SDL_Process *child = SDL_CreateProcess(runner ? args : args + 1, true);
    CHECK(child);
    CHECK(sigaction(SIGPIPE, NULL, &disposition) == 0);
    CHECK(disposition.sa_handler == application_handler);

    const char input[] = "file\0data\n";
    SDL_IOStream *pipe = SDL_GetProcessInput(child);
    CHECK(pipe);
    CHECK(SDL_WriteIO(pipe, input, sizeof(input)) == sizeof(input));
    CHECK(SDL_CloseIO(pipe));
    int status = 0;
    size_t count = 0;
    void *output = SDL_ReadProcess(child, &count, &status);
    CHECK(output && status == 42 && count == sizeof(input));
    CHECK(memcmp(output, input, count) == 0);
    SDL_free(output);
    SDL_DestroyProcess(child);
    SDL_Quit();
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "--echo") == 0) {
        int ch;
        while ((ch = getchar()) != EOF) {
            if (putchar(ch) == EOF) {
                return 1;
            }
        }
        return ferror(stdin) || fflush(stdout) ? 1 : 42;
    }
    CHECK(check_signals() == 0);
    CHECK(check_process(argv[0]) == 0);
    char path[] = "/tmp/rustv-async-XXXXXX";
    int fd = mkstemp(path);
    CHECK(fd >= 0);
    int result = check_paths(fd, path);
    close(fd);
    if (result == 0) {
        result = check_async(path);
    }
    unlink(path);
    CHECK(result == 0);
    puts("Signal dispositions, quit events, child process I/O, path metadata and asynchronous reads passed");
    return 0;
}
