// SPDX-License-Identifier: Zlib
// Install a synchronous image source through SDL's dummy driver table.
// No hardware, media library or background image producer.
#include "SDL_internal.h"
#include "camera/SDL_syscamera.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%d: %s (%s)\n", __LINE__, #c, SDL_GetError()); exit(1); } } while (0)
static const SDL_CameraSpec native = { SDL_PIXELFORMAT_RGBA32, SDL_COLORSPACE_SRGB, 20, 12, 30, 1 };
static SDL_Camera *source;
static unsigned frames, releases, opens, closes, checked;
static unsigned pixels;
static bool (*original)(SDL_CameraDriverImpl *);

#ifdef CHECK_RUSTV
// Fail one SDL allocation at a time after the backend claims its device.
// This fixture runs synchronously, including the producer and callbacks.
static SDL_malloc_func alloc;
static SDL_calloc_func alloc_zero;
static SDL_realloc_func resize;
static unsigned allocation, fault;
static bool counting, reject, reject_early;
static bool inject(void) { return counting && ++allocation == fault; }
static void * SDLCALL reserve(size_t bytes) { return inject() ? NULL : alloc(bytes); }
static void * SDLCALL zero(size_t n, size_t size) { return inject() ? NULL : alloc_zero(n, size); }
static void * SDLCALL grow(void *p, size_t size) { return inject() ? NULL : resize(p, size); }

static void install_allocator(void)
{
    SDL_free_func release_memory;
    SDL_GetMemoryFunctions(&alloc, &alloc_zero, &resize, &release_memory);
    CHECK(SDL_SetMemoryFunctions(reserve, zero, grow, release_memory));
}
#endif

static void detect(void)
{
    source = SDL_AddCamera("Fixture", SDL_CAMERA_POSITION_FRONT_FACING, 1, &native, &frames);
    CHECK(source);
}

static bool start(SDL_Camera *device, const SDL_CameraSpec *spec)
{
    CHECK(device == source && device->handle == &frames);
    CHECK(spec->width == native.width && spec->height == native.height && spec->format == native.format);
#ifdef CHECK_RUSTV
    if (reject_early) return false;
#endif
    device->hidden = (struct SDL_PrivateCameraData *)&frames;
    opens++;
#ifdef CHECK_RUSTV
    if (reject) return false;
#endif
    SDL_CameraPermissionOutcome(device, true);
#ifdef CHECK_RUSTV
    counting = true;
#endif
    return true;
}

static void stop(SDL_Camera *device)
{
#ifdef CHECK_RUSTV
    counting = false;
#endif
    CHECK(device == source && frames == releases);
    device->hidden = NULL;
    closes++;
}

static SDL_CameraFrameResult produce(SDL_Camera *device, SDL_Surface *frame, Uint64 *timestamp, float *rotation)
{
    CHECK(device == source && !frame->pixels);
    frames++;
    frame->pitch = 4 * native.width + 8; // padding must stay off the output
    frame->pixels = SDL_calloc(native.height, frame->pitch);
    CHECK(frame->pixels);
    for (int y = 0; y < native.height; ++y) {
        Uint8 *row = (Uint8 *)frame->pixels + y * frame->pitch;
        for (int x = 0; x < native.width; ++x) {
            row[4*x] = (Uint8)(31*x + frames);
            row[4*x+1] = (Uint8)(59*y);
            row[4*x+2] = (Uint8)(7*y + x);
            row[4*x+3] = 255;
        }
    }
    *timestamp = frames * SDL_MS_TO_NS(33);
    *rotation = (frames & 1) ? 90.0f : 0.0f;
    return SDL_CAMERA_FRAME_READY;
}

static void release(SDL_Camera *device, SDL_Surface *frame)
{
    CHECK(device == source && frame->pixels);
    SDL_free(frame->pixels);
    releases++;
}

static bool install(SDL_CameraDriverImpl *driver)
{
    CHECK(original(driver));
    driver->DetectDevices = detect;
    driver->OpenDevice = start;
    driver->CloseDevice = stop;
    driver->AcquireFrame = produce;
    driver->ReleaseFrame = release;
    driver->ProvidesOwnCallbackThread = true;
    return true;
}

