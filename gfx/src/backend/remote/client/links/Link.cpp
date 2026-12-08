#include "Link.h"

#include "../Calls.h"

#include <limits>

namespace gfx::backend::remote::client::links {

Link::Link(wire::Connection& connection, const gfx::link::LinkInfo& info)
    : gfx::link::Link(info)
    , m_connection(connection)
    , m_id(wire::Connection::newId())
{
}

Link::~Link()
{
    post<protocol::Command::DeviceLinkDestroy>(m_connection, m_id);
}

bool Link::describe(const gfx::link::LinkInfo& info, codec::Encoding& outEncoding, codec::Layout& outLayout)
{
    if (!codec::toEncoding(info.encoding, outEncoding) || info.plan.size > std::numeric_limits<uint32_t>::max()) {
        return false;
    }
    const gfx::link::Image& image = info.plan.image;
    outLayout = { static_cast<uint32_t>(info.plan.size), image.width, image.height, image.bytesPerRow, image.format };
    return true;
}

} // namespace gfx::backend::remote::client::links
