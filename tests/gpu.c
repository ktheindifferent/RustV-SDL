/* Vulkan command, transfer, fence and presentation probe.
   SPDX-License-Identifier: Zlib */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "GPU check failed at line %d (%s): %s\n", \
                __LINE__, #expr, SDL_GetError()); \
        exit(1); \
    } \
} while (0)

enum { WIDTH = 37, HEIGHT = 23, STRIDE = 48, FRAMES = 23 };

static void clear(SDL_GPUCommandBuffer *commands, SDL_GPUTexture *texture, int frame)
{
    const SDL_GPUColorTargetInfo target = {
        .texture = texture,
        .load_op = SDL_GPU_LOADOP_CLEAR,
        .store_op = SDL_GPU_STOREOP_STORE,
        .clear_color = { (float)(frame & 1), (float)((frame >> 1) & 1),
                         (float)((frame >> 2) & 1), 1.0f },
    };
    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(commands, &target, 1, NULL);
    CHECK(pass);
    SDL_EndGPURenderPass(pass);
}

static void readback(SDL_GPUDevice *device)
{
    const SDL_GPUTextureCreateInfo texture_info = {
        .type = SDL_GPU_TEXTURETYPE_2D,
        .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        .usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER,
        .width = WIDTH, .height = HEIGHT,
        .layer_count_or_depth = 1, .num_levels = 1,
    };
    SDL_GPUTexture *texture = SDL_CreateGPUTexture(device, &texture_info);
    CHECK(texture);
    const SDL_GPUTransferBufferCreateInfo buffer_info = {
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD,
        .size = STRIDE * HEIGHT * 4 * FRAMES,
    };
    SDL_GPUTransferBuffer *buffer = SDL_CreateGPUTransferBuffer(device, &buffer_info);
    CHECK(buffer);
    enum { DROP_EARLY = 4 };
    SDL_GPUFence *fences[FRAMES];
    for (int frame = 0; frame < FRAMES; ++frame) {
        SDL_GPUCommandBuffer *commands = SDL_AcquireGPUCommandBuffer(device);
        CHECK(commands);
        clear(commands, texture, frame);
        SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(commands);
        CHECK(copy);
        const SDL_GPUTextureRegion source = { .texture = texture, .w = WIDTH, .h = HEIGHT, .d = 1 };
        const SDL_GPUTextureTransferInfo dest = {
            .transfer_buffer = buffer,
            .offset = (Uint32)(frame * STRIDE * HEIGHT * 4),
            .pixels_per_row = STRIDE, .rows_per_layer = HEIGHT,
        };
        SDL_DownloadFromGPUTexture(copy, &source, &dest);
        SDL_EndGPUCopyPass(copy);
        fences[frame] = SDL_SubmitGPUCommandBufferAndAcquireFence(commands);
        CHECK(fences[frame]);
        if (frame < DROP_EARLY) {
            /* The command buffer still needs this fence for completion. */
            SDL_ReleaseGPUFence(device, fences[frame]);
            fences[frame] = NULL;
        }
    }
    /* Exercise both inline and dynamically allocated fence storage. */
    CHECK(SDL_WaitForGPUFences(device, false, fences + DROP_EARLY, 2));
    CHECK(SDL_WaitForGPUFences(device, true, fences + DROP_EARLY, FRAMES - DROP_EARLY));
    CHECK(SDL_WaitForGPUIdle(device));
    const Uint8 *pixels = SDL_MapGPUTransferBuffer(device, buffer, false);
    CHECK(pixels);
    for (int frame = 0; frame < FRAMES; ++frame) {
        if (fences[frame]) {
            CHECK(SDL_QueryGPUFence(device, fences[frame]));
            SDL_ReleaseGPUFence(device, fences[frame]);
        }
        const Uint8 expected[4] = { (frame & 1) ? 255 : 0, (frame & 2) ? 255 : 0,
                                    (frame & 4) ? 255 : 0, 255 };
        for (int y = 0; y < HEIGHT; ++y) {
            for (int x = 0; x < WIDTH; ++x) {
                int offset = ((frame * HEIGHT + y) * STRIDE + x) * 4;
                if (SDL_memcmp(pixels + offset, expected, sizeof(expected)) != 0) {
                    fprintf(stderr, "Unexpected pixel at frame %d (%d,%d)\n", frame, x, y);
                    exit(1);
                }
            }
        }
    }
    SDL_UnmapGPUTransferBuffer(device, buffer);
    SDL_ReleaseGPUTransferBuffer(device, buffer);
    SDL_ReleaseGPUTexture(device, texture);
    printf("Verified %d RGBA pixels across %d GPU submissions\n", WIDTH * HEIGHT * FRAMES, FRAMES);
}

static void present(SDL_GPUDevice *device, SDL_Window *window, bool resize)
{
    CHECK(SDL_ClaimWindowForGPUDevice(device, window));
    int presented = 0;
    bool changed = false;
    bool resized = false;
    for (int n = 0; n < 48 && presented < 8; ++n) {
        if (resize && !changed && presented == 3) {
            CHECK(SDL_SetWindowSize(window, 512, 288));
            CHECK(SDL_SyncWindow(window));
            changed = true;
        }
        SDL_PumpEvents();
        SDL_GPUCommandBuffer *commands = SDL_AcquireGPUCommandBuffer(device);
        CHECK(commands);
        SDL_GPUTexture *frame = NULL;
        Uint32 width = 0, height = 0;
        if (resize && n % 2 == 0) {
            CHECK(SDL_AcquireGPUSwapchainTexture(commands, window, &frame, &width, &height));
        } else {
            CHECK(SDL_WaitAndAcquireGPUSwapchainTexture(commands, window, &frame, &width, &height));
        }
        if (frame) {
            CHECK(width && height);
            if (changed && width == 512 && height == 288) {
                resized = true;
            }
            clear(commands, frame, presented++);
        }
        CHECK(SDL_SubmitGPUCommandBuffer(commands));
        if (!frame) {
            SDL_Delay(10);
        }
    }
    CHECK(presented == 8);
    CHECK(!resize || resized);
    CHECK(SDL_WaitForGPUIdle(device));
    SDL_ReleaseWindowFromGPUDevice(device, window);
    printf("Presented %d frames on %s\n", presented, SDL_GetCurrentVideoDriver());
}

