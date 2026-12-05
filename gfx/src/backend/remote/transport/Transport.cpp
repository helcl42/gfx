#include "Transport.h"

#include "WebSocket.h"
#ifndef GFX_HAS_EMSCRIPTEN
#include "Loopback.h"
#include "Tcp.h"
#endif

#include "common/Logger.h"

#include <algorithm>
#include <limits>

namespace gfx::backend::remote::transport {

int millisecondsUntil(Deadline deadline)
{
    if (deadline == NO_DEADLINE) {
        return -1;
    }
    const auto left = std::chrono::ceil<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
    return static_cast<int>(std::clamp<std::chrono::milliseconds::rep>(left, 0, std::numeric_limits<int>::max()));
}

Address parseAddress(const std::string& address)
{
    const size_t separator = address.find("://");
    if (separator == std::string::npos) {
        return { "tcp", address };
    }
    return { address.substr(0, separator), address.substr(separator + 3) };
}

std::unique_ptr<Transport> openTransport(const std::string& address, Deadline deadline)
{
    const Address parsed = parseAddress(address);
    if (parsed.scheme == "ws" || parsed.scheme == "wss") {
        return connectWebSocket(address, deadline);
    }
#ifndef GFX_HAS_EMSCRIPTEN
    if (parsed.scheme == "tcp") {
        return connectTcp(parsed.location, deadline);
    }
    if (parsed.scheme == "loopback") {
        return connectLoopback(parsed.location);
    }
#endif
    common::Logger::instance().logError("remote: no transport for {}", address);
    return nullptr;
}

std::unique_ptr<Listener> openListener(const std::string& address)
{
    const Address parsed = parseAddress(address);
#ifndef GFX_HAS_EMSCRIPTEN
    if (parsed.scheme == "tcp") {
        return listenTcp(parsed.location);
    }
    if (parsed.scheme == "ws") {
        return listenWebSocket(parsed.location);
    }
    if (parsed.scheme == "loopback") {
        return listenLoopback(parsed.location);
    }
#endif
    common::Logger::instance().logError("remote server: no transport for {}", address);
    return nullptr;
}

bool receiveBytes(Transport& transport, std::vector<uint8_t>& bytes, size_t size)
{
    constexpr size_t PART = size_t{ 1 } << 20;
    bytes.clear();
    while (bytes.size() < size) {
        const size_t received = bytes.size();
        bytes.resize(std::min(size, received + PART));
        if (!transport.receive(bytes.data() + received, bytes.size() - received)) {
            return false;
        }
    }
    return true;
}

} // namespace gfx::backend::remote::transport
