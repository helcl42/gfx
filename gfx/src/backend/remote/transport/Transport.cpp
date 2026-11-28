#include "Transport.h"

#include "Tcp.h"

#include "common/Logger.h"

namespace gfx::backend::remote::transport {

Address parseAddress(const std::string& address)
{
    const size_t separator = address.find("://");
    if (separator == std::string::npos) {
        return { "tcp", address };
    }
    return { address.substr(0, separator), address.substr(separator + 3) };
}

std::unique_ptr<Transport> openTransport(const std::string& address)
{
    const Address parsed = parseAddress(address);
    if (parsed.scheme == "tcp") {
        return connectTcp(parsed.location);
    }
    common::Logger::instance().logError("remote: no transport for {}", address);
    return nullptr;
}

std::unique_ptr<Listener> openListener(const std::string& address)
{
    const Address parsed = parseAddress(address);
    if (parsed.scheme == "tcp") {
        return listenTcp(parsed.location);
    }
    common::Logger::instance().logError("remote server: no transport for {}", address);
    return nullptr;
}

} // namespace gfx::backend::remote::transport
