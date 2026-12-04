#ifndef GFX_BACKEND_REMOTE_COMPONENT_PRESENTATION_COMPONENT_H
#define GFX_BACKEND_REMOTE_COMPONENT_PRESENTATION_COMPONENT_H

#include "Facts.h"

#include <gfx/gfx.h>

namespace gfx::backend::remote::component {

class PresentationComponent {
public:
    // Instance functions
    GfxResult instanceCreateSurface(GfxInstance instance, const GfxSurfaceDescriptor* descriptor, GfxSurface* outSurface) const;

    // Surface functions
    GfxResult surfaceDestroy(GfxSurface surface) const;
    GfxResult surfaceGetInfo(GfxSurface surface, GfxAdapter adapter, GfxSurfaceInfo* outInfo) const;
    GfxResult surfaceEnumerateSupportedFormats(GfxSurface surface, GfxAdapter adapter, uint32_t* formatCount, GfxFormat* formats) const;
    GfxResult surfaceEnumerateSupportedPresentModes(GfxSurface surface, GfxAdapter adapter, uint32_t* presentModeCount, GfxPresentMode* presentModes) const;

    // Swapchain functions
    GfxResult deviceCreateSwapchain(GfxDevice device, const GfxSwapchainDescriptor* descriptor, GfxSwapchain* outSwapchain) const;
    GfxResult swapchainDestroy(GfxSwapchain swapchain) const;
    GfxResult swapchainGetInfo(GfxSwapchain swapchain, GfxSwapchainInfo* outInfo) const;
    GfxResult swapchainAcquireNextImage(GfxSwapchain swapchain, uint64_t timeoutNs, GfxSemaphore imageAvailableSemaphore, GfxFence fence, uint32_t* outImageIndex) const;
    GfxResult swapchainGetTextureView(GfxSwapchain swapchain, uint32_t imageIndex, GfxTextureView* outView) const;
    GfxResult swapchainGetCurrentTextureView(GfxSwapchain swapchain, GfxTextureView* outView) const;
    GfxResult swapchainPresent(GfxSwapchain swapchain, const GfxPresentDescriptor* presentDescriptor) const;

private:
    Facts m_facts;
};

} // namespace gfx::backend::remote::component

#endif // GFX_BACKEND_REMOTE_COMPONENT_PRESENTATION_COMPONENT_H