static SDL_Surface *next(SDL_Camera *camera, const SDL_CameraSpec *want, Uint64 *previous)
{
    Uint64 timestamp = 0;
    SDL_Surface *frame = SDL_AcquireCameraFrame(camera, &timestamp);
    CHECK(frame && frame->w == want->width && frame->h == want->height);
    CHECK(frame->format == want->format && frame->pitch >= 4 * want->width);
    if (*previous) CHECK(timestamp - *previous >= SDL_MS_TO_NS(33));
    *previous = timestamp;
    float rotation = SDL_GetFloatProperty(SDL_GetSurfaceProperties(frame), SDL_PROP_SURFACE_ROTATION_FLOAT, -1);
    CHECK(rotation == 0 || rotation == 90);
    const Uint32 header[12] = { checked, (Uint32)frame->w, (Uint32)frame->h, frame->format, (Uint32)rotation };
    CHECK(fwrite(header, sizeof(header), 1, stdout) == 1);
    pixels += frame->w * frame->h;
    for (int y = 0; y < frame->h; ++y) {
        const Uint8 *row = (Uint8 *)frame->pixels + y * frame->pitch;
        for (int x = 0; x < frame->w; x += 12) {
            Uint32 samples[12] = { 0 };
            SDL_memcpy(samples, row + x * 4, (size_t)SDL_min(12, frame->w - x) * 4);
            CHECK(fwrite(samples, sizeof(samples), 1, stdout) == 1);
        }
    }
    checked++;
    return frame;
}

static void session(SDL_CameraID id, SDL_CameraSpec want)
{
    SDL_Camera *camera = SDL_OpenCamera(id, &want);
#ifdef CHECK_RUSTV
    counting = false;
#endif
    CHECK(camera && SDL_GetCameraID(camera) == id);
    CHECK(!SDL_OpenCamera(id, &want));
    CHECK(SDL_GetCameraPermissionState(camera) == SDL_CAMERA_PERMISSION_STATE_APPROVED);
#ifdef CHECK_RUSTV
    // Each open needs a working property set. The upstream snapshot
    // leaves a stale property ID behind when the first handle closes.
    SDL_PropertiesID props = SDL_GetCameraProperties(camera);
    CHECK(SDL_SetNumberProperty(props, "probe", opens));
    CHECK(SDL_GetNumberProperty(props, "probe", 0) == opens);
#endif
    SDL_CameraSpec actual;
    CHECK(SDL_GetCameraFormat(camera, &actual));
    CHECK(actual.width == want.width && actual.height == want.height && actual.format == want.format);
    CHECK(SDL_CameraThreadIterate(camera));
    CHECK(!SDL_AcquireCameraFrame(camera, NULL)); // skip the initial frame
    Uint64 timestamp = 0;
    for (int i = 0; i < 12; ++i) {
        CHECK(SDL_CameraThreadIterate(camera));
        SDL_ReleaseCameraFrame(camera, next(camera, &want, &timestamp));
    }
    // Fill all eight slots, let the producer run ahead, then keep a
    // frame on loan while the device closes. Both lists must drain.
    for (int i = 0; i < 12; ++i) CHECK(SDL_CameraThreadIterate(camera));
    for (int i = 0; i < 7; ++i) SDL_ReleaseCameraFrame(camera, next(camera, &want, &timestamp));
    (void)next(camera, &want, &timestamp);
    CHECK(!SDL_AcquireCameraFrame(camera, NULL));
    CHECK(SDL_CameraThreadIterate(camera));
    SDL_CloseCamera(camera);
    CHECK(closes == opens && frames == releases);
}

#ifdef CHECK_RUSTV
static void check_closed(SDL_CameraID id)
{
    CHECK(SDL_GetCameraName(id) != NULL);
    CHECK(source->hidden == NULL && source->thread == NULL && source->props == 0);
    CHECK(source->acquire_surface == NULL && source->conversion_surface == NULL);
    for (size_t i = 0; i < SDL_arraysize(source->output_surfaces); i++) {
        CHECK(source->output_surfaces[i].surface == NULL);
    }
    CHECK(SDL_GetAtomicInt(&source->refcount) == 1);
    CHECK(opens == closes && frames == releases);
}

