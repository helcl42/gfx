#ifndef GFX_LINK_PLAN_H
#define GFX_LINK_PLAN_H

#include <gfx/gfx.h>

#include <cstdint>
#include <variant>

namespace gfx::link {

// A read copies into a staging buffer and a write out of one; the copy leaves it null for record to fill in
using ReadStep = std::variant<GfxCopyBufferToBufferDescriptor, GfxCopyTextureToBufferDescriptor>;
using WriteStep = std::variant<GfxCopyBufferToBufferDescriptor, GfxCopyBufferToTextureDescriptor>;

// The bytes as the rows of one image, when the copy is one 2D region of one level and layer; format UNDEFINED otherwise
struct Image {
    uint32_t width;
    uint32_t height;
    uint32_t bytesPerRow;
    GfxFormat format;
};

// A link's bytes and the copies that read and write them
struct Plan {
    uint64_t size;
    ReadStep read;
    WriteStep write;
    Image image;
};

GfxResult makePlan(const GfxCopyBufferToBufferDescriptor& copy, Plan& outPlan);
GfxResult makePlan(const GfxCopyBufferToTextureDescriptor& copy, Plan& outPlan);
GfxResult makePlan(const GfxCopyTextureToBufferDescriptor& copy, Plan& outPlan);
GfxResult makePlan(const GfxCopyTextureToTextureDescriptor& copy, Plan& outPlan);

GfxResult record(GfxCommandEncoder encoder, const ReadStep& step, GfxBuffer staging);
GfxResult record(GfxCommandEncoder encoder, const WriteStep& step, GfxBuffer staging);

} // namespace gfx::link

#endif // GFX_LINK_PLAN_H
