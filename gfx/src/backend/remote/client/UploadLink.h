#ifndef GFX_BACKEND_REMOTE_CLIENT_UPLOAD_LINK_H
#define GFX_BACKEND_REMOTE_CLIENT_UPLOAD_LINK_H

#include "Connection.h"
#include "Link.h"

#include "link/Link.h"
#include "link/Plan.h"

#include "../codec/EncodingSource.h"

#include <gfx/gfx.h>

#include <memory>

namespace gfx::backend::remote::client {

// A link whose destination is remote: this side reads and encodes, the server decodes and writes
class UploadLink : public Link {
public:
    static GfxResult create(const gfx::link::LinkInfo& info, std::unique_ptr<gfx::link::Link>& outLink);

    // Returns once the bytes are sent
    GfxResult transfer(const GfxDeviceLinkTransferDescriptor& descriptor) override;

private:
    UploadLink(Connection& connection, const gfx::link::ReadStep& read);

    const gfx::link::ReadStep m_read;
    std::unique_ptr<codec::EncodingSource> m_source;
};

} // namespace gfx::backend::remote::client

#endif // GFX_BACKEND_REMOTE_CLIENT_UPLOAD_LINK_H
