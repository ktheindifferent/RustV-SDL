/* Exercise the GPU renderer's shader ownership with a recording device.
   SPDX-License-Identifier: Zlib */
#undef NDEBUG
#define SDL_MAIN_HANDLED
#define SDL_MAIN_NOIMPL
#include "render/gpu/SDL_shaders_gpu.h"
#include "render/gpu/shaders/spir-v.h"
#include "render/vulkan/SDL_shaders_vulkan.h"
#include "render/vulkan/VULKAN_PixelShader_Colors.h"
#include "render/vulkan/VULKAN_PixelShader_Textures.h"
#include "render/vulkan/VULKAN_PixelShader_Textures_YUV.h"
#include "render/vulkan/VULKAN_PixelShader_Advanced.h"
#include "render/vulkan/VULKAN_PixelShader_Advanced_YUV.h"
#include "render/vulkan/VULKAN_VertexShader.h"
#ifdef SDL_GPU_D3D12
#include "render/gpu/shaders/dxil.h"
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define PROGRAM(code) { code, sizeof(code) }
struct Bytecode {
    const unsigned char *data;
    size_t size;
};
static const struct Bytecode spirv[] = {
    PROGRAM(linepoint_vert_spv), PROGRAM(tri_color_vert_spv), PROGRAM(tri_texture_vert_spv),
    PROGRAM(color_frag_spv), PROGRAM(texture_rgb_frag_spv), PROGRAM(texture_rgba_frag_spv),
    PROGRAM(texture_advanced_frag_spv)
};
#ifdef SDL_GPU_D3D12
static const struct Bytecode dxil[] = {
    PROGRAM(linepoint_vert_dxil), PROGRAM(tri_color_vert_dxil), PROGRAM(tri_texture_vert_dxil),
    PROGRAM(color_frag_dxil), PROGRAM(texture_rgb_frag_dxil), PROGRAM(texture_rgba_frag_dxil),
    PROGRAM(texture_advanced_frag_dxil)
};
#endif

static int tokens[9];
static SDL_GPUDevice *device = (SDL_GPUDevice *)&tokens[8];
static SDL_GPUShaderFormat formats;
static int calls, releases, fail_at, errors;
static unsigned int requests, written, enabled;

static SDL_GPUShader *handle(int index)
{
    return (SDL_GPUShader *)&tokens[index];
}

SDL_GPUShaderFormat SDLCALL SDL_GetGPUShaderFormats(SDL_GPUDevice *gpu)
{
    assert(gpu == device);
    return formats;
}

bool SDLCALL SDL_SetError(const char *fmt, ...)
{
    assert(strcmp(fmt, "Unsupported GPU backend") == 0);
    ++errors;
    return false;
}

SDL_GPUShader *SDLCALL SDL_CreateGPUShader(SDL_GPUDevice *gpu, const SDL_GPUShaderCreateInfo *info)
{
    const int i = calls++;
    const struct Bytecode *program = spirv;
    assert(gpu == device && i < 7);
#ifdef SDL_GPU_D3D12
    if (!(formats & SDL_GPU_SHADERFORMAT_SPIRV)) {
        assert(info->format == SDL_GPU_SHADERFORMAT_DXIL);
        program = dxil;
    } else
#endif
    {
        assert(info->format == SDL_GPU_SHADERFORMAT_SPIRV);
    }
    assert(info->stage == (i < 3 ? SDL_GPU_SHADERSTAGE_VERTEX : SDL_GPU_SHADERSTAGE_FRAGMENT));
    assert(info->num_samplers == (i < 4 ? 0u : i < 6 ? 1u : 3u));
    assert(info->num_uniform_buffers == 1 && !info->num_storage_buffers && !info->num_storage_textures);
    assert(!info->props && strcmp(info->entrypoint, "main") == 0);
    assert(info->code && info->code_size == program[i].size);
    assert(memcmp(info->code, program[i].data, program[i].size) == 0);
#ifdef RUSTV_PORT
    assert((uintptr_t)info->code % 4 == 0);
#endif
    return i == fail_at ? NULL : handle(i);
}

void SDLCALL SDL_ReleaseGPUShader(SDL_GPUDevice *gpu, SDL_GPUShader *shader)
{
    assert(gpu == device);
    if (shader) {
        assert(releases < 7 && shader == handle(releases));
        ++releases;
    }
}

bool SDLCALL SDL_GetBooleanProperty(SDL_PropertiesID props, const char *name, bool fallback)
{
    assert(props == 19 && !fallback);
    if (!strcmp(name, SDL_PROP_RENDERER_CREATE_GPU_SHADERS_SPIRV_BOOLEAN)) return (requests & 1) != 0;
    if (!strcmp(name, SDL_PROP_RENDERER_CREATE_GPU_SHADERS_DXIL_BOOLEAN)) return (requests & 2) != 0;
    assert(!strcmp(name, SDL_PROP_RENDERER_CREATE_GPU_SHADERS_MSL_BOOLEAN));
    return (requests & 4) != 0;
}

