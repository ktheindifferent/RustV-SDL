/* Vararg forwarding through SDL's public API and internal bridges.
   SPDX-License-Identifier: Zlib */
#undef NDEBUG
#include <SDL3/SDL.h>
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

/* Use more than six integer and eight floating-point arguments. The callee
   must correctly consume register arguments and the overflow area. */
#define FORMAT "%d:%s:%lld:%08x:%d:%d:%d:%s:%.1f/%.1f/%.1f/%.1f/%.1f/%.1f/%.1f/%.1f/%.1f/%.1f"
#define VALUES -71, "text", 8589934595LL, 0xcafeu, 9, 1, 22, "end", \
    0.5, 1.5, 2.5, 3.5, 4.5, 5.5, 6.5, 7.5, 8.5, 9.5
static const char expected[] =
    "-71:text:8589934595:0000cafe:9:1:22:end:0.5/1.5/2.5/3.5/4.5/5.5/6.5/7.5/8.5/9.5";
#if defined(__GLIBC__)
/* Feed native C lists directly to the V entries, bypassing SDL's assembly
   entries. A va_copy of an empty list must never inspect the first slot. */
static void check_v_list(const char *expected_text, const char *format, ...)
{
    va_list args, copy;
    char formatted[1024];
    char *allocated = NULL;
    const int size = (int)strlen(expected_text);
    va_start(args, format);
    va_copy(copy, args);
    assert(SDL_vsnprintf(formatted, sizeof(formatted), format, copy) == size);
    va_end(copy);
    assert(!strcmp(formatted, expected_text));
    va_copy(copy, args);
    assert(SDL_vasprintf(&allocated, format, copy) == size);
    va_end(copy);
    assert(allocated && !strcmp(allocated, expected_text));
    SDL_free(allocated);
    assert(!SDL_SetErrorV(format, args));
    va_end(args);
    assert(!strcmp(SDL_GetError(), expected_text));
    assert(SDL_ClearError());
}

static void linux_lists(void)
{
    char buffer[128];
    char long_text[513];
    memset(long_text, 'p', sizeof(long_text) - 1);
    long_text[sizeof(long_text) - 1] = 0;
    check_v_list("literal%", "literal%%");
    check_v_list(long_text, "%s", long_text);
    check_v_list(expected, FORMAT, VALUES);
    /* On LP64D the first long double skips a3 and uses a4/a5.
       The following integer occupies a6, forcing the next aligned pair
       and all subsequent arguments onto the stack. */
    const char *aligned = "1.25:27:-3.50:41:after";
    assert(SDL_snprintf(buffer, sizeof(buffer), "%.2Lf:%d:%.2Lf:%d:%s",
                        1.25L, 27, -3.5L, 41, "after") == (int)strlen(aligned));
    assert(!strcmp(buffer, aligned));
    check_v_list(aligned, "%.2Lf:%d:%.2Lf:%d:%s", 1.25L, 27, -3.5L, 41, "after");
}
#endif

static int logs;
static SDL_LogPriority level;

static void SDLCALL capture(void *user, int category, SDL_LogPriority priority, const char *message)
{
    assert(user == &logs);
    assert(category == SDL_LOG_CATEGORY_APPLICATION);
    assert(priority == level);
    assert(strcmp(message, expected) == 0);
    ++logs;
}

static void log_messages(void)
{
    SDL_LogOutputFunction saved;
    void *user = NULL;
    SDL_GetLogOutputFunction(&saved, &user);
    SDL_SetLogOutputFunction(capture, &logs);
    SDL_SetLogPriority(SDL_LOG_CATEGORY_APPLICATION, SDL_LOG_PRIORITY_TRACE);
    level = SDL_LOG_PRIORITY_INFO;
    SDL_Log(FORMAT, VALUES);
    SDL_LogMessage(SDL_LOG_CATEGORY_APPLICATION, level, FORMAT, VALUES);
    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, FORMAT, VALUES);
    level = SDL_LOG_PRIORITY_TRACE;
    SDL_LogTrace(SDL_LOG_CATEGORY_APPLICATION, FORMAT, VALUES);
    level = SDL_LOG_PRIORITY_VERBOSE;
    SDL_LogVerbose(SDL_LOG_CATEGORY_APPLICATION, FORMAT, VALUES);
    level = SDL_LOG_PRIORITY_DEBUG;
    SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION, FORMAT, VALUES);
    level = SDL_LOG_PRIORITY_WARN;
    SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, FORMAT, VALUES);
    level = SDL_LOG_PRIORITY_ERROR;
    SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, FORMAT, VALUES);
    level = SDL_LOG_PRIORITY_CRITICAL;
    SDL_LogCritical(SDL_LOG_CATEGORY_APPLICATION, FORMAT, VALUES);
    SDL_SetLogOutputFunction(saved, user);
    assert(logs == 9);
}

