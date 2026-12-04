#include "Swapchain.h"

#include "Surface.h"

#include "../resource/Texture.h"
#include "../resource/TextureView.h"
#include "../sync/Fence.h"
#include "../sync/Semaphore.h"
#include "../system/Adapter.h"
#include "../system/Device.h"
#include "../system/Queue.h"

#include <stdexcept>

namespace gfx::backend::vulkan::core {

namespace {
    VkSurfaceFormatKHR chooseSurfaceFormat(const std::vector<VkSurfaceFormatKHR>& formats, VkFormat requested)
    {
        for (const auto& availableFormat : formats) {
            if (availableFormat.format == requested) {
                return availableFormat;
            }
        }
        return formats[0];
    }

    VkPresentModeKHR choosePresentMode(const std::vector<VkPresentModeKHR>& presentModes, VkPresentModeKHR requested)
    {
        for (const auto& availableMode : presentModes) {
            if (availableMode == requested) {
                return availableMode;
            }
        }
        return VK_PRESENT_MODE_FIFO_KHR;
    }

    VkExtent2D chooseExtent(const VkSurfaceCapabilitiesKHR& capabilities, uint32_t requestedWidth, uint32_t requestedHeight)
    {
        return {
            std::max(capabilities.minImageExtent.width, std::min(requestedWidth, capabilities.maxImageExtent.width)),
            std::max(capabilities.minImageExtent.height, std::min(requestedHeight, capabilities.maxImageExtent.height))
        };
    }

    uint32_t chooseImageCount(const VkSurfaceCapabilitiesKHR& capabilities, uint32_t requested)
    {
        uint32_t imageCount = std::max(requested, capabilities.minImageCount);
        if (capabilities.maxImageCount > 0) { // 0 means no limit
            imageCount = std::min(imageCount, capabilities.maxImageCount);
        }
        return imageCount;
    }

    std::vector<VkImage> fetchSwapchainImages(VkDevice device, VkSwapchainKHR swapchain)
    {
        uint32_t imageCount = 0;
        vkGetSwapchainImagesKHR(device, swapchain, &imageCount, nullptr);
        std::vector<VkImage> images(imageCount);
        vkGetSwapchainImagesKHR(device, swapchain, &imageCount, images.data());
        return images;
    }

    VkCompositeAlphaFlagBitsKHR chooseCompositeAlpha(const VkSurfaceCapabilitiesKHR& capabilities)
    {
        const VkCompositeAlphaFlagBitsKHR preferredAlphaModes[] = {
            VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
            VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR,
            VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
            VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR,
        };
        for (const auto alphaMode : preferredAlphaModes) {
            if (capabilities.supportedCompositeAlpha & alphaMode) {
                return alphaMode;
            }
        }
        return preferredAlphaModes[0]; // Should never happen, but return opaque as a fallback
    }

