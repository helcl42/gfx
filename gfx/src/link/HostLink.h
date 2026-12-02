#ifndef GFX_LINK_HOST_LINK_H
#define GFX_LINK_HOST_LINK_H

#include "link/Destination.h"
#include "link/Link.h"
#include "link/Source.h"

#include <gfx/gfx.h>

#include <memory>

namespace gfx::link {

// A link through host memory, using only the public API
class HostLink : public Link {
public:
    static GfxResult create(const LinkInfo& info, std::unique_ptr<Link>& outLink);

    GfxResult transfer(const GfxDeviceLinkTransferDescriptor& descriptor) override;

private:
    explicit HostLink(const Step& read);

    const Step m_read;
    std::unique_ptr<Source> m_source;
    std::unique_ptr<Destination> m_destination;
};

} // namespace gfx::link

#endif // GFX_LINK_HOST_LINK_H