static void debug_text(void)
{
    SDL_Surface *surface = SDL_CreateSurface(720, 16, SDL_PIXELFORMAT_RGBA32);
    assert(surface);
    SDL_Renderer *renderer = SDL_CreateSoftwareRenderer(surface);
    assert(renderer);
    const size_t bytes = (size_t)surface->h * surface->pitch;
    void *pixels = SDL_malloc(bytes);
    assert(pixels);
    assert(SDL_SetRenderDrawColor(renderer, 220, 180, 96, 255));
    assert(SDL_RenderDebugText(renderer, 3, 2, expected));
    assert(SDL_RenderPresent(renderer));
    SDL_memcpy(pixels, surface->pixels, bytes);
    for (int i = 0; i < 2; i++) {
        SDL_memset(surface->pixels, 0, bytes);
        if (i == 0) {
            assert(SDL_RenderDebugTextFormat(renderer, 3, 2, "%s", expected));
        } else {
            assert(SDL_RenderDebugTextFormat(renderer, 3, 2, FORMAT, VALUES));
        }
        assert(SDL_RenderPresent(renderer));
        assert(!SDL_memcmp(pixels, surface->pixels, bytes));
    }
    printf("Debug text %08x\n", SDL_crc32(0, pixels, bytes));
    SDL_free(pixels);
    SDL_DestroyRenderer(renderer);
    SDL_DestroySurface(surface);
}

int main(void)
{
    char output[192], partial[12], *allocated = NULL;
    wchar_t wide[64];
    const int length = (int)sizeof(expected) - 1;
    assert(SDL_Init(0));
    /* The Win64 ABI also copies unnamed floating-point values into integer
       registers. Exercise this with one, two and three fixed arguments. */
    assert(!SDL_SetError("%.1f/%d", 1.5, 7));
    assert(!strcmp(SDL_GetError(), "1.5/7"));
    assert(SDL_ClearError());
    assert(SDL_asprintf(&allocated, "%.1f/%d", 2.5, 8) == 5);
    assert(allocated && !strcmp(allocated, "2.5/8"));
    SDL_free(allocated);
    allocated = NULL;
    assert(SDL_snprintf(output, sizeof(output), "%.1f/%d", 3.5, 9) == 5);
    assert(!strcmp(output, "3.5/9"));
    assert(SDL_snprintf(output, sizeof(output), FORMAT, VALUES) == length);
    assert(!strcmp(output, expected));
    assert(SDL_snprintf(partial, sizeof(partial), FORMAT, VALUES) == length);
    assert(!strncmp(partial, expected, sizeof(partial) - 1) && !partial[sizeof(partial) - 1]);
    assert(SDL_asprintf(&allocated, FORMAT, VALUES) == length);
    assert(allocated && !strcmp(allocated, expected));
    SDL_free(allocated);
    assert(SDL_swprintf(wide, 64, L"%d-%d-%d-%d-%d-%d-%d-%d", 1,2,3,4,5,6,7,8) == 15);
    assert(!wcscmp(wide, L"1-2-3-4-5-6-7-8"));
    int n[8] = { 0 };
    assert(SDL_sscanf("1 2 3 4 5 6 7 8", "%d %d %d %d %d %d %d %d",
                      n, n+1, n+2, n+3, n+4, n+5, n+6, n+7) == 8);
    for (int i = 0; i < 8; ++i) {
        assert(n[i] == i + 1);
    }
    assert(!SDL_SetError(FORMAT, VALUES));
    assert(!strcmp(SDL_GetError(), expected));
    assert(SDL_ClearError());
    /* Exceed the dispatcher's inline buffer, then reuse the error store. */
    char long_message[1500];
    memset(long_message, 'x', sizeof(long_message) - 1);
    long_message[sizeof(long_message) - 1] = 0;
    assert(!SDL_SetError("%s:%d", long_message, 1234));
    assert(!strncmp(SDL_GetError(), long_message, sizeof(long_message) - 1));
    assert(!strcmp(SDL_GetError() + sizeof(long_message) - 1, ":1234"));
    assert(SDL_ClearError());
    SDL_IOStream *stream = SDL_IOFromDynamicMem();
    assert(stream && SDL_IOprintf(stream, FORMAT, VALUES) == (size_t)length);
    assert(SDL_SeekIO(stream, 0, SDL_IO_SEEK_SET) == 0);
    SDL_memset(output, 0, sizeof(output));
    assert(SDL_ReadIO(stream, output, sizeof(output)) == (size_t)length);
    assert(!strcmp(output, expected));
    assert(SDL_CloseIO(stream));
#if defined(__GLIBC__)
    linux_lists();
#endif
    log_messages();
    debug_text();
    printf("%d log routes, %d formatted bytes\n", logs, length);
    SDL_Quit();
    return 0;
}
