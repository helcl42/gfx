#include "Server.h"

#include "Dispatch.h"

namespace gfx::backend::remote::server {

bool Server::dispatchRender(protocol::Command command, protocol::Reader& reader)
{
    switch (command) {
    case protocol::Command::DeviceCreateRenderPipeline:
        create(reader, gfxDeviceCreateRenderPipeline);
        return true;
    case protocol::Command::RenderPipelineDestroy:
        destroy<GfxRenderPipeline>(reader.value<uint64_t>());
        return true;
    case protocol::Command::DeviceCreateRenderPass:
        create(reader, gfxDeviceCreateRenderPass);
        return true;
    case protocol::Command::RenderPassDestroy:
        destroy<GfxRenderPass>(reader.value<uint64_t>());
        return true;
    case protocol::Command::DeviceCreateFramebuffer:
        create(reader, gfxDeviceCreateFramebuffer);
        return true;
    case protocol::Command::FramebufferDestroy:
        destroy<GfxFramebuffer>(reader.value<uint64_t>());
        return true;
    default:
        return false;
    }
}

} // namespace gfx::backend::remote::server
