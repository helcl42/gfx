#ifndef GFX_WEBGPU_SURFACE_H
#define GFX_WEBGPU_SURFACE_H

#include "../CoreTypes.h"

#include <optional>
#include <vector>

namespace gfx::backend::webgpu::core {

class Surface {
public:
    // Prevent copying
    Surface(const Surface&) = delete;
    Surface& operator=(const Surface&) = delete;

    Surface(WGPUInstance instance, const SurfaceCreateInfo& createInfo);
    ~Surface();

    WGPUSurface handle() const;

    const WGPUSurfaceCapabilities& getCapabilities(WGPUAdapter adapter) const;
    // The surface's formats plus sRGB views of its 8-bit ones, since a browser canvas has no sRGB formats
    std::vector<WGPUTextureFormat> getSupportedFormats(WGPUAdapter adapter) const;
    // The surface format a swapchain renders to: its own, or the one it is an sRGB view of; Undefined if neither
    WGPUTextureFormat getSurfaceFormat(WGPUAdapter adapter, WGPUTextureFormat swapchainFormat) const;

    SurfaceInfo getInfo() const;

private:
    WGPUSurface m_surface = nullptr;

    mutable std::optional<WGPUSurfaceCapabilities> m_capabilities{};
};

} // namespace gfx::backend::webgpu::core

#endif // GFX_WEBGPU_SURFACE_H