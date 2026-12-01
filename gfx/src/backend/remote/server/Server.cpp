#include "Server.h"

#include "Dispatch.h"

#include "common/Logger.h"

#include "../protocol/Handshake.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <functional>
#include <span>
#include <string>
#include <utility>

namespace gfx::backend::remote::server {

namespace {

    void logRemote(const char* what, GfxResult result)
    {
        common::Logger::instance().logError("remote server: {} failed: {}", what, gfxResultToString(result));
    }

    std::chrono::steady_clock::time_point deadlineAfter(uint64_t timeoutNs)
    {
        const auto now = std::chrono::steady_clock::now();
        const auto left = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::time_point::max() - now);
        if (timeoutNs >= static_cast<uint64_t>(left.count())) {
            return std::chrono::steady_clock::time_point::max();
        }
        return now + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::nanoseconds(timeoutNs));
    }

} // namespace

Server::Server(std::unique_ptr<transport::Transport> stream, GfxBackend backend, std::string token)
    : m_transport(std::move(stream))
    , m_connection(*m_transport)
    , m_backend(backend)
    , m_token(std::move(token))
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

    constexpr std::chrono::milliseconds POLL_INTERVAL{ 1 };
    for (;;) {
        if (pending()) {
            if (std::chrono::steady_clock::now() - m_polled >= POLL_INTERVAL) {
                pollPending();
            }
            if (pending() && !m_connection.readable(std::chrono::milliseconds(0))) {
                waitForReadOrClient(POLL_INTERVAL);
                pollPending();
                continue;
            }
        }

        std::span<const uint8_t> arguments;
        if (!m_connection.receive(m_command, m_request, arguments)) {
            break;
        }
        m_failure = GFX_RESULT_SUCCESS;

        protocol::Reader reader(arguments.data(), arguments.size());
        const bool known = dispatch(m_command, reader);
        m_arena.clear();
        if (m_request != 0) {
            reply(known && reader.ok() ? m_failure : GFX_RESULT_ERROR_INVALID_ARGUMENT);
        }
        if (!known || !reader.ok()) {
            common::Logger::instance().setThreadCallback(nullptr, nullptr);
            common::Logger::instance().logError("remote server: malformed command {}", static_cast<int>(m_command));
            break;
        }
    }
    common::Logger::instance().setThreadCallback(nullptr, nullptr);
    m_transport->close();
    releaseLeftovers();
}

void Server::reply(GfxResult result)
{
    reply(result, [](protocol::Writer&) {});
}

bool Server::check(GfxResult result)
{
    if (result >= 0) {
        return true;
    }
    if (m_request != 0) {
        if (m_failure == GFX_RESULT_SUCCESS) {
            m_failure = result;
        }
        return false;
    }
    m_connection.sendError(m_command, result);
    return false;
}

void Server::forwardLog(GfxLogLevel level, const char* message, void* userData)
{
    static_cast<Server*>(userData)->m_connection.sendLog(level, message);
}

void Server::wait(std::function<GfxResult()> poll, uint64_t timeoutNs)
{
    const GfxResult result = poll();
    if (result != GFX_RESULT_TIMEOUT || timeoutNs == 0) {
        reply(result);
        return;
    }
    m_waits.push_back({ m_request, std::move(poll), deadlineAfter(timeoutNs) });
    m_request = 0;
}

bool Server::pending() const
{
    return !m_waits.empty() || std::any_of(m_swapchains.begin(), m_swapchains.end(), [](const auto& entry) { return !entry.second.presents.empty(); })
        || std::any_of(m_links.begin(), m_links.end(), [](const auto& entry) { return !entry.second.reads.empty(); });
}

void Server::pollPending()
{
    m_polled = std::chrono::steady_clock::now();
    for (auto it = m_waits.begin(); it != m_waits.end();) {
        const GfxResult result = it->poll();
        if (result == GFX_RESULT_TIMEOUT && m_polled < it->deadline) {
            ++it;
            continue;
        }
        m_connection.sendReply(it->request, result, [](protocol::Writer&) {});
        it = m_waits.erase(it);
    }
    for (auto& [id, swapchain] : m_swapchains) {
        while (!swapchain.presents.empty()) {
            const GfxResult result = gfxFenceWait(swapchain.readbacks[swapchain.presents.front().readback].fence, 0);
            if (result == GFX_RESULT_TIMEOUT) {
                break;
            }
            finishPresent(swapchain, result);
        }
    }
    for (auto& [id, link] : m_links) {
        while (!link.reads.empty()) {
            const GfxResult result = gfxFenceWait(link.source->fence(link.reads.front().readback), 0);
            if (result == GFX_RESULT_TIMEOUT) {
                break;
            }
            finishRead(link, result);
        }
    }
}

void Server::waitForReadOrClient(std::chrono::milliseconds timeout)
{
    for (auto& [id, link] : m_links) {
        if (!link.reads.empty()) {
            gfxFenceWait(link.source->fence(link.reads.front().readback), static_cast<uint64_t>(std::chrono::nanoseconds(timeout).count()));
            return;
        }
    }
    m_connection.readable(timeout);
}

void Server::releaseLeftovers()
{
    m_waits.clear();
    for (const uint64_t id : m_deviceIds) {
        if (m_objects.attached(id)) {
            gfxDeviceWaitIdle(m_objects.get<GfxDevice>(id));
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
        serve<protocol::Command::DeviceCreateSwapchain>(reader, &Server::createSwapchain);
        return true;
    case protocol::Command::SwapchainDestroy:
        serve<protocol::Command::SwapchainDestroy>(reader, &Server::destroySwapchain);
        return true;
    case protocol::Command::SwapchainAcquireNextImage:
        serve<protocol::Command::SwapchainAcquireNextImage>(reader, &Server::acquire);
        return true;
    case protocol::Command::SwapchainPresent:
        serve<protocol::Command::SwapchainPresent>(reader, &Server::present);
        return true;
    case protocol::Command::BufferDestroy:
        serve<protocol::Command::BufferDestroy>(reader, &Server::destroyBuffer);
        return true;
    case protocol::Command::BufferMap:
        serve<protocol::Command::BufferMap>(reader, &Server::mapBuffer);
        return true;
    case protocol::Command::BufferUnmap:
        serve<protocol::Command::BufferUnmap>(reader, &Server::unmapBuffer);
        return true;
    case protocol::Command::BufferFlushMappedRange:
        serve<protocol::Command::BufferFlushMappedRange>(reader, &Server::flushMappedRange);
        return true;
    case protocol::Command::BufferInvalidateMappedRange:
        serve<protocol::Command::BufferInvalidateMappedRange>(reader, &Server::invalidateMappedRange);
        return true;
    case protocol::Command::FenceWait:
        serve<protocol::Command::FenceWait>(reader, &Server::waitFence);
        return true;
    case protocol::Command::SemaphoreWait:
        serve<protocol::Command::SemaphoreWait>(reader, &Server::waitSemaphore);
        return true;
    case protocol::Command::DeviceCreateLink:
        serve<protocol::Command::DeviceCreateLink>(reader, &Server::createLink);
        return true;
    case protocol::Command::DeviceLinkDestroy:
        serve<protocol::Command::DeviceLinkDestroy>(reader, &Server::destroyLink);
        return true;
    case protocol::Command::DeviceLinkDownload:
        serve<protocol::Command::DeviceLinkDownload>(reader, &Server::download);
        return true;
    case protocol::Command::DeviceLinkUpload:
        serve<protocol::Command::DeviceLinkUpload>(reader, &Server::upload);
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

} // namespace gfx::backend::remote::server
