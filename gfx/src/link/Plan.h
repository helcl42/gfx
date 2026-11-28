#ifndef GFX_LINK_PLAN_H
#define GFX_LINK_PLAN_H

#include <gfx/gfx.h>

#include <cstdint>
#include <variant>

namespace gfx::link {

// One side's copy to or from a staging buffer, left null
using Step = std::variant<GfxCopyBufferToBufferDescriptor, GfxCopyBufferToTextureDescriptor, GfxCopyTextureToBufferDescriptor>;

// A link's bytes and the copies that read and write them
struct Plan {
    uint64_t size;
    Step read;
    Step write;
};

GfxResult makePlan(const GfxCopyBufferToBufferDescriptor& copy, Plan& outPlan);
GfxResult makePlan(const GfxCopyBufferToTextureDescriptor& copy, Plan& outPlan);
GfxResult makePlan(const GfxCopyTextureToBufferDescriptor& copy, Plan& outPlan);
GfxResult makePlan(const GfxCopyTextureToTextureDescriptor& copy, Plan& outPlan);

GfxResult record(GfxCommandEncoder encoder, const Step& step, GfxBuffer staging);

} // namespace gfx::link

#endif // GFX_LINK_PLAN_H
