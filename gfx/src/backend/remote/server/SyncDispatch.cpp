#include "Server.h"

#include "Dispatch.h"

namespace gfx::backend::remote::server {

bool Server::dispatchSync(protocol::Command command, protocol::Reader& reader)
{
    switch (command) {
    case protocol::Command::DeviceCreateFence:
        create(reader, gfxDeviceCreateFence);
        return true;
    case protocol::Command::FenceDestroy:
        destroy<GfxFence>(reader.value<uint64_t>());
        return true;
    case protocol::Command::FenceGetStatus: {
        bool signaled = false;
        const GfxResult result = gfxFenceGetStatus(object<GfxFence>(reader), &signaled);
        reply(result, [&](protocol::Writer& writer) { writer.value(signaled); });
        return true;
    }
    case protocol::Command::FenceWait: {
        const auto fence = object<GfxFence>(reader);
        const auto timeout = reader.value<uint64_t>();
        wait([fence] { return gfxFenceWait(fence, 0); }, timeout);
        return true;
    }
    case protocol::Command::FenceReset:
        check(gfxFenceReset(object<GfxFence>(reader)));
        return true;
    case protocol::Command::DeviceCreateSemaphore:
        create(reader, gfxDeviceCreateSemaphore);
        return true;
    case protocol::Command::SemaphoreDestroy:
        destroy<GfxSemaphore>(reader.value<uint64_t>());
        return true;
    case protocol::Command::SemaphoreSignal: {
        const auto semaphore = object<GfxSemaphore>(reader);
        check(gfxSemaphoreSignal(semaphore, reader.value<uint64_t>()));
        return true;
    }
    case protocol::Command::SemaphoreWait: {
        const auto semaphore = object<GfxSemaphore>(reader);
        const auto value = reader.value<uint64_t>();
        const auto timeout = reader.value<uint64_t>();
        wait([semaphore, value] { return gfxSemaphoreWait(semaphore, value, 0); }, timeout);
        return true;
    }
    case protocol::Command::SemaphoreGetValue: {
        uint64_t value = 0;
        const GfxResult result = gfxSemaphoreGetValue(object<GfxSemaphore>(reader), &value);
        reply(result, [&](protocol::Writer& writer) { writer.value(value); });
        return true;
    }
    default:
        return false;
    }
}

} // namespace gfx::backend::remote::server
