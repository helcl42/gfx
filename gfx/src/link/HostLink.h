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

private:
    explicit HostLink(const LinkInfo& info);

    GfxResult run(const Transfer& transfer) override;

    // Once the readback's read finishes, writes its bytes to the transfer's region
    GfxResult write(uint32_t readback, const Transfer& transfer);

    std::unique_ptr<Source> m_source;
    std::unique_ptr<Destination> m_destination;
};

} // namespace gfx::link

#endif // GFX_LINK_HOST_LINK_H
