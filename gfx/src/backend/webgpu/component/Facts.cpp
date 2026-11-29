#include "Facts.h"

#include "backend/webgpu/converter/Conversions.h"
#include "backend/webgpu/core/command/CommandEncoder.h"
#include "backend/webgpu/core/command/RenderPassEncoder.h"
#include "backend/webgpu/core/query/QuerySet.h"
#include "backend/webgpu/core/resource/BindGroupLayout.h"
#include "backend/webgpu/core/resource/Buffer.h"
#include "backend/webgpu/core/resource/Texture.h"
#include "backend/webgpu/core/system/Adapter.h"
#include "backend/webgpu/core/system/Device.h"
#include "backend/webgpu/core/system/Instance.h"
#include "backend/webgpu/core/system/Queue.h"
#include "util/Utils.h"

namespace gfx::backend::webgpu::component {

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
    for (const core::QueueFamilyProperties& properties : converter::toNative<core::Adapter>(adapter)->getQueueFamilyProperties()) {
        families.push_back(converter::wgpuQueueFamilyPropertiesToGfx(properties));
    }
    return families;
}

GfxBackend Facts::runningBackend(GfxDevice) const
{
    return GFX_BACKEND_WEBGPU;
}

GfxBackend Facts::runningBackend(GfxTexture) const
{
    return GFX_BACKEND_WEBGPU;
}

bool Facts::isDeviceExtensionEnabled(GfxDevice device, const char* extension) const
{
    return converter::toNative<core::Device>(device)->isExtensionEnabled(extension);
}

bool Facts::isFormatSupported(GfxDevice device, GfxFormat format) const
{
    WGPUDevice devHandle = converter::toNative<core::Device>(device)->handle();
    switch (gfx::util::getFormatCompressionFamily(format)) {
    case gfx::util::FormatCompressionFamily::BC:
        if (!wgpuDeviceHasFeature(devHandle, WGPUFeatureName_TextureCompressionBC)) {
            return false;
        }
        break;
    case gfx::util::FormatCompressionFamily::ETC2:
        if (!wgpuDeviceHasFeature(devHandle, WGPUFeatureName_TextureCompressionETC2)) {
            return false;
        }
        break;
    case gfx::util::FormatCompressionFamily::ASTC:
        if (!wgpuDeviceHasFeature(devHandle, WGPUFeatureName_TextureCompressionASTC)) {
            return false;
        }
        break;
    case gfx::util::FormatCompressionFamily::None:
        break;
    }
    if (format == GFX_FORMAT_DEPTH32_FLOAT_STENCIL8 && !wgpuDeviceHasFeature(devHandle, WGPUFeatureName_Depth32FloatStencil8)) {
        return false;
    }
    return converter::gfxFormatToWGPUFormat(format) != WGPUTextureFormat_Undefined;
}

bool Facts::isQueueOfDevice(GfxQueue queue, GfxDevice device) const
{
    return converter::toNative<core::Queue>(queue)->getDevice() == converter::toNative<core::Device>(device);
}

uint32_t Facts::queueFamily(GfxQueue queue) const
{
    return converter::toNative<core::Queue>(queue)->getInfo().queueFamilyIndex;
}

GfxBufferInfo Facts::bufferInfo(GfxBuffer buffer) const
{
    return converter::wgpuBufferToGfxBufferInfo(converter::toNative<core::Buffer>(buffer)->getInfo());
}

bool Facts::isBufferMapped(GfxBuffer buffer) const
{
    return converter::toNative<core::Buffer>(buffer)->isMapped();
}

GfxTextureInfo Facts::textureInfo(GfxTexture texture) const
{
    return converter::wgpuTextureInfoToGfxTextureInfo(converter::toNative<core::Texture>(texture)->getInfo());
}

std::vector<gfx::validator::LayoutBinding> Facts::layoutBindings(GfxBindGroupLayout layout) const
{
    std::vector<gfx::validator::LayoutBinding> bindings;
    for (const core::BindGroupLayoutEntry& entry : converter::toNative<core::BindGroupLayout>(layout)->getEntries()) {
        bindings.push_back({ entry.binding, entry.count });
    }
    return bindings;
}

bool Facts::isRenderBundleEncoder(GfxCommandEncoder encoder) const
{
    return converter::toNative<core::CommandEncoder>(encoder)->isBundleEncoder();
}

// WebGPU has one queue family
uint32_t Facts::commandEncoderQueueFamily(GfxCommandEncoder) const
{
    return 0;
}

bool Facts::isPassOcclusionQuerySet(GfxRenderPassEncoder encoder, GfxQuerySet querySet) const
{
    return converter::toNative<core::RenderPassEncoder>(encoder)->isOcclusionQuerySetCompatible(converter::toNative<core::QuerySet>(querySet)->handle());
}

} // namespace gfx::backend::webgpu::component
