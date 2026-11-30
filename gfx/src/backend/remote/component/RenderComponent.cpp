#include "RenderComponent.h"

#include "backend/remote/client/Calls.h"
#include "validator/Validations.h"

namespace gfx::backend::remote::component {

// RenderPipeline functions
GfxResult RenderComponent::deviceCreateRenderPipeline(GfxDevice device, const GfxRenderPipelineDescriptor* descriptor, GfxRenderPipeline* outPipeline) const
{
    GfxResult validationResult = gfx::validator::validateDeviceCreateRenderPipeline(m_facts, device, descriptor, outPipeline);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::create<protocol::Command::DeviceCreateRenderPipeline>(device, descriptor, outPipeline);
}

GfxResult RenderComponent::renderPipelineDestroy(GfxRenderPipeline renderPipeline) const
{
    GfxResult validationResult = gfx::validator::validateRenderPipelineDestroy(renderPipeline);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::destroy<protocol::Command::RenderPipelineDestroy>(renderPipeline);
}

// RenderPass functions
GfxResult RenderComponent::deviceCreateRenderPass(GfxDevice device, const GfxRenderPassDescriptor* descriptor, GfxRenderPass* outRenderPass) const
{
    GfxResult validationResult = gfx::validator::validateDeviceCreateRenderPass(m_facts, device, descriptor, outRenderPass);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::create<protocol::Command::DeviceCreateRenderPass>(device, descriptor, outRenderPass);
}

GfxResult RenderComponent::renderPassDestroy(GfxRenderPass renderPass) const
{
    GfxResult validationResult = gfx::validator::validateRenderPassDestroy(renderPass);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::destroy<protocol::Command::RenderPassDestroy>(renderPass);
}

// Framebuffer functions
GfxResult RenderComponent::deviceCreateFramebuffer(GfxDevice device, const GfxFramebufferDescriptor* descriptor, GfxFramebuffer* outFramebuffer) const
{
    GfxResult validationResult = gfx::validator::validateDeviceCreateFramebuffer(m_facts, device, descriptor, outFramebuffer);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::create<protocol::Command::DeviceCreateFramebuffer>(device, descriptor, outFramebuffer);
}

GfxResult RenderComponent::framebufferDestroy(GfxFramebuffer framebuffer) const
{
    GfxResult validationResult = gfx::validator::validateFramebufferDestroy(framebuffer);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::destroy<protocol::Command::FramebufferDestroy>(framebuffer);
}

} // namespace gfx::backend::remote::component