/* Exercise two live claims, resize the same window twice and destroy
   the device with two references to the surviving window. */
static SDL_GPUDevice *windows(SDL_GPUDevice *device, SDL_Window *window)
{
    SDL_Window *other = SDL_CreateWindow("RustV-SDL second window", 320, 200, 0);
    CHECK(other);
    CHECK(SDL_ClaimWindowForGPUDevice(device, window));
    CHECK(SDL_ClaimWindowForGPUDevice(device, other));
    CHECK(SDL_ClaimWindowForGPUDevice(device, other));
    CHECK(SDL_WindowSupportsGPUPresentMode(device, window, SDL_GPU_PRESENTMODE_VSYNC));
    CHECK(SDL_WindowSupportsGPUSwapchainComposition(device, other, SDL_GPU_SWAPCHAINCOMPOSITION_SDR));
    present(device, window, true);
    SDL_ReleaseWindowFromGPUDevice(device, window);
    /* A kiosk compositor may withhold callbacks from covered windows.
       Show the intended presentation target explicitly on each switch. */
    CHECK(SDL_HideWindow(window));
    /* Removing the first entry moves the last one. It must remain usable. */
    SDL_ReleaseWindowFromGPUDevice(device, other);
    CHECK(SDL_WaitForGPUSwapchain(device, other));
    present(device, other, true);
    CHECK(SDL_ClaimWindowForGPUDevice(device, other));
    SDL_DestroyGPUDevice(device);

    device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, true, "vulkan");
    CHECK(device);
    present(device, other, false);
    SDL_DestroyWindow(other);
    CHECK(SDL_ShowWindow(window));
    CHECK(SDL_SyncWindow(window));
    return device;
}

/* Use one command buffer and fence for two live swapchains. Run this on
   a desktop compositor that presents both windows at the same time. */
static void paired(SDL_GPUDevice *device, SDL_Window *first)
{
    SDL_Window *second = SDL_CreateWindow("RustV-SDL paired", 320, 240, 0);
    CHECK(second);
    SDL_Window *targets[] = { first, second };
    for (int i = 0; i < 2; ++i) {
        CHECK(SDL_ClaimWindowForGPUDevice(device, targets[i]));
        CHECK(SDL_SetGPUSwapchainParameters(device, targets[i],
            SDL_GPU_SWAPCHAINCOMPOSITION_SDR, SDL_GPU_PRESENTMODE_VSYNC));
    }
    for (Uint32 limit = 1; limit <= 3; ++limit) {
        CHECK(SDL_SetGPUAllowedFramesInFlight(device, limit));
        int paired = 0;
        for (int attempt = 0; attempt < 48 && paired < 8; ++attempt) {
            SDL_PumpEvents();
            SDL_GPUCommandBuffer *commands = SDL_AcquireGPUCommandBuffer(device);
            CHECK(commands);
            int count = 0;
            for (int i = 0; i < 2; ++i) {
                SDL_GPUTexture *image = NULL;
                SDL_Window *window = targets[(attempt + i) % 2];
                CHECK(SDL_WaitAndAcquireGPUSwapchainTexture(commands, window, &image, NULL, NULL));
                if (image) {
                    clear(commands, image, attempt + i);
                    ++count;
                }
            }
            SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commands);
            CHECK(fence);
            CHECK(SDL_WaitForGPUFences(device, true, &fence, 1));
            SDL_ReleaseGPUFence(device, fence);
            if (count == 2) {
                ++paired;
            } else {
                SDL_Delay(10);
            }
        }
        CHECK(paired == 8);
    }
    CHECK(SDL_WaitForGPUIdle(device));
    SDL_ReleaseWindowFromGPUDevice(device, first);
    SDL_ReleaseWindowFromGPUDevice(device, second);
    SDL_DestroyWindow(second);
    printf("Presented 24 pairs on %s at three frame limits\n", SDL_GetCurrentVideoDriver());
}

int main(int argc, char **argv)
{
    bool headless = argc == 2 && SDL_strcmp(argv[1], "--headless") == 0;
    bool recreate = argc == 2 && SDL_strcmp(argv[1], "--recreate") == 0;
    bool multiple = argc == 2 && SDL_strcmp(argv[1], "--multi-window") == 0;
    bool pairs = argc == 2 && SDL_strcmp(argv[1], "--paired") == 0;
    CHECK(argc == 1 || headless || recreate || multiple || pairs);
    CHECK(SDL_Init(SDL_INIT_VIDEO));
    SDL_GPUDevice *device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, true, "vulkan");
    CHECK(device);
    readback(device);
    if (!headless) {
        SDL_Window *window = SDL_CreateWindow("RustV-SDL GPU test", 384, 216, SDL_WINDOW_RESIZABLE);
        CHECK(window);
        if (multiple) {
            device = windows(device, window);
        }
        if (pairs) {
            paired(device, window);
        } else {
            present(device, window, recreate);
        }
        if (recreate) {
            present(device, window, false);
        }
        SDL_DestroyWindow(window);
    }
    SDL_DestroyGPUDevice(device);
    SDL_Quit();
    return 0;
}
