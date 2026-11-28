#include "RenderComponent.h"

#include "backend/remote/client/Calls.h"

namespace gfx::backend::remote::component {

// RenderPipeline functions
GfxResult RenderComponent::deviceCreateRenderPipeline(GfxDevice device, const GfxRenderPipelineDescriptor* descriptor, GfxRenderPipeline* outPipeline) const
{
    return client::create(protocol::Command::DeviceCreateRenderPipeline, device, descriptor, outPipeline);
}

GfxResult RenderComponent::renderPipelineDestroy(GfxRenderPipeline renderPipeline) const
{
    return client::destroy(protocol::Command::RenderPipelineDestroy, renderPipeline);
}

// RenderPass functions
GfxResult RenderComponent::deviceCreateRenderPass(GfxDevice device, const GfxRenderPassDescriptor* descriptor, GfxRenderPass* outRenderPass) const
{
    return client::create(protocol::Command::DeviceCreateRenderPass, device, descriptor, outRenderPass);
}

GfxResult RenderComponent::renderPassDestroy(GfxRenderPass renderPass) const
{
    return client::destroy(protocol::Command::RenderPassDestroy, renderPass);
}

// Framebuffer functions
GfxResult RenderComponent::deviceCreateFramebuffer(GfxDevice device, const GfxFramebufferDescriptor* descriptor, GfxFramebuffer* outFramebuffer) const
{
    return client::create(protocol::Command::DeviceCreateFramebuffer, device, descriptor, outFramebuffer);
}

GfxResult RenderComponent::framebufferDestroy(GfxFramebuffer framebuffer) const
{
    return client::destroy(protocol::Command::FramebufferDestroy, framebuffer);
}

} // namespace gfx::backend::remote::component
