#include "ComputeComponent.h"

#include "backend/remote/client/Calls.h"

namespace gfx::backend::remote::component {

// ComputePipeline functions
GfxResult ComputeComponent::deviceCreateComputePipeline(GfxDevice device, const GfxComputePipelineDescriptor* descriptor, GfxComputePipeline* outPipeline) const
{
    return client::create(protocol::Command::DeviceCreateComputePipeline, device, descriptor, outPipeline);
}

GfxResult ComputeComponent::computePipelineDestroy(GfxComputePipeline computePipeline) const
{
    return client::destroy(protocol::Command::ComputePipelineDestroy, computePipeline);
}

} // namespace gfx::backend::remote::component
