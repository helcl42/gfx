#include "ITransport.h"

#include <algorithm>

namespace gfx::backend::remote::transport {

bool receiveBytes(ITransport& transport, std::vector<uint8_t>& bytes, size_t size)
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
