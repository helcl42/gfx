#include "Layout.h"

#include "util/Utils.h"

namespace gfx::backend::remote::codec {

Layout swapchainLayout(GfxExtent2D extent, GfxFormat format)
{
    const auto bytesPerRow = static_cast<uint32_t>(util::alignUp(uint64_t{ extent.width } * gfxGetFormatBytesPerPixel(format), 256));
    return { bytesPerRow * extent.height, extent.width, extent.height, bytesPerRow, format };
}

} // namespace gfx::backend::remote::codec
