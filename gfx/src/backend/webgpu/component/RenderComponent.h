#ifndef GFX_BACKEND_WEBGPU_RENDER_COMPONENT_H
#define GFX_BACKEND_WEBGPU_RENDER_COMPONENT_H

#include "Facts.h"

#include <gfx/gfx.h>

namespace gfx::backend::webgpu::component {

class RenderComponent {
public:
    // RenderPass functions
    GfxResult deviceCreateRenderPass(GfxDevice device, const GfxRenderPassDescriptor* descriptor, GfxRenderPass* outRenderPass) const;
    GfxResult renderPassDestroy(GfxRenderPass renderPass) const;

    // Framebuffer functions
    GfxResult deviceCreateFramebuffer(GfxDevice device, const GfxFramebufferDescriptor* descriptor, GfxFramebuffer* outFramebuffer) const;
    GfxResult framebufferDestroy(GfxFramebuffer framebuffer) const;

    // RenderPipeline functions
    GfxResult deviceCreateRenderPipeline(GfxDevice device, const GfxRenderPipelineDescriptor* descriptor, GfxRenderPipeline* outPipeline) const;
    GfxResult renderPipelineDestroy(GfxRenderPipeline pipeline) const;

private:
    Facts m_facts;
};

} // namespace gfx::backend::webgpu::component

#endif // GFX_BACKEND_WEBGPU_RENDER_COMPONENT_H
