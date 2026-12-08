#include "Address.h"

namespace gfx::backend::remote::transport {

Address parseAddress(const std::string& address)
{
    const size_t separator = address.find("://");
    if (separator == std::string::npos) {
        return { "tcp", address };
    }
    return { address.substr(0, separator), address.substr(separator + 3) };
}

} // namespace gfx::backend::remote::transport
