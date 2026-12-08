#ifndef GFX_BACKEND_REMOTE_TRANSPORT_ADDRESS_H
#define GFX_BACKEND_REMOTE_TRANSPORT_ADDRESS_H

#include <string>

namespace gfx::backend::remote::transport {

// "scheme://location", or a bare location, which is TCP
struct Address {
    std::string scheme;
    std::string location;
};

Address parseAddress(const std::string& address);

} // namespace gfx::backend::remote::transport

#endif // GFX_BACKEND_REMOTE_TRANSPORT_ADDRESS_H
