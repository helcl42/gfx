#include "Swapchain.h"

#include "Surface.h"

#include "common/Logger.h"

#include "../resource/TextureView.h"
#include "../system/Adapter.h"
#include "../system/Device.h"

#include <stdexcept>

namespace gfx::backend::webgpu::core {

Swapchain::Swapchain(Device* device, Surface* surface, const SwapchainCreateInfo& createInfo)
    : m_device(device)
    , m_surface(surface)
    , m_info(createSwapchainInfo(createInfo))
{
    // Choose format
    const WGPUAdapter adapter = m_device->getAdapter()->handle();
    WGPUTextureFormat surfaceFormat = m_surface->getSurfaceFormat(adapter, m_info.format);

    // Get surface capabilities
    const WGPUSurfaceCapabilities& capabilities = m_surface->getCapabilities(adapter);

    // If requested format not found, fall back to first available format
    if (surfaceFormat == WGPUTextureFormat_Undefined && capabilities.formatCount > 0) {
        surfaceFormat = capabilities.formats[0];
        gfx::common::Logger::instance().logWarning("[WebGPU Swapchain] Requested format {} not supported, using format {}", static_cast<int>(m_info.format), static_cast<int>(surfaceFormat));
        m_info.format = surfaceFormat;
    }

    if (surfaceFormat == WGPUTextureFormat_Undefined) {
        throw std::runtime_error("No supported surface formats available for swapchain");
    }

    // Choose present mode
    WGPUPresentMode selectedPresentMode = WGPUPresentMode_Undefined;
    for (size_t i = 0; i < capabilities.presentModeCount; ++i) {
        if (capabilities.presentModes[i] == m_info.presentMode) {
            selectedPresentMode = capabilities.presentModes[i];
            break;
        }
    }

    // If requested present mode not found, fall back to first available mode
    if (selectedPresentMode == WGPUPresentMode_Undefined && capabilities.presentModeCount > 0) {
        selectedPresentMode = capabilities.presentModes[0];
        gfx::common::Logger::instance().logWarning("[WebGPU Swapchain] Requested present mode {} not supported, using mode {}", static_cast<int>(m_info.presentMode), static_cast<int>(selectedPresentMode));
    }

    if (selectedPresentMode == WGPUPresentMode_Undefined) {
        throw std::runtime_error("No supported present modes available for swapchain");
    }

    m_info.presentMode = selectedPresentMode;

    // Create stable TextureView wrapper ONCE (never deleted until swapchain destroyed)
    // This allows multiple framebuffers to reference the same TextureView*
    m_currentView = std::make_unique<TextureView>(this);

    // Configure surface for direct rendering
    WGPUSurfaceConfiguration config = WGPU_SURFACE_CONFIGURATION_INIT;
    config.device = m_device->handle();
    config.format = surfaceFormat;
    // The swapchain renders through sRGB views of the surface format
    if (m_info.format != surfaceFormat) {
        config.viewFormatCount = 1;
        config.viewFormats = &m_info.format;
    }
    config.usage = createInfo.usage;
    config.width = m_info.width;
    config.height = m_info.height;
    config.presentMode = m_info.presentMode;
    config.alphaMode = WGPUCompositeAlphaMode_Auto;

    wgpuSurfaceConfigure(m_surface->handle(), &config);
}

Swapchain::~Swapchain()
{
    // m_currentView automatically cleaned up by unique_ptr
    if (m_currentRawView) {
        wgpuTextureViewRelease(m_currentRawView);
    }
    if (m_currentTexture) {
        wgpuTextureRelease(m_currentTexture);
    }
}

// Accessors
uint32_t Swapchain::getWidth() const
{
    return m_info.width;
}

uint32_t Swapchain::getHeight() const
{
    return m_info.height;
}

WGPUTextureFormat Swapchain::getFormat() const
{
    return m_info.format;
}

WGPUPresentMode Swapchain::getPresentMode() const
{
    return m_info.presentMode;
}

uint32_t Swapchain::getImageCount() const
{
    return m_info.imageCount;
}

const SwapchainInfo& Swapchain::getInfo() const
{
    return m_info;
}

// Swapchain operations (call in order: acquireNextImage -> getCurrentTextureView -> present)
WGPUSurfaceGetCurrentTextureStatus Swapchain::acquireNextImage()
{
    // Clean up previous frame's raw view handle only
    // Keep m_currentView wrapper stable for framebuffer references
    if (m_currentRawView) {
        wgpuTextureViewRelease(m_currentRawView);
        m_currentRawView = nullptr;
    }

    WGPUSurfaceTexture surfaceTexture = WGPU_SURFACE_TEXTURE_INIT;
    wgpuSurfaceGetCurrentTexture(m_surface->handle(), &surfaceTexture);

    if (surfaceTexture.status == WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal || surfaceTexture.status == WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal) {
        if (m_currentTexture) {
            wgpuTextureRelease(m_currentTexture);
        }
        m_currentTexture = surfaceTexture.texture;

        // Create the view from the new texture, in the swapchain's format
        WGPUTextureViewDescriptor viewDescriptor = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;
        viewDescriptor.format = m_info.format;
        m_currentRawView = wgpuTextureCreateView(m_currentTexture, &viewDescriptor);
        if (!m_currentRawView) {
            gfx::common::Logger::instance().logError("[WebGPU] Failed to create texture view");
        }
    } else if (surfaceTexture.texture) {
        wgpuTextureRelease(surfaceTexture.texture);
    }

    return surfaceTexture.status;
}

TextureView* Swapchain::getCurrentTextureView()
{
    // Just return the stable wrapper (created in constructor)
    // It will dynamically resolve to the current texture when handle() is called
    // No need to check m_currentTexture here - that's checked in handle()
    return m_currentView.get();
}

WGPUTextureView Swapchain::getCurrentNativeTextureView() const
{
    return m_currentRawView;
}

void Swapchain::present()
{
#ifndef GFX_HAS_EMSCRIPTEN
    wgpuSurfacePresent(m_surface->handle());
#endif
    if (m_currentTexture) {
        wgpuTextureRelease(m_currentTexture);
        m_currentTexture = nullptr;
    }
}

SwapchainInfo Swapchain::createSwapchainInfo(const SwapchainCreateInfo& createInfo)
{
    SwapchainInfo info{};
    info.width = createInfo.width;
    info.height = createInfo.height;
    info.format = createInfo.format;
    info.imageCount = createInfo.imageCount;
    info.presentMode = createInfo.presentMode;
    return info;
}

} // namespace gfx::backend::webgpu::core