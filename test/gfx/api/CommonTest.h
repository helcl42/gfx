#ifndef GFX_TEST_COMMON_H
#define GFX_TEST_COMMON_H

#include <gfx/gfx.h>

#include <gtest/gtest.h>

#include <vector>

inline std::vector<GfxBackend> getActiveBackends()
{
    return {
#if defined(GFX_ENABLE_VULKAN)
        GFX_BACKEND_VULKAN,
#endif
#if defined(GFX_ENABLE_WEBGPU)
        GFX_BACKEND_WEBGPU,
#endif
#if defined(GFX_ENABLE_REMOTE)
        GFX_BACKEND_REMOTE,
#endif
    };
}

inline const char* convertTestParamToString(const testing::TestParamInfo<GfxBackend>& info)
{
    switch (info.param) {
    case GFX_BACKEND_VULKAN:
        return "Vulkan";
    case GFX_BACKEND_WEBGPU:
        return "WebGPU";
    case GFX_BACKEND_REMOTE:
        return "Remote";
    default:
        return "Unknown";
    }
}

// The backend that runs the calls; the remote backend's server runs one of the others
inline GfxBackend runningBackend(GfxAdapter adapter)
{
    GfxAdapterInfo info{};
    gfxAdapterGetInfo(adapter, &info);
    return info.backend;
}

#define SKIP_NATIVE_HANDLES_ON_REMOTE()                                    \
    do {                                                                   \
        if (GetParam() == GFX_BACKEND_REMOTE) {                            \
            GTEST_SKIP() << "Native handles live in the server's process"; \
        }                                                                  \
    } while (0)

// Vulkan guarantees one of the two combined formats; Apple GPUs only have DEPTH32_FLOAT_STENCIL8
inline GfxFormat supportedDepthStencilFormat(GfxDevice device)
{
    bool supported = false;
    gfxDeviceSupportsFormat(device, GFX_FORMAT_DEPTH24_PLUS_STENCIL8, &supported);
    return supported ? GFX_FORMAT_DEPTH24_PLUS_STENCIL8 : GFX_FORMAT_DEPTH32_FLOAT_STENCIL8;
}

#endif // !GFX_TEST_COMMON_H