static void retry_open(SDL_CameraID id)
{
    SDL_CameraSpec want = native;
    want.format = SDL_PIXELFORMAT_BGRA32;
    want.width = 7;
    want.height = 5;
    reject_early = true;
    CHECK(!SDL_OpenCamera(id, &want));
    reject_early = false;
    check_closed(id);
    reject = true;
    CHECK(!SDL_OpenCamera(id, &want));
    reject = false;
    check_closed(id);

    allocation = 0;
    SDL_Camera *device = SDL_OpenCamera(id, &want);
    counting = false;
    CHECK(device);
    const unsigned total = allocation;
    SDL_CloseCamera(device);
    check_closed(id);
    CHECK(total && total < 1024);

    unsigned failed = 0;
    for (fault = 1; fault <= total; fault++) {
        allocation = 0;
        device = SDL_OpenCamera(id, &want);
        counting = false;
        if (device) SDL_CloseCamera(device);
        else failed++;
        check_closed(id);
    }
    fault = 0;
    CHECK(failed >= SDL_arraysize(source->output_surfaces) + 2);
    device = SDL_OpenCamera(id, &want);
    counting = false;
    CHECK(device && SDL_GetCameraID(device) == id);
    SDL_CloseCamera(device);
    check_closed(id);
    fprintf(stderr, "Retried %u camera allocation failures across %u calls\n", failed, total);
}

// Hold the device mutex until all lookups have retained a live reference.
// Unplug it before any of them can read the position. The thread that
// drops the final reference removes the device from the driver table.
static int SDLCALL position(void *data)
{
    SDL_CameraID id = *(const SDL_CameraID *)data;
    return (int)SDL_GetCameraPosition(id);
}

static void unplug(SDL_CameraID id)
{
    SDL_Thread *readers[4];
    SDL_LockMutex(source->lock);
    for (size_t i = 0; i < SDL_arraysize(readers); i++) {
        readers[i] = SDL_CreateThread(position, "camera-lookup", &id);
        CHECK(readers[i]);
    }
    const Uint64 start_time = SDL_GetTicks();
    while (SDL_GetAtomicInt(&source->refcount) != 1 + (int)SDL_arraysize(readers)) {
        CHECK(SDL_GetTicks() - start_time < 10000);
        SDL_Delay(1);
    }
    SDL_CameraDisconnected(source);
    CHECK(SDL_GetAtomicInt(&source->refcount) == (int)SDL_arraysize(readers));
    SDL_UnlockMutex(source->lock);
    source = NULL;
    for (size_t i = 0; i < SDL_arraysize(readers); i++) {
        int value;
        SDL_WaitThread(readers[i], &value);
        CHECK(value == SDL_CAMERA_POSITION_FRONT_FACING);
    }
    CHECK(SDL_GetCameraPosition(id) == SDL_CAMERA_POSITION_UNKNOWN);
    CHECK(!SDL_OpenCamera(id, NULL));
    fprintf(stderr, "Four retained lookups completed across unplug\n");
}
#endif

int main(void)
{
#ifdef CHECK_RUSTV
    install_allocator();
#endif
    original = DUMMYCAMERA_bootstrap.init;
    DUMMYCAMERA_bootstrap.init = install;
    CHECK(SDL_SetHint(SDL_HINT_CAMERA_DRIVER, "dummy"));
    CHECK(SDL_Init(SDL_INIT_CAMERA));
    int count;
    SDL_CameraID *ids = SDL_GetCameras(&count);
    CHECK(ids && count == 1);
    for (int i = 0; i < 24; ++i) {
        SDL_CameraSpec want = native;
        if (i & 1) want.format = SDL_PIXELFORMAT_BGRA32;
        if (i % 3 == 1) { want.width = 7; want.height = 5; }
        if (i % 3 == 2) { want.width = 37; want.height = 19; }
        session(ids[0], want);
    }
    CHECK(opens == 24 && closes == 24 && checked == 480 && frames == 624);
    const Uint32 summary[12] = { opens, closes, checked, frames, releases, pixels };
    CHECK(fwrite(summary, sizeof(summary), 1, stdout) == 1);
#ifdef CHECK_RUSTV
    retry_open(ids[0]);
    unplug(ids[0]);
#endif
    SDL_free(ids);
    SDL_Quit();
    DUMMYCAMERA_bootstrap.init = original;
    return 0;
}
