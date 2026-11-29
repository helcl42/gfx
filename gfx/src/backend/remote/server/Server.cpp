#include "Server.h"

#include "Dispatch.h"

#include "backend/remote/protocol/Handshake.h"

#include "common/Logger.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <functional>
#include <string>
#include <thread>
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

Server::Server(std::unique_ptr<transport::Transport> stream, GfxBackend backend)
    : m_transport(std::move(stream))
    , m_backend(backend)
{
}

void Server::run()
{
    const protocol::Greeting greeting = protocol::greetClient(*m_transport, m_backend);
    if (greeting != protocol::Greeting::Accepted) {
        if (greeting == protocol::Greeting::Refused) {
            common::Logger::instance().logError("remote server: refused a client of another protocol version or struct layout");
        }
        m_transport->close();
        return;
    }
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
            if (pending() && !m_transport->readable(POLL_INTERVAL)) {
                continue;
            }
        }

        uint8_t header[protocol::COMMAND_HEADER_SIZE];
        if (!m_transport->receive(header, sizeof(header))) {
            break;
        }
        uint32_t size = 0;
        std::memcpy(&size, header, sizeof(size));
        std::memcpy(&m_command, header + sizeof(size), sizeof(m_command));
        std::memcpy(&m_request, header + sizeof(size) + sizeof(m_command), sizeof(m_request));
        m_failure = GFX_RESULT_SUCCESS;
        m_input.resize(size);
        if (size > 0 && !m_transport->receive(m_input.data(), size)) {
            break;
        }

        protocol::Reader reader(m_input.data(), size);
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
    m_output.clear();
    m_output.value(uint32_t{});
    m_output.value(protocol::MessageKind::Error);
    m_output.value(m_command);
    m_output.value(result);
    m_output.patch(0, static_cast<uint32_t>(m_output.size() - protocol::MESSAGE_HEADER_SIZE));
    m_transport->send(m_output.data(), m_output.size());
    return false;
}

void Server::forwardLog(GfxLogLevel level, const char* message, void* userData)
{
    auto* server = static_cast<Server*>(userData);
    protocol::Writer& writer = server->m_log;
    writer.clear();
    writer.value(uint32_t{});
    writer.value(protocol::MessageKind::Log);
    writer.value(level);
    writer.bytes(message, std::strlen(message));
    writer.patch(0, static_cast<uint32_t>(writer.size() - protocol::MESSAGE_HEADER_SIZE));
    server->m_transport->send(writer.data(), writer.size());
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
        sendReply(it->request, result, [](protocol::Writer&) {});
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

bool Server::dispatch(protocol::Command command, protocol::Reader& reader)
{
    return dispatchSystem(command, reader) || dispatchPresentation(command, reader) || dispatchResource(command, reader)
        || dispatchRender(command, reader) || dispatchCompute(command, reader) || dispatchCommand(command, reader)
        || dispatchSync(command, reader) || dispatchQuery(command, reader) || dispatchLink(command, reader);
}

GfxResult serve(GfxBackend backend, const std::string& address)
{
    auto listener = transport::openListener(address);
    if (!listener) {
        common::Logger::instance().logError("remote server: cannot listen on {}", address);
        return GFX_RESULT_ERROR_UNKNOWN;
    }
    common::Logger::instance().logInfo("remote server: listening on {}", address);
    while (auto stream = listener->accept()) {
        common::Logger::instance().logInfo("remote server: a client connected");
        std::thread([stream = std::move(stream), backend]() mutable {
            Server(std::move(stream), backend).run();
            common::Logger::instance().logInfo("remote server: a client disconnected");
        }).detach();
    }
    common::Logger::instance().logError("remote server: accepting failed");
    return GFX_RESULT_ERROR_UNKNOWN;
}

} // namespace gfx::backend::remote::server