bool SDLCALL SDL_SetBooleanProperty(SDL_PropertiesID props, const char *name, bool value)
{
    unsigned int bit;
    assert(props == 19);
    if (!strcmp(name, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_SPIRV_BOOLEAN)) bit = 1;
    else if (!strcmp(name, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_DXIL_BOOLEAN)) bit = 2;
    else if (!strcmp(name, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_MSL_BOOLEAN)) bit = 4;
    else {
        assert(!strcmp(name, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_PRIVATE_BOOLEAN));
        bit = 8;
    }
    assert(!(written & bit));
    written |= bit;
    if (value) enabled |= bit;
    return true;
}

static void try_format(SDL_GPUShaderFormat format, bool supported)
{
    formats = format;
    for (fail_at = supported ? 0 : 7; fail_at <= 7; ++fail_at) {
        GPU_Shaders state = { 0 };
        state.frag_shaders[FRAG_SHADER_TEXTURE_CUSTOM] = handle(7);
        calls = releases = errors = 0;
        bool success = GPU_InitShaders(&state, device);
        assert(success == (supported && fail_at == 7));
        assert(errors == (!supported && format != 0));
        assert(calls == (supported ? (success ? 7 : fail_at + 1) : 0));
        assert(releases == (!success && supported ? fail_at : 0));
        if (success) {
            for (int i = 0; i < 3; ++i) {
                assert(GPU_GetVertexShader(&state, (GPU_VertexShaderID)i) == handle(i));
            }
            for (int i = 0; i < 4; ++i) {
                assert(GPU_GetFragmentShader(&state, (GPU_FragmentShaderID)i) == handle(i + 3));
            }
#ifdef RUSTV_PORT
            assert(!GPU_GetVertexShader(&state, VERT_SHADER_INVALID));
            assert(!GPU_GetFragmentShader(&state, NUM_FRAG_SHADERS));
#endif
        }
        GPU_ReleaseShaders(&state, device);
        GPU_ReleaseShaders(&state, device);
        assert(releases == (supported ? fail_at : 0));
        for (int i = 0; i < 3; ++i) assert(!state.vert_shaders[i]);
        for (int i = 0; i < 4; ++i) assert(!state.frag_shaders[i]);
        assert(state.frag_shaders[FRAG_SHADER_TEXTURE_CUSTOM] == handle(7));
    }
}

static void check_vulkan(void)
{
    const uint32_t *vertex = NULL;
    const uint32_t *pixels = NULL;
    const uint32_t *shared = NULL;
    size_t vs = 0, ps = 0;
    static const struct {
        const uint32_t *code;
        size_t bytes;
    } expected[] = {
        PROGRAM(VULKAN_PixelShader_Colors), PROGRAM(VULKAN_PixelShader_Textures),
        PROGRAM(VULKAN_PixelShader_Textures_YUV), PROGRAM(VULKAN_PixelShader_Advanced),
        PROGRAM(VULKAN_PixelShader_Advanced_YUV)
    };
    assert(SDL_arraysize(expected) == NUM_SHADERS);
    for (int i = 0; i < NUM_SHADERS; ++i) {
        VULKAN_GetVertexShader((VULKAN_Shader)i, &vertex, &vs);
        VULKAN_GetPixelShader((VULKAN_Shader)i, &pixels, &ps);
        assert(vertex && pixels && !((uintptr_t)vertex % 4) && !((uintptr_t)pixels % 4));
        assert(vs == sizeof(VULKAN_VertexShader) && ps == expected[i].bytes);
        assert(!memcmp(vertex, VULKAN_VertexShader, vs));
        assert(!memcmp(pixels, expected[i].code, ps));
        if (i == 0) shared = vertex;
        assert(shared == vertex);
    }
#ifdef RUSTV_PORT
    VULKAN_GetVertexShader((VULKAN_Shader)-1, &vertex, &vs);
    VULKAN_GetPixelShader(NUM_SHADERS, &pixels, &ps);
    assert(!vertex && !pixels && !ps && !vs);
#endif
    puts("Verified five Vulkan selections, lengths, alignment and a shared vertex stage");
}

int main(void)
{
    check_vulkan();
    unsigned int supported = 1;
#ifdef SDL_GPU_D3D12
    supported |= 2;
#endif
    for (requests = 0; requests < 8; ++requests) {
        written = enabled = 0;
        GPU_FillSupportedShaderFormats(19);
        assert(written == (requests ? requests : 15));
        assert(enabled == (written & supported));
    }
    try_format(SDL_GPU_SHADERFORMAT_INVALID, false);
    try_format(SDL_GPU_SHADERFORMAT_MSL, false);
    try_format(SDL_GPU_SHADERFORMAT_DXIL, (supported & 2) != 0);
    try_format(SDL_GPU_SHADERFORMAT_SPIRV, true);
    try_format(SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_DXIL, true);
    printf("Verified %s programs, 8 property masks, 7 failure points, teardown and custom slot\n",
           (supported & 2) ? "SPIR-V and DXIL" : "SPIR-V");
    return 0;
}
