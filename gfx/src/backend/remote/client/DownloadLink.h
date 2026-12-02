#ifndef GFX_BACKEND_REMOTE_CLIENT_DOWNLOAD_LINK_H
#define GFX_BACKEND_REMOTE_CLIENT_DOWNLOAD_LINK_H

#include "Connection.h"
#include "Link.h"

#include "link/Destination.h"
#include "link/Link.h"

#include "../codec/Codec.h"

#include <gfx/gfx.h>

#include <cstdint>
#include <memory>
#include <vector>

namespace gfx::backend::remote::client {

// A link whose source is remote: the server reads and encodes, this side decodes and writes
class DownloadLink : public Link {
public:
    static GfxResult create(const gfx::link::LinkInfo& info, std::unique_ptr<gfx::link::Link>& outLink);

    // Waits for the bytes
    GfxResult transfer(const GfxDeviceLinkTransferDescriptor& descriptor) override;

private:
    explicit DownloadLink(Connection& connection);

    std::unique_ptr<gfx::link::Destination> m_destination;
    std::unique_ptr<codec::Decoder> m_decoder;
    // Last decoded bytes, the delta's base
    std::vector<uint8_t> m_bytes;
};

} // namespace gfx::backend::remote::client

#endif // GFX_BACKEND_REMOTE_CLIENT_DOWNLOAD_LINK_H
