#ifndef GFX_BACKEND_REMOTE_CLIENT_LINKS_LINK_H
#define GFX_BACKEND_REMOTE_CLIENT_LINKS_LINK_H

#include "../wire/Connection.h"

#include "link/Link.h"

#include "../../codec/Encoding.h"
#include "../../codec/Layout.h"

#include <gfx/gfx.h>

#include <cstdint>

namespace gfx::backend::remote::client::links {

// A device link with one remote side, which the server runs; the bytes travel encoded
class Link : public gfx::link::Link {
public:
    Link(const Link&) = delete;
    Link& operator=(const Link&) = delete;
    ~Link() override;

protected:
    Link(wire::Connection& connection, const gfx::link::LinkInfo& info);

    // What both ends know of the bytes; false for an encoding this build lacks or a size over 4 GiB
    static bool describe(const gfx::link::LinkInfo& info, codec::Encoding& outEncoding, codec::Layout& outLayout);

    wire::Connection& m_connection;
    const uint64_t m_id;
};

} // namespace gfx::backend::remote::client::links

#endif // GFX_BACKEND_REMOTE_CLIENT_LINKS_LINK_H
