#ifndef GFX_CPP_TEST_COMMON_H
#define GFX_CPP_TEST_COMMON_H

#include <gfx_cpp/gfx.hpp>

#include <gtest/gtest.h>

#include <vector>

inline std::vector<gfx::Backend> getActiveBackends()
{
    return {
#if defined(GFX_ENABLE_VULKAN)
        gfx::Backend::Vulkan,
#endif
#if defined(GFX_ENABLE_WEBGPU)
        gfx::Backend::WebGPU,
#endif
#if defined(GFX_ENABLE_REMOTE)
        gfx::Backend::Remote,
#endif
    };
}

inline const char* backendName(gfx::Backend backend)
{
    switch (backend) {
    case gfx::Backend::Vulkan:
        return "Vulkan";
    case gfx::Backend::WebGPU:
        return "WebGPU";
    case gfx::Backend::Remote:
        return "Remote";
    default:
        return "Unknown";
    }
}

inline const char* convertTestParamToString(const testing::TestParamInfo<gfx::Backend>& info)
{
    return backendName(info.param);
}

// The backend that runs the calls; the remote backend's server runs one of the others
inline gfx::Backend runningBackend(const gfx::Adapter& adapter)
{
    return adapter.getInfo().backend;
}

#define SKIP_NATIVE_HANDLES_ON_REMOTE()                                    \
    do {                                                                   \
        if (GetParam() == gfx::Backend::Remote) {                          \
            GTEST_SKIP() << "Native handles live in the server's process"; \
        }                                                                  \
    } while (0)

// Vulkan guarantees one of the two combined formats; Apple GPUs only have Depth32FloatStencil8
inline gfx::Format supportedDepthStencilFormat(const gfx::Device& device)
{
    return device.supportsFormat(gfx::Format::Depth24PlusStencil8) ? gfx::Format::Depth24PlusStencil8 : gfx::Format::Depth32FloatStencil8;
}

#endif // !GFX_CPP_COMMON_TEST_H
