// RustV-SDL Linux interop checks. SPDX-License-Identifier: Zlib
// Build with the headers and feature macros of the consuming project.
#ifdef RUSTV_SDL_LINUX
#include "SDL_internal.h"
#include "events/SDL_eventwatch_c.h"
#include "video/SDL_sysvideo.h"
#include "thread/SDL_thread_c.h"
#include "thread/pthread/SDL_sysmutex_c.h"
#include <stddef.h>
#include <signal.h>

#define CHECK_LAYOUT(type, bytes, align) \
    _Static_assert(sizeof(type) == bytes, "Unexpected size of " #type); \
    _Static_assert(_Alignof(type) == align, "Unexpected alignment of " #type)
#define CHECK_FIELD(type, member, offset) \
    _Static_assert(offsetof(type, member) == offset, "Unexpected offset of " #type "." #member)

CHECK_LAYOUT(struct sigaction, 152, 8);
CHECK_FIELD(struct sigaction, sa_flags, 136);
CHECK_LAYOUT(SDL_AtomicInt, 4, 4);
CHECK_LAYOUT(SDL_InitState, 24, 8);
CHECK_FIELD(SDL_InitState, thread, 8);
CHECK_LAYOUT(SDL_Thread, 144, 8);
CHECK_FIELD(SDL_Thread, stacksize, 104);
CHECK_FIELD(SDL_Thread, userfunc, 112);
CHECK_LAYOUT(SDL_Mutex, 40, 8);
CHECK_LAYOUT(SDL_AsyncIOOutcome, 56, 8);
CHECK_FIELD(SDL_AsyncIOOutcome, bytes_transferred, 40);
CHECK_FIELD(SDL_AsyncIOOutcome, userdata, 48);
CHECK_LAYOUT(SDL_Event, 128, 8);
CHECK_LAYOUT(SDL_EventWatchList, 48, 8);
CHECK_FIELD(SDL_EventWatchList, watchers, 32);
CHECK_LAYOUT(SDL_Window, 456, 8);
CHECK_FIELD(SDL_Window, internal, 392);
CHECK_LAYOUT(SDL_DisplayMode, 40, 8);
CHECK_LAYOUT(SDL_VideoDisplay, 136, 8);
CHECK_FIELD(SDL_VideoDisplay, current_orientation, 84);
// The tail also has optional GL/EGL driver slots.
CHECK_FIELD(SDL_VideoDevice, windows, 840);
CHECK_FIELD(SDL_VideoDevice, is_quitting, 925);
CHECK_FIELD(SDL_VideoDevice, internal, 1664);
#endif
