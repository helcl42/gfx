#include "Server.h"

#include "Dispatch.h"

#include "common/Logger.h"

#include "../../protocol/Handshake.h"

#include <array>
#include <chrono>
#include <cstddef>
#include <functional>
#include <span>
#include <string>
#include <utility>

namespace gfx::backend::remote::server::session {

namespace {

    void logRemote(const char* what, GfxResult result)
    {
        common::Logger::instance().logError("remote server: {} failed: {}", what, gfxResultToString(result));
    }

} // namespace

Server::Server(std::unique_ptr<transport::ITransport> stream, GfxBackend backend, std::string token)
    : m_transport(std::move(stream))
    , m_connection(*m_transport)
    , m_backend(backend)
    , m_token(std::move(token))
    , m_answer(m_connection)
    , m_watcher([this] { m_connection.wake(); })
    , m_waits(m_objects, m_connection, m_answer, m_watcher)
    , m_mappings(m_objects)
    , m_swapchains(m_objects, m_connection, m_answer, m_watcher)
    , m_links(m_objects, m_connection, m_answer, m_watcher)
{
}

void Server::run()
{
    m_transport->setDeadline(std::chrono::steady_clock::now() + protocol::HANDSHAKE_TIMEOUT);
    const protocol::Greeting greeting = m_transport->open() ? protocol::greetClient(*m_transport, m_token, m_backend) : protocol::Greeting::Lost;
    if (greeting != protocol::Greeting::Accepted) {
        if (greeting == protocol::Greeting::Refused) {
            common::Logger::instance().logError("remote server: refused a client of another protocol version or struct layout");
        } else if (greeting == protocol::Greeting::Unauthorized) {
            common::Logger::instance().logError("remote server: refused a client without its token");
        }
        m_transport->close();
        return;
    }
    m_transport->setDeadline(transport::NO_DEADLINE);
    common::Logger::instance().setThreadCallback(forwardLog, this);
    if (gfxLoadBackend(m_backend) != GFX_RESULT_SUCCESS) {
        logRemote("loading the backend", GFX_RESULT_ERROR_BACKEND_NOT_LOADED);
    }

    for (;;) {
        answerEnded();
        // Also woken when a watch ends
        if (!m_connection.waitForCommand()) {
            continue;
        }

        protocol::Command command{};
        uint32_t request = 0;
        std::span<const uint8_t> arguments;
        if (!m_connection.receive(command, request, arguments)) {
            break;
        }
        m_answer.begin(command, request);

        protocol::Reader reader(arguments.data(), arguments.size());
        const bool understood = dispatch(command, reader) && reader.ok();
        m_arena.clear();
        m_answer.finish(understood);
        if (!understood) {
            common::Logger::instance().setThreadCallback(nullptr, nullptr);
            common::Logger::instance().logError("remote server: malformed command {}", static_cast<int>(command));
            break;
        }
    }
    common::Logger::instance().setThreadCallback(nullptr, nullptr);
    m_transport->close();
    releaseLeftovers();
}

void Server::forwardLog(GfxLogLevel level, const char* message, void* userData)
{
    static_cast<Server*>(userData)->m_connection.sendLog(level, message);
}

void Server::answerEnded()
{
    m_waits.poll();
    m_swapchains.poll();
    m_links.poll();
}

void Server::releaseLeftovers()
{
    m_waits.clear();
    for (const uint64_t id : m_deviceIds) {
        if (const auto device = m_objects.get<GfxDevice>(id)) {
            gfxDeviceWaitIdle(device);
        }
    }
    if (const size_t released = m_objects.releaseAll()) {
        common::Logger::instance().logInfo("remote server: released {} objects the client left behind", released);
    }
}

// The commands whose Signature Carries their arguments, each to its handler; the rest run by their Signature
bool Server::dispatch(protocol::Command command, protocol::Reader& reader)
{
    switch (command) {
    case protocol::Command::CreateInstance:
        serve<protocol::Command::CreateInstance>(reader, &Server::createInstance);
        return true;
    case protocol::Command::InstanceRequestAdapter:
        serve<protocol::Command::InstanceRequestAdapter>(reader, &Server::requestAdapter);
        return true;
    case protocol::Command::InstanceEnumerateAdapters:
        serve<protocol::Command::InstanceEnumerateAdapters>(reader, &Server::enumerateAdapters);
        return true;
    case protocol::Command::AdapterCreateDevice:
        serve<protocol::Command::AdapterCreateDevice>(reader, &Server::createDevice);
        return true;
    case protocol::Command::DeviceGetQueue:
        serve<protocol::Command::DeviceGetQueue>(reader, &Server::getQueue);
        return true;
    case protocol::Command::DeviceGetQueueByIndex:
        serve<protocol::Command::DeviceGetQueueByIndex>(reader, &Server::getQueueByIndex);
        return true;
    case protocol::Command::DeviceCreateSwapchain:
        serve<protocol::Command::DeviceCreateSwapchain>(reader, std::bind_front(&display::Swapchains::create, &m_swapchains));
        return true;
    case protocol::Command::SwapchainDestroy:
        serve<protocol::Command::SwapchainDestroy>(reader, std::bind_front(&display::Swapchains::destroy, &m_swapchains));
        return true;
    case protocol::Command::SwapchainAcquireNextImage:
        serve<protocol::Command::SwapchainAcquireNextImage>(reader, std::bind_front(&display::Swapchains::acquire, &m_swapchains));
        return true;
    case protocol::Command::SwapchainPresent:
        serve<protocol::Command::SwapchainPresent>(reader, std::bind_front(&display::Swapchains::present, &m_swapchains));
        return true;
    case protocol::Command::BufferDestroy:
        serve<protocol::Command::BufferDestroy>(reader, std::bind_front(&objects::Mappings::destroy, &m_mappings));
        return true;
    case protocol::Command::BufferMap:
        serve<protocol::Command::BufferMap>(reader, std::bind_front(&objects::Mappings::map, &m_mappings));
        return true;
    case protocol::Command::BufferUnmap:
        serve<protocol::Command::BufferUnmap>(reader, std::bind_front(&objects::Mappings::unmap, &m_mappings));
        return true;
    case protocol::Command::BufferFlushMappedRange:
        serve<protocol::Command::BufferFlushMappedRange>(reader, std::bind_front(&objects::Mappings::flush, &m_mappings));
        return true;
    case protocol::Command::BufferInvalidateMappedRange:
        serve<protocol::Command::BufferInvalidateMappedRange>(reader, std::bind_front(&objects::Mappings::invalidate, &m_mappings));
        return true;
    case protocol::Command::FenceWait:
        serve<protocol::Command::FenceWait>(reader, std::bind_front(&waits::Waits::waitFence, &m_waits));
        return true;
    case protocol::Command::SemaphoreWait:
        serve<protocol::Command::SemaphoreWait>(reader, std::bind_front(&waits::Waits::waitSemaphore, &m_waits));
        return true;
    case protocol::Command::FenceReset:
        serve<protocol::Command::FenceReset>(reader, std::bind_front(&waits::Waits::resetFence, &m_waits));
        return true;
    case protocol::Command::FenceDestroy:
        serve<protocol::Command::FenceDestroy>(reader, std::bind_front(&waits::Waits::destroyFence, &m_waits));
        return true;
    case protocol::Command::SemaphoreDestroy:
        serve<protocol::Command::SemaphoreDestroy>(reader, std::bind_front(&waits::Waits::destroySemaphore, &m_waits));
        return true;
    case protocol::Command::DeviceCreateDownloadLink:
        serve<protocol::Command::DeviceCreateDownloadLink>(reader, std::bind_front(&links::Links::createDownload, &m_links));
        return true;
    case protocol::Command::DeviceCreateUploadLink:
        serve<protocol::Command::DeviceCreateUploadLink>(reader, std::bind_front(&links::Links::createUpload, &m_links));
        return true;
    case protocol::Command::DeviceLinkDestroy:
        serve<protocol::Command::DeviceLinkDestroy>(reader, std::bind_front(&links::Links::destroy, &m_links));
        return true;
    case protocol::Command::DeviceLinkDownload:
        serve<protocol::Command::DeviceLinkDownload>(reader, std::bind_front(&links::Links::download, &m_links));
        return true;
    case protocol::Command::DeviceLinkUpload:
        serve<protocol::Command::DeviceLinkUpload>(reader, std::bind_front(&links::Links::upload, &m_links));
        return true;
    default:
        return runBySignature(command, reader);
    }
}

bool Server::runBySignature(protocol::Command command, protocol::Reader& reader)
{
    // runBySignature<C> of every command, at the command's value
    static constexpr auto RUNNERS = []<size_t... I>(std::index_sequence<I...>) {
        return std::array{ &Server::runBySignature<static_cast<protocol::Command>(I)>... };
    }(std::make_index_sequence<static_cast<size_t>(protocol::Command::Count)>());

    const auto index = static_cast<size_t>(command);
    return index < RUNNERS.size() && (this->*RUNNERS[index])(reader);
}

} // namespace gfx::backend::remote::server::session
