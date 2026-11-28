#ifndef GFX_BACKEND_REMOTE_CLIENT_LINK_H
#define GFX_BACKEND_REMOTE_CLIENT_LINK_H

#include "Connection.h"
#include "backend/remote/codec/FrameCodec.h"
#include "link/Destination.h"
#include "link/Link.h"
#include "link/Source.h"

#include <gfx/gfx.h>

#include <cstdint>
#include <memory>
#include <vector>

namespace gfx::backend::remote::client {

// A device link with one remote side, which the server runs; the bytes travel encoded
class Link : public gfx::link::Link {
public:
    // download: remote source, local destination; otherwise the reverse
    static GfxResult create(const gfx::link::LinkInfo& info, bool download, std::unique_ptr<gfx::link::Link>& outLink);

    Link(const Link&) = delete;
    Link& operator=(const Link&) = delete;
    ~Link() override;

    // A download waits for its bytes; an upload returns once they are sent
    GfxResult transfer(const GfxDeviceLinkTransferDescriptor& descriptor) override;

private:
    explicit Link(Connection& connection);

    GfxResult download(const GfxDeviceLinkTransferDescriptor& descriptor);
    GfxResult upload(const GfxDeviceLinkTransferDescriptor& descriptor);

    Connection& m_connection;
    const uint64_t m_id;

    std::unique_ptr<gfx::link::Destination> m_destination;
    std::unique_ptr<codec::FrameDecoder> m_decoder;
    // Last decoded bytes, the delta's base
    std::vector<uint8_t> m_bytes;

    std::unique_ptr<gfx::link::Source> m_source;
    std::unique_ptr<codec::FrameEncoder> m_encoder;
};

} // namespace gfx::backend::remote::client

#endif // GFX_BACKEND_REMOTE_CLIENT_LINK_H
