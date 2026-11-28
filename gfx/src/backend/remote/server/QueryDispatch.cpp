#include "Server.h"

#include "Dispatch.h"

namespace gfx::backend::remote::server {

bool Server::dispatchQuery(protocol::Command command, protocol::Reader& reader)
{
    switch (command) {
    case protocol::Command::DeviceCreateQuerySet:
        create(reader, gfxDeviceCreateQuerySet);
        return true;
    case protocol::Command::QuerySetDestroy:
        destroy<GfxQuerySet>(reader.value<uint64_t>());
        return true;
    default:
        return false;
    }
}

} // namespace gfx::backend::remote::server
