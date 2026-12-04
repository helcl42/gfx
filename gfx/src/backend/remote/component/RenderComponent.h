#ifndef GFX_BACKEND_REMOTE_COMPONENT_RENDER_COMPONENT_H
#define GFX_BACKEND_REMOTE_COMPONENT_RENDER_COMPONENT_H

#include "Facts.h"

#include <gfx/gfx.h>

namespace gfx::backend::remote::component {

class RenderComponent {
public:
    // RenderPipeline functions
    GfxResult deviceCreateRenderPipeline(GfxDevice device, const GfxRenderPipelineDescriptor* descriptor, GfxRenderPipeline* outPipeline) const;
    GfxResult renderPipelineDestroy(GfxRenderPipeline renderPipeline) const;

    // RenderPass functions
    GfxResult deviceCreateRenderPass(GfxDevice device, const GfxRenderPassDescriptor* descriptor, GfxRenderPass* outRenderPass) const;
    GfxResult renderPassDestroy(GfxRenderPass renderPass) const;

    // Framebuffer functions
    GfxResult deviceCreateFramebuffer(GfxDevice device, const GfxFramebufferDescriptor* descriptor, GfxFramebuffer* outFramebuffer) const;
    GfxResult framebufferDestroy(GfxFramebuffer framebuffer) const;

private:
    Facts m_facts;
};

} // namespace gfx::backend::remote::component

#endif // GFX_BACKEND_REMOTE_COMPONENT_RENDER_COMPONENT_H
