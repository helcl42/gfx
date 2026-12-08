#ifndef GFX_BACKEND_REMOTE_CODEC_JPEG_BROWSER_JPEG_H
#define GFX_BACKEND_REMOTE_CODEC_JPEG_BROWSER_JPEG_H

#include "../IDecoder.h"
#include "../IEncoder.h"
#include "../Layout.h"

#include <cstdint>
#include <span>
#include <vector>

namespace gfx::backend::remote::codec::jpeg {

// Whether the browser's WebCodecs decode JPEG to RGBA and BGRA
bool browserDecodes();

// Decodes natively through WebCodecs, about twice as fast as libjpeg-turbo built for WebAssembly
class BrowserDecoder : public IDecoder {
public:
    explicit BrowserDecoder(const Layout& layout);

    std::span<const uint8_t> decode(std::span<const uint8_t> encoded) override;

private:
    Layout m_layout;
    bool m_bgra;
    std::vector<uint8_t> m_bytes;
};

} // namespace gfx::backend::remote::codec::jpeg

#endif // GFX_BACKEND_REMOTE_CODEC_JPEG_BROWSER_JPEG_H
