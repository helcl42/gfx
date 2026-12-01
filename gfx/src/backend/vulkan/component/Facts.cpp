#include "Facts.h"

#include "util/Utils.h"

#include "../converter/Conversions.h"
#include "../core/command/CommandEncoder.h"
#include "../core/command/RenderPassEncoder.h"
#include "../core/query/QuerySet.h"
#include "../core/resource/BindGroupLayout.h"
#include "../core/resource/Buffer.h"
#include "../core/resource/Texture.h"
#include "../core/system/Adapter.h"
#include "../core/system/Device.h"
#include "../core/system/Instance.h"
#include "../core/system/Queue.h"

namespace gfx::backend::vulkan::component {

std::vector<const char*> Facts::supportedInstanceExtensions() const
{
    return core::Instance::enumerateSupportedExtensions();
}

bool Facts::isInstanceExtensionEnabled(GfxInstance instance, const char* extension) const
{
    return converter::toNative<core::Instance>(instance)->isExtensionEnabled(extension);
}

std::vector<const char*> Facts::supportedDeviceExtensions(GfxAdapter adapter) const
{
    return converter::toNative<core::Adapter>(adapter)->enumerateSupportedExtensions();
}

std::vector<GfxQueueFamilyProperties> Facts::queueFamilies(GfxAdapter adapter) const
{
    std::vector<GfxQueueFamilyProperties> families;
    for (const VkQueueFamilyProperties& properties : converter::toNative<core::Adapter>(adapter)->getQueueFamilyProperties()) {
        families.push_back(converter::vkQueueFamilyPropertiesToGfx(properties));
    }
    return families;
}

GfxBackend Facts::runningBackend(GfxDevice) const
{
    return GFX_BACKEND_VULKAN;
}

GfxBackend Facts::runningBackend(GfxTexture) const
{
    return GFX_BACKEND_VULKAN;
}

bool Facts::isDeviceExtensionEnabled(GfxDevice device, const char* extension) const
{
    return converter::toNative<core::Device>(device)->isExtensionEnabled(extension);
}

bool Facts::isFormatSupported(GfxDevice device, GfxFormat format) const
{
    auto* dev = converter::toNative<core::Device>(device);
    const VkPhysicalDeviceFeatures& features = dev->getEnabledFeatures();
    switch (gfx::util::getFormatCompressionFamily(format)) {
    case gfx::util::FormatCompressionFamily::BC:
        if (!features.textureCompressionBC) {
            return false;
        }
        break;
    case gfx::util::FormatCompressionFamily::ETC2:
        if (!features.textureCompressionETC2) {
            return false;
        }
        break;
    case gfx::util::FormatCompressionFamily::ASTC:
        if (!features.textureCompressionASTC_LDR) {
            return false;
        }
        break;
    case gfx::util::FormatCompressionFamily::None:
        break;
    }
    return dev->getAdapter()->supportsFormat(converter::gfxFormatToVkFormat(format));
}

bool Facts::isQueueOfDevice(GfxQueue queue, GfxDevice device) const
{
    return converter::toNative<core::Queue>(queue)->device() == converter::toNative<core::Device>(device)->handle();
}

uint32_t Facts::queueFamily(GfxQueue queue) const
{
    return converter::toNative<core::Queue>(queue)->family();
}

GfxBufferInfo Facts::bufferInfo(GfxBuffer buffer) const
{
    return converter::vkBufferToGfxBufferInfo(converter::toNative<core::Buffer>(buffer)->getInfo());
}

bool Facts::isBufferMapped(GfxBuffer buffer) const
{
    return converter::toNative<core::Buffer>(buffer)->isMapped();
}

GfxTextureInfo Facts::textureInfo(GfxTexture texture) const
{
    return converter::vkTextureInfoToGfxTextureInfo(converter::toNative<core::Texture>(texture)->getInfo());
}

std::vector<gfx::validator::LayoutBinding> Facts::layoutBindings(GfxBindGroupLayout layout) const
{
    std::vector<gfx::validator::LayoutBinding> bindings;
    for (const core::BindGroupLayoutEntry& entry : converter::toNative<core::BindGroupLayout>(layout)->getEntries()) {
        bindings.push_back({ entry.binding, entry.descriptorCount });
    }
    return bindings;
}

bool Facts::isRenderBundleEncoder(GfxCommandEncoder encoder) const
{
    return converter::toNative<core::CommandEncoder>(encoder)->isBundleEncoder();
}

uint32_t Facts::commandEncoderQueueFamily(GfxCommandEncoder encoder) const
{
    return converter::toNative<core::CommandEncoder>(encoder)->queueFamily();
}

bool Facts::isPassOcclusionQuerySet(GfxRenderPassEncoder encoder, GfxQuerySet querySet) const
{
    return converter::toNative<core::RenderPassEncoder>(encoder)->isOcclusionQueryPoolCompatible(converter::toNative<core::QuerySet>(querySet)->handle());
}

} // namespace gfx::backend::vulkan::component
