#include "LocalBackend.h"

#include "common/Logger.h"

#include <cstdlib>
#include <string_view>

namespace gfx::backend::remote::client {

GfxBackend localBackend(const char* variable)
{
#ifdef GFX_ENABLE_VULKAN
    constexpr GfxBackend BUILT = GFX_BACKEND_VULKAN;
#else
    constexpr GfxBackend BUILT = GFX_BACKEND_WEBGPU;
#endif
    const char* value = std::getenv(variable);
    if (!value) {
        return BUILT;
    }
    const std::string_view name = value;
    if (name == "vulkan") {
        return GFX_BACKEND_VULKAN;
    }
    if (name == "webgpu") {
        return GFX_BACKEND_WEBGPU;
    }
    common::Logger::instance().logWarning("remote: {}={} is neither vulkan nor webgpu, so it is ignored", variable, name);
    return BUILT;
}

} // namespace gfx::backend::remote::client
