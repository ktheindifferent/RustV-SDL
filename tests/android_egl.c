/* Exercise Android context transitions without a display server.
   SPDX-License-Identifier: Zlib */
#undef NDEBUG
#define SDL_MAIN_HANDLED
#include "SDL_internal.h"
#include "video/SDL_sysvideo.h"
#include "video/android/SDL_androidwindow.h"
#include "video/android/SDL_androidgl.h"
#include <assert.h>
#include <stdio.h>

static EGLSurface surface;
static EGLContext active;
static int calls;

static EGLBoolean EGLAPIENTRY make_current(EGLDisplay display, EGLSurface draw,
                                           EGLSurface read, EGLContext context)
{
    assert(display != EGL_NO_DISPLAY && draw == read);
    ++calls;
    surface = draw;
    active = context;
    return EGL_TRUE;
}

int main(void)
{
    SDL_EGL_VideoData egl = { .eglMakeCurrent = make_current };
    SDL_VideoDevice device = { .egl_data = &egl };
    SDL_WindowData data = { 0 };
    SDL_Window window = { .internal = &data };
    egl.egl_display = (EGLDisplay)&device;
    data.egl_surface = (EGLSurface)&window;
    SDL_GLContext context = (SDL_GLContext)&data;

    assert(Android_GLES_MakeCurrent(&device, &window, context));
    assert(calls == 1 && active == (EGLContext)context && surface == data.egl_surface);
    assert(Android_GLES_MakeCurrent(&device, &window, NULL));
    assert(calls == 2 && active == EGL_NO_CONTEXT && surface == EGL_NO_SURFACE);

    /* The Java SurfaceView disappeared. Do not tell SDL a renderer has a
       context if the only available operation would be to clear one. */
    data.egl_surface = EGL_NO_SURFACE;
    assert(!Android_GLES_MakeCurrent(&device, &window, context));
    assert(calls == 2 && active == EGL_NO_CONTEXT);
    device.gl_allow_no_surface = true;
    assert(Android_GLES_MakeCurrent(&device, &window, context));
    assert(calls == 3 && active == (EGLContext)context && surface == EGL_NO_SURFACE);
    assert(Android_GLES_MakeCurrent(&device, NULL, context));
    assert(calls == 4 && active == (EGLContext)context && surface == EGL_NO_SURFACE);
    assert(Android_GLES_MakeCurrent(&device, NULL, NULL));
    assert(calls == 5 && active == EGL_NO_CONTEXT && surface == EGL_NO_SURFACE);
    puts("Android EGL surface loss, surfaceless binding and unbind passed");
    return 0;
}
