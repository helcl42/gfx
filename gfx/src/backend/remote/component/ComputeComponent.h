#ifndef GFX_BACKEND_REMOTE_COMPONENT_COMPUTE_COMPONENT_H
#define GFX_BACKEND_REMOTE_COMPONENT_COMPUTE_COMPONENT_H

#include <gfx/gfx.h>

namespace gfx::backend::remote::component {

class ComputeComponent {
public:
    // ComputePipeline functions
    GfxResult deviceCreateComputePipeline(GfxDevice device, const GfxComputePipelineDescriptor* descriptor, GfxComputePipeline* outPipeline) const;
    GfxResult computePipelineDestroy(GfxComputePipeline computePipeline) const;
};

} // namespace gfx::backend::remote::component

#endif // GFX_BACKEND_REMOTE_COMPONENT_COMPUTE_COMPONENT_H
