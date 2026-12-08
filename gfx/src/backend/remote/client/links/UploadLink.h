#ifndef GFX_BACKEND_REMOTE_CLIENT_LINKS_UPLOAD_LINK_H
#define GFX_BACKEND_REMOTE_CLIENT_LINKS_UPLOAD_LINK_H

#include "../wire/Connection.h"
#include "Link.h"

#include "link/Link.h"
#include "link/Plan.h"

#include "../../codec/EncodingSource.h"

#include <gfx/gfx.h>

#include <memory>

namespace gfx::backend::remote::client::links {

// A link whose destination is remote: this side reads and encodes, the server decodes and writes
class UploadLink : public Link {
public:
    static GfxResult create(const gfx::link::LinkInfo& info, std::unique_ptr<gfx::link::Link>& outLink);

private:
    UploadLink(wire::Connection& connection, const gfx::link::LinkInfo& info);

    // Returns once the bytes are sent
    GfxResult run(const gfx::link::Transfer& transfer) override;

    std::unique_ptr<codec::EncodingSource> m_source;
};

} // namespace gfx::backend::remote::client::links

#endif // GFX_BACKEND_REMOTE_CLIENT_LINKS_UPLOAD_LINK_H
