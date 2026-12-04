#ifndef GFX_BACKEND_REMOTE_FACTS_H
#define GFX_BACKEND_REMOTE_FACTS_H

#include "validator/Facts.h"

namespace gfx::backend::remote::component {

// Answered from what the client keeps of each object
class Facts final : public gfx::validator::Facts {
public:
    std::vector<const char*> supportedInstanceExtensions() const override;
    bool isInstanceExtensionEnabled(GfxInstance instance, const char* extension) const override;

    std::vector<const char*> supportedDeviceExtensions(GfxAdapter adapter) const override;
    std::vector<GfxQueueFamilyProperties> queueFamilies(GfxAdapter adapter) const override;

    GfxBackend runningBackend(GfxDevice device) const override;
    GfxBackend runningBackend(GfxTexture texture) const override;
    bool isDeviceExtensionEnabled(GfxDevice device, const char* extension) const override;
    bool isFormatSupported(GfxDevice device, GfxFormat format) const override;

    bool isQueueOfDevice(GfxQueue queue, GfxDevice device) const override;
    uint32_t queueFamily(GfxQueue queue) const override;

    GfxBufferInfo bufferInfo(GfxBuffer buffer) const override;
    bool isBufferMapped(GfxBuffer buffer) const override;
    GfxTextureInfo textureInfo(GfxTexture texture) const override;
    std::vector<gfx::validator::LayoutBinding> layoutBindings(GfxBindGroupLayout layout) const override;

    bool isRenderBundleEncoder(GfxCommandEncoder encoder) const override;
    uint32_t commandEncoderQueueFamily(GfxCommandEncoder encoder) const override;
    bool isPassOcclusionQuerySet(GfxRenderPassEncoder encoder, GfxQuerySet querySet) const override;
};

} // namespace gfx::backend::remote::component

#endif // GFX_BACKEND_REMOTE_FACTS_H
