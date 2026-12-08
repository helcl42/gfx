#ifndef GFX_BACKEND_REMOTE_CODEC_LAYOUT_H
#define GFX_BACKEND_REMOTE_CODEC_LAYOUT_H

#include <gfx/gfx.h>

#include <cstdint>
#include <tuple>

namespace gfx::backend::remote::codec {

// What both ends know of the bytes they encode and decode: how many, and the image they hold
struct Layout {
    uint32_t size;
    uint32_t width;
    uint32_t height;
    uint32_t bytesPerRow;
    GfxFormat format; // UNDEFINED for bytes that hold no image
};

inline auto fields(Layout& v) { return std::tie(v.size, v.width, v.height, v.bytesPerRow, v.format); }

// A swapchain's frames, rows padded for the server's texture-to-buffer copy
Layout swapchainLayout(GfxExtent2D extent, GfxFormat format);

} // namespace gfx::backend::remote::codec

#endif // GFX_BACKEND_REMOTE_CODEC_LAYOUT_H
