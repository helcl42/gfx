#include "PresentationComponent.h"

#include "common/Logger.h"
#include "validator/Validations.h"

#include "../common/Common.h"
#include "../converter/Conversions.h"

#include "../core/presentation/Surface.h"
#include "../core/presentation/Swapchain.h"
#include "../core/resource/TextureView.h"
#include "../core/sync/Fence.h"
#include "../core/sync/Semaphore.h"
#include "../core/system/Adapter.h"
#include "../core/system/Device.h"
#include "../core/system/Instance.h"

#include <stdexcept>

namespace gfx::backend::webgpu::component {

// Surface functions
GfxResult PresentationComponent::instanceCreateSurface(GfxInstance instance, const GfxSurfaceDescriptor* descriptor, GfxSurface* outSurface) const
{
#ifdef GFX_HEADLESS_BUILD
    (void)instance;
    (void)descriptor;
    (void)outSurface;
    gfx::common::Logger::instance().logError("Surface creation is not available in headless builds");
    return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
#else
    GfxResult validationResult = gfx::validator::validateInstanceCreateSurface(m_facts, instance, descriptor, outSurface);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    try {
        auto* inst = converter::toNative<core::Instance>(instance);
        auto createInfo = converter::gfxDescriptorToWebGPUSurfaceCreateInfo(descriptor);

        // Get the first available adapter to query capabilities
        const auto& adapters = inst->getAdapters();
        if (adapters.empty()) {
            gfx::common::Logger::instance().logError("No adapters available for surface creation");
            return GFX_RESULT_ERROR_NOT_FOUND;
        }

        auto* surface = new core::Surface(inst->handle(), createInfo);
        *outSurface = converter::toGfx<GfxSurface>(surface);
        return GFX_RESULT_SUCCESS;
    } catch (const std::exception& e) {
        gfx::common::Logger::instance().logError("Failed to create surface: {}", e.what());
        return GFX_RESULT_ERROR_UNKNOWN;
    }
#endif
}

GfxResult PresentationComponent::surfaceDestroy(GfxSurface surface) const
{
    GfxResult validationResult = gfx::validator::validateSurfaceDestroy(surface);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    delete converter::toNative<core::Surface>(surface);
    return GFX_RESULT_SUCCESS;
}

GfxResult PresentationComponent::surfaceGetInfo(GfxSurface surface, GfxAdapter adapter, GfxSurfaceInfo* outInfo) const
{
    GfxResult validationResult = gfx::validator::validateSurfaceGetInfo(surface, outInfo);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    // Note: WebGPU Surface capabilities are currently cached at creation time
    // TODO: Query capabilities for the specific adapter if different from cached adapter
    (void)adapter; // Unused for now
    auto* surf = converter::toNative<core::Surface>(surface);
    *outInfo = converter::wgpuSurfaceInfoToGfxSurfaceInfo(surf->getInfo());
    return GFX_RESULT_SUCCESS;
}

GfxResult PresentationComponent::surfaceEnumerateSupportedFormats(GfxSurface surface, GfxAdapter adapter, uint32_t* formatCount, GfxFormat* formats) const
{
    GfxResult validationResult = gfx::validator::validateSurfaceEnumerateSupportedFormats(surface, formatCount);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    // Query capabilities for the specific adapter
    auto* surf = converter::toNative<core::Surface>(surface);
    auto* adapterPtr = converter::toNative<core::Adapter>(adapter);
    const std::vector<WGPUTextureFormat> supported = surf->getSupportedFormats(adapterPtr->handle());

    uint32_t count = static_cast<uint32_t>(supported.size());

    if (count == 0) {
        *formatCount = 0;
        return GFX_RESULT_SUCCESS;
    }

    // Convert to GfxFormat
    if (formats) {
        uint32_t copyCount = std::min(count, *formatCount);
        for (uint32_t i = 0; i < copyCount; ++i) {
            formats[i] = converter::wgpuFormatToGfxFormat(supported[i]);
        }
    }

    *formatCount = count;
    return GFX_RESULT_SUCCESS;
}

GfxResult PresentationComponent::surfaceEnumerateSupportedPresentModes(GfxSurface surface, GfxAdapter adapter, uint32_t* presentModeCount, GfxPresentMode* presentModes) const
{
    GfxResult validationResult = gfx::validator::validateSurfaceEnumerateSupportedPresentModes(surface, presentModeCount);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    // Query capabilities for the specific adapter
    auto* surf = converter::toNative<core::Surface>(surface);
    auto* adapterPtr = converter::toNative<core::Adapter>(adapter);
    const WGPUSurfaceCapabilities& capabilities = surf->getCapabilities(adapterPtr->handle());

    uint32_t count = static_cast<uint32_t>(capabilities.presentModeCount);

    if (count == 0) {
        *presentModeCount = 0;
        return GFX_RESULT_SUCCESS;
    }

    // Convert to GfxPresentMode
    if (presentModes) {
        uint32_t copyCount = std::min(count, *presentModeCount);
        for (uint32_t i = 0; i < copyCount; ++i) {
            presentModes[i] = converter::wgpuPresentModeToGfxPresentMode(capabilities.presentModes[i]);
        }
    }

    *presentModeCount = count;
    return GFX_RESULT_SUCCESS;
}

// Swapchain functions
GfxResult PresentationComponent::deviceCreateSwapchain(GfxDevice device, const GfxSwapchainDescriptor* descriptor, GfxSwapchain* outSwapchain) const
{
    GfxResult validationResult = gfx::validator::validateDeviceCreateSwapchain(m_facts, device, descriptor, outSwapchain);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    try {
        auto* devicePtr = converter::toNative<core::Device>(device);
        auto* surfacePtr = converter::toNative<core::Surface>(descriptor->surface);
        auto createInfo = converter::gfxDescriptorToWebGPUSwapchainCreateInfo(descriptor);
        auto* swapchain = new core::Swapchain(devicePtr, surfacePtr, createInfo);
        *outSwapchain = converter::toGfx<GfxSwapchain>(swapchain);
        return GFX_RESULT_SUCCESS;
    } catch (const std::exception& e) {
        gfx::common::Logger::instance().logError("Failed to create swapchain: {}", e.what());
        return GFX_RESULT_ERROR_UNKNOWN;
    }
}

GfxResult PresentationComponent::swapchainDestroy(GfxSwapchain swapchain) const
{
    GfxResult validationResult = gfx::validator::validateSwapchainDestroy(swapchain);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    delete converter::toNative<core::Swapchain>(swapchain);
    return GFX_RESULT_SUCCESS;
}

GfxResult PresentationComponent::swapchainGetInfo(GfxSwapchain swapchain, GfxSwapchainInfo* outInfo) const
{
    GfxResult validationResult = gfx::validator::validateSwapchainGetInfo(swapchain, outInfo);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    auto* swapchainPtr = converter::toNative<core::Swapchain>(swapchain);
    *outInfo = converter::wgpuSwapchainInfoToGfxSwapchainInfo(swapchainPtr->getInfo());
    return GFX_RESULT_SUCCESS;
}

GfxResult PresentationComponent::swapchainAcquireNextImage(GfxSwapchain swapchain, uint64_t timeoutNs, GfxSemaphore imageAvailableSemaphore, GfxFence fence, uint32_t* outImageIndex) const
{
    GfxResult validationResult = gfx::validator::validateSwapchainAcquireNextImage(swapchain, outImageIndex);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    // WebGPU doesn't have explicit acquire semantics with semaphores
    // The surface texture is acquired implicitly when we call wgpuSurfaceGetCurrentTexture
    // For now, we just return image index 0 (WebGPU doesn't expose multiple image indices)
    // The semaphore and fence are noted but WebGPU doesn't support explicit synchronization primitives

    (void)timeoutNs;
    (void)imageAvailableSemaphore; // WebGPU doesn't support explicit semaphore signaling

    auto* swapchainPtr = converter::toNative<core::Swapchain>(swapchain);

    WGPUSurfaceGetCurrentTextureStatus status = swapchainPtr->acquireNextImage();

    GfxResult result = GFX_RESULT_SUCCESS;
    switch (status) {
    case WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal:
    case WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal:
        *outImageIndex = 0; // WebGPU only exposes current image
        result = GFX_RESULT_SUCCESS;
        break;
    case WGPUSurfaceGetCurrentTextureStatus_Timeout:
        result = GFX_RESULT_TIMEOUT;
        break;
    case WGPUSurfaceGetCurrentTextureStatus_Outdated:
        result = GFX_RESULT_ERROR_OUT_OF_DATE;
        break;
    case WGPUSurfaceGetCurrentTextureStatus_Lost:
        result = GFX_RESULT_ERROR_SURFACE_LOST;
        break;
    default:
        result = GFX_RESULT_ERROR_UNKNOWN;
        break;
    }

    // Signal fence if provided (even though WebGPU doesn't truly have fences)
    if (fence && result == GFX_RESULT_SUCCESS) {
        auto* fencePtr = converter::toNative<core::Fence>(fence);
        fencePtr->signal();
    }

    return result;
}

GfxResult PresentationComponent::swapchainGetTextureView(GfxSwapchain swapchain, uint32_t imageIndex, GfxTextureView* outView) const
{
    GfxResult validationResult = gfx::validator::validateSwapchainGetTextureView(swapchain, outView);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    // WebGPU doesn't expose multiple swapchain images by index
    // Always return the current texture view regardless of index
    (void)imageIndex;

    return swapchainGetCurrentTextureView(swapchain, outView);
}

GfxResult PresentationComponent::swapchainGetCurrentTextureView(GfxSwapchain swapchain, GfxTextureView* outView) const
{
    GfxResult validationResult = gfx::validator::validateSwapchainGetCurrentTextureView(swapchain, outView);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    auto* swapchainPtr = converter::toNative<core::Swapchain>(swapchain);
    *outView = converter::toGfx<GfxTextureView>(swapchainPtr->getCurrentTextureView());
    return GFX_RESULT_SUCCESS;
}

GfxResult PresentationComponent::swapchainPresent(GfxSwapchain swapchain, const GfxPresentDescriptor* presentDescriptor) const
{
    GfxResult validationResult = gfx::validator::validateSwapchainPresent(swapchain, presentDescriptor);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    // WebGPU doesn't support explicit wait semaphores for present
    // The queue submission already ensures ordering, so we just present
    // However, we signal the semaphores for API consistency
    if (presentDescriptor && presentDescriptor->waitSemaphoreCount > 0) {
        for (uint32_t i = 0; i < presentDescriptor->waitSemaphoreCount; ++i) {
            if (presentDescriptor->waitSemaphores[i]) {
                auto* sem = converter::toNative<core::Semaphore>(presentDescriptor->waitSemaphores[i]);
                sem->signal();
            }
        }
    }

    auto* swapchainPtr = converter::toNative<core::Swapchain>(swapchain);
    swapchainPtr->present();
    return GFX_RESULT_SUCCESS;
}

} // namespace gfx::backend::webgpu::component
