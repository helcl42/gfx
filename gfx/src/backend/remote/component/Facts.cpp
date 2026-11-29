#include "Facts.h"

#include "backend/remote/client/Objects.h"

#include <algorithm>
#include <string>

namespace gfx::backend::remote::component {

namespace {

    bool contains(const std::vector<std::string>& names, const char* name)
    {
        return std::find(names.begin(), names.end(), name) != names.end();
    }

} // namespace

std::vector<const char*> Facts::supportedInstanceExtensions() const
{
    return { GFX_INSTANCE_EXTENSION_SURFACE, GFX_INSTANCE_EXTENSION_DEBUG };
}

bool Facts::isInstanceExtensionEnabled(GfxInstance instance, const char* extension) const
{
    return contains(client::toObject<client::Instance>(instance)->enabledExtensions, extension);
}

std::vector<const char*> Facts::supportedDeviceExtensions(GfxAdapter adapter) const
{
    return client::toObject<client::Adapter>(adapter)->extensionNames;
}

std::vector<GfxQueueFamilyProperties> Facts::queueFamilies(GfxAdapter adapter) const
{
    return client::toObject<client::Adapter>(adapter)->queueFamilies;
}

GfxBackend Facts::runningBackend(GfxDevice device) const
{
    return client::toObject(device)->connection.serverBackend();
}

GfxBackend Facts::runningBackend(GfxTexture texture) const
{
    return client::toObject(texture)->connection.serverBackend();
}

bool Facts::isDeviceExtensionEnabled(GfxDevice device, const char* extension) const
{
    return contains(client::toObject<client::Device>(device)->enabledExtensions, extension);
}

bool Facts::isFormatSupported(GfxDevice device, GfxFormat format) const
{
    const auto& supportedFormats = client::toObject<client::Device>(device)->supportedFormats;
    return static_cast<uint32_t>(format) < supportedFormats.size() && supportedFormats[format];
}

bool Facts::isQueueOfDevice(GfxQueue queue, GfxDevice device) const
{
    return client::toObject<client::Queue>(queue)->deviceId == client::objectId(device);
}

uint32_t Facts::queueFamily(GfxQueue queue) const
{
    return client::toObject<client::Queue>(queue)->info.queueFamilyIndex;
}

GfxBufferInfo Facts::bufferInfo(GfxBuffer buffer) const
{
    return client::toObject<client::Buffer>(buffer)->info;
}

bool Facts::isBufferMapped(GfxBuffer buffer) const
{
    return client::toObject<client::Buffer>(buffer)->mapped;
}

GfxTextureInfo Facts::textureInfo(GfxTexture texture) const
{
    return client::toObject<client::Texture>(texture)->info;
}

std::vector<gfx::validator::LayoutBinding> Facts::layoutBindings(GfxBindGroupLayout layout) const
{
    return client::toObject<client::BindGroupLayout>(layout)->bindings;
}

bool Facts::isRenderBundleEncoder(GfxCommandEncoder encoder) const
{
    return client::toObject<client::CommandEncoder>(encoder)->bundle;
}

uint32_t Facts::commandEncoderQueueFamily(GfxCommandEncoder encoder) const
{
    return client::toObject<client::CommandEncoder>(encoder)->queueFamily;
}

bool Facts::isPassOcclusionQuerySet(GfxRenderPassEncoder encoder, GfxQuerySet querySet) const
{
    const uint64_t id = client::toObject<client::RenderPassEncoder>(encoder)->occlusionQuerySetId;
    return id != 0 && id == client::objectId(querySet);
}

} // namespace gfx::backend::remote::component