    SwapchainInfo makeSwapchainInfo(const VkExtent2D& extent, const VkSurfaceFormatKHR& format, const VkImageUsageFlags usage, const VkPresentModeKHR presentMode, const uint32_t imageCount)
    {
        SwapchainInfo info{};
        info.width = extent.width;
        info.height = extent.height;
        info.format = format.format;
        info.usage = usage;
        info.presentMode = presentMode;
        info.imageCount = imageCount;
        return info;
    }
} // anonymous namespace

Swapchain::Swapchain(Device* device, Surface* surface, const SwapchainCreateInfo& createInfo)
    : m_device(device)
    , m_surface(surface)
{
    Adapter* adapter = m_device->getAdapter();

    // Check if queue family supports presentation
    if (!adapter->supportsPresentation(adapter->getGraphicsQueueFamily(), m_surface->handle())) {
        throw std::runtime_error("Selected queue family does not support presentation");
    }

    std::vector<VkSurfaceFormatKHR> formats = m_surface->getSupportedFormats(adapter);
    if (formats.empty()) {
        throw std::runtime_error("No surface formats available for swapchain");
    }
    std::vector<VkPresentModeKHR> presentModes = m_surface->getSupportedPresentModes(adapter);
    if (presentModes.empty()) {
        throw std::runtime_error("No present modes available for swapchain");
    }

    VkSurfaceCapabilitiesKHR capabilities = m_surface->getCapabilities(adapter);
    if ((createInfo.usage & ~capabilities.supportedUsageFlags) != 0) {
        throw std::runtime_error("Requested swapchain usage is not supported by the surface");
    }
    VkSurfaceFormatKHR selectedFormat = chooseSurfaceFormat(formats, createInfo.format);
    VkExtent2D extent = chooseExtent(capabilities, createInfo.width, createInfo.height);
    VkPresentModeKHR presentMode = choosePresentMode(presentModes, createInfo.presentMode);

    VkSwapchainCreateInfoKHR vkCreateInfo{};
    vkCreateInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    vkCreateInfo.surface = m_surface->handle();
    vkCreateInfo.minImageCount = chooseImageCount(capabilities, createInfo.imageCount);
    vkCreateInfo.imageFormat = selectedFormat.format;
    vkCreateInfo.imageColorSpace = selectedFormat.colorSpace;
    vkCreateInfo.imageExtent = extent;
    vkCreateInfo.imageArrayLayers = 1;
    vkCreateInfo.imageUsage = createInfo.usage;
    vkCreateInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    vkCreateInfo.preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    vkCreateInfo.compositeAlpha = chooseCompositeAlpha(capabilities);
    vkCreateInfo.presentMode = presentMode;
    vkCreateInfo.clipped = VK_TRUE;

    // Resolve the present queue before creating the swapchain so a failure here
    // cannot leak the swapchain handle (a throwing constructor skips the destructor)
    m_presentQueue = m_device->findPresentQueue(m_surface->handle());
    if (!m_presentQueue) {
        throw std::runtime_error("No queue created on this device supports presentation to the surface");
    }

    VkResult result = vkCreateSwapchainKHR(m_device->handle(), &vkCreateInfo, nullptr, &m_swapchain);
    if (result != VK_SUCCESS) {
        throw std::runtime_error("Failed to create swapchain");
    }

    m_images = fetchSwapchainImages(m_device->handle(), m_swapchain);
    m_info = makeSwapchainInfo(extent, selectedFormat, createInfo.usage, presentMode, static_cast<uint32_t>(m_images.size()));

    // Don't pre-acquire an image - let explicit acquire handle it
    m_currentImageIndex = 0;

    createImageWrappers();
}

// Wraps each fetched swapchain image in a non-owning Texture + TextureView
void Swapchain::createImageWrappers()
{
    m_textures.reserve(m_images.size());
    m_textureViews.reserve(m_images.size());
    for (size_t i = 0; i < m_images.size(); ++i) {
        TextureCreateInfo textureCreateInfo{};
        textureCreateInfo.format = m_info.format;
        textureCreateInfo.size = { m_info.width, m_info.height, 1 };
        textureCreateInfo.usage = m_info.usage;
        textureCreateInfo.sampleCount = VK_SAMPLE_COUNT_1_BIT;
        textureCreateInfo.mipLevelCount = 1;
        textureCreateInfo.imageType = VK_IMAGE_TYPE_2D;
        textureCreateInfo.arrayLayers = 1;
        textureCreateInfo.flags = 0;
        m_textures.push_back(std::make_unique<Texture>(m_device, m_images[i], textureCreateInfo));

        TextureViewCreateInfo viewCreateInfo{};
        viewCreateInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewCreateInfo.format = VK_FORMAT_UNDEFINED; // Use texture's format
        viewCreateInfo.baseMipLevel = 0;
        viewCreateInfo.mipLevelCount = 1;
        viewCreateInfo.baseArrayLayer = 0;
        viewCreateInfo.arrayLayerCount = 1;
        m_textureViews.push_back(std::make_unique<TextureView>(m_textures[i].get(), viewCreateInfo));
    }
}

void Swapchain::destroyImageWrappers()
{
    m_textureViews.clear();
    m_textures.clear();
}

Swapchain::~Swapchain()
{
    destroyImageWrappers();

    if (m_swapchain != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(m_device->handle(), m_swapchain, nullptr);
    }
}

uint32_t Swapchain::getImageCount() const
{
    return m_info.imageCount;
}

Texture* Swapchain::getTexture(uint32_t index) const
{
    return m_textures[index].get();
}

Texture* Swapchain::getCurrentTexture() const
{
    return m_textures[m_currentImageIndex].get();
}

TextureView* Swapchain::getTextureView(uint32_t index) const
{
    return m_textureViews[index].get();
}

TextureView* Swapchain::getCurrentTextureView() const
{
    return m_textureViews[m_currentImageIndex].get();
}

VkFormat Swapchain::getFormat() const
{
    return m_info.format;
}

uint32_t Swapchain::getWidth() const
{
    return m_info.width;
}

uint32_t Swapchain::getHeight() const
{
    return m_info.height;
}

uint32_t Swapchain::getCurrentImageIndex() const
{
    return m_currentImageIndex;
}

VkPresentModeKHR Swapchain::getPresentMode() const
{
    return m_info.presentMode;
}

const SwapchainInfo& Swapchain::getInfo() const
{
    return m_info;
}

VkResult Swapchain::acquireNextImage(uint64_t timeoutNs, Semaphore* semaphore, Fence* fence, uint32_t* outImageIndex)
{
    VkSemaphore semaphoreHandle = VK_NULL_HANDLE;
    if (semaphore) {
        semaphoreHandle = semaphore->handle();
    }
    VkFence fenceHandle = VK_NULL_HANDLE;
    if (fence) {
        fenceHandle = fence->handle();
    }
    VkResult result = vkAcquireNextImageKHR(m_device->handle(), m_swapchain, timeoutNs, semaphoreHandle, fenceHandle, outImageIndex);
    const bool acquired = result == VK_SUCCESS || result == VK_SUBOPTIMAL_KHR;
    // On a lost device too, so a wait on the fence reports the loss rather than hanging
    if (fence && (acquired || result == VK_ERROR_DEVICE_LOST)) {
        fence->markSubmitted();
    }
    if (acquired) {
        m_currentImageIndex = *outImageIndex;
    }
    return result;
}

VkResult Swapchain::present(const std::vector<VkSemaphore>& waitSemaphores)
{
    VkPresentInfoKHR presentInfo{};
    presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    presentInfo.waitSemaphoreCount = static_cast<uint32_t>(waitSemaphores.size());
    presentInfo.pWaitSemaphores = waitSemaphores.empty() ? nullptr : waitSemaphores.data();
    presentInfo.swapchainCount = 1;
    presentInfo.pSwapchains = &m_swapchain;
    presentInfo.pImageIndices = &m_currentImageIndex;

    return m_presentQueue->present(presentInfo);
}

} // namespace gfx::backend::vulkan::core