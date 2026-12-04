#ifndef GFX_BACKEND_REMOTE_CODEC_BROWSER_JPEG_H
#define GFX_BACKEND_REMOTE_CODEC_BROWSER_JPEG_H

#include "Codec.h"

#include <cstdint>
#include <span>
#include <vector>

namespace gfx::backend::remote::codec {

// Whether the browser's WebCodecs decode JPEG to RGBA and BGRA
bool browserDecodesJpeg();

// Decodes natively through WebCodecs, about twice as fast as libjpeg-turbo built for WebAssembly
class BrowserJpegDecoder : public Decoder {
public:
    explicit BrowserJpegDecoder(const Layout& layout);

    std::span<const uint8_t> decode(std::span<const uint8_t> encoded) override;

private:
    Layout m_layout;
    bool m_bgra;
    std::vector<uint8_t> m_bytes;
};

} // namespace gfx::backend::remote::codec

#endif // GFX_BACKEND_REMOTE_CODEC_BROWSER_JPEG_H
