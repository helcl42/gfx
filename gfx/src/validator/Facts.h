#ifndef GFX_VALIDATOR_FACTS_H
#define GFX_VALIDATOR_FACTS_H

#include <gfx/gfx.h>

#include <cstdint>
#include <vector>

namespace gfx::validator {

struct LayoutBinding {
    uint32_t binding;
    uint32_t count;
};

// What the validator reads from objects only their backend knows
class Facts {
public:
    virtual ~Facts() = default;

    virtual std::vector<const char*> supportedInstanceExtensions() const = 0;
    virtual bool isInstanceExtensionEnabled(GfxInstance instance, const char* extension) const = 0;

    virtual std::vector<const char*> supportedDeviceExtensions(GfxAdapter adapter) const = 0;
    virtual std::vector<GfxQueueFamilyProperties> queueFamilies(GfxAdapter adapter) const = 0;

    // The backend that runs the calls, for what only some backends can do
    virtual GfxBackend runningBackend(GfxDevice device) const = 0;
    virtual GfxBackend runningBackend(GfxTexture texture) const = 0;

    virtual bool isDeviceExtensionEnabled(GfxDevice device, const char* extension) const = 0;
    virtual bool isFormatSupported(GfxDevice device, GfxFormat format) const = 0;

    virtual bool isQueueOfDevice(GfxQueue queue, GfxDevice device) const = 0;
    virtual uint32_t queueFamily(GfxQueue queue) const = 0;

    virtual GfxBufferInfo bufferInfo(GfxBuffer buffer) const = 0;
    virtual bool isBufferMapped(GfxBuffer buffer) const = 0;
    virtual GfxTextureInfo textureInfo(GfxTexture texture) const = 0;
    virtual std::vector<LayoutBinding> layoutBindings(GfxBindGroupLayout layout) const = 0;

    virtual bool isRenderBundleEncoder(GfxCommandEncoder encoder) const = 0;
    virtual uint32_t commandEncoderQueueFamily(GfxCommandEncoder encoder) const = 0;
    // Whether the pass was begun with this query set for its occlusion queries
    virtual bool isPassOcclusionQuerySet(GfxRenderPassEncoder encoder, GfxQuerySet querySet) const = 0;
};

} // namespace gfx::validator

#endif // GFX_VALIDATOR_FACTS_H
