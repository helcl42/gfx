#include "ComputeComponent.h"

#include "backend/remote/client/Calls.h"
#include "validator/Validations.h"

namespace gfx::backend::remote::component {

// ComputePipeline functions
GfxResult ComputeComponent::deviceCreateComputePipeline(GfxDevice device, const GfxComputePipelineDescriptor* descriptor, GfxComputePipeline* outPipeline) const
{
    GfxResult validationResult = gfx::validator::validateDeviceCreateComputePipeline(device, descriptor, outPipeline);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::create(protocol::Command::DeviceCreateComputePipeline, device, descriptor, outPipeline);
}

GfxResult ComputeComponent::computePipelineDestroy(GfxComputePipeline computePipeline) const
{
    GfxResult validationResult = gfx::validator::validateComputePipelineDestroy(computePipeline);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::destroy(protocol::Command::ComputePipelineDestroy, computePipeline);
}

} // namespace gfx::backend::remote::component
