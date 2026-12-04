#ifndef GFX_LINK_PLAN_H
#define GFX_LINK_PLAN_H

#include <gfx/gfx.h>

#include <cstdint>
#include <variant>

namespace gfx::link {

struct BufferRegion {
    GfxBuffer buffer;
    uint64_t offset;
    uint64_t size;
};

// Laid out in staging by bytesPerRow and rowsPerImage
struct TextureRegion {
    GfxTexture texture;
    GfxOrigin3D origin;
    GfxExtent3D extent;
    uint32_t mipLevel;
    uint32_t mipLevelCount;
    uint32_t arrayLayer;
    GfxTextureAspect aspect;
    GfxTextureLayout finalLayout;
    uint32_t bytesPerRow;
    uint32_t rowsPerImage;
};

// What one side of a link reads or writes
using Region = std::variant<BufferRegion, TextureRegion>;

// The bytes as the rows of one image, when the copy is one 2D region of one level and layer; format UNDEFINED otherwise
struct Image {
    uint32_t width;
    uint32_t height;
    uint32_t bytesPerRow;
    GfxFormat format;
};

// A link's copy, through a staging buffer of size bytes
struct Plan {
    uint64_t size;
    Region read;
    Region write;
    Image image;
};

GfxResult makePlan(const GfxCopyBufferToBufferDescriptor& copy, Plan& outPlan);
GfxResult makePlan(const GfxCopyBufferToTextureDescriptor& copy, Plan& outPlan);
GfxResult makePlan(const GfxCopyTextureToBufferDescriptor& copy, Plan& outPlan);
GfxResult makePlan(const GfxCopyTextureToTextureDescriptor& copy, Plan& outPlan);

// Records a copy from the region into staging
GfxResult recordRead(GfxCommandEncoder encoder, const Region& region, GfxBuffer staging);
// Records a copy from staging into the region
GfxResult recordWrite(GfxCommandEncoder encoder, const Region& region, GfxBuffer staging);

} // namespace gfx::link

#endif // GFX_LINK_PLAN_H
