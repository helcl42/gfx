#ifndef GFX_BACKEND_REMOTE_CLIENT_DOWNLOAD_LINK_H
#define GFX_BACKEND_REMOTE_CLIENT_DOWNLOAD_LINK_H

#include "Connection.h"
#include "Link.h"

#include "link/Link.h"

#include "../codec/DecodingDestination.h"

#include <gfx/gfx.h>

#include <memory>

namespace gfx::backend::remote::client {

// A link whose source is remote: the server reads and encodes, this side decodes and writes
class DownloadLink : public Link {
public:
    static GfxResult create(const gfx::link::LinkInfo& info, std::unique_ptr<gfx::link::Link>& outLink);

private:
    DownloadLink(Connection& connection, const gfx::link::LinkInfo& info);

    // Waits for the bytes
    GfxResult run(const gfx::link::Transfer& transfer) override;

    std::unique_ptr<codec::DecodingDestination> m_destination;
};

} // namespace gfx::backend::remote::client

#endif // GFX_BACKEND_REMOTE_CLIENT_DOWNLOAD_LINK_H
