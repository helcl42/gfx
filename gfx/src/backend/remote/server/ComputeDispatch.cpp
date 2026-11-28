#include "Server.h"

#include "Dispatch.h"

namespace gfx::backend::remote::server {

bool Server::dispatchCompute(protocol::Command command, protocol::Reader& reader)
{
    switch (command) {
    case protocol::Command::DeviceCreateComputePipeline:
        create(reader, gfxDeviceCreateComputePipeline);
        return true;
    case protocol::Command::ComputePipelineDestroy:
        destroy<GfxComputePipeline>(reader.value<uint64_t>());
        return true;
    default:
        return false;
    }
}

} // namespace gfx::backend::remote::server
