#ifndef GFX_BACKEND_REMOTE_CODEC_JPEG_JPEG_H
#define GFX_BACKEND_REMOTE_CODEC_JPEG_JPEG_H

#include "../IDecoder.h"
#include "../IEncoder.h"
#include "../Layout.h"

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace gfx::backend::remote::codec::jpeg {

// JPEG carries 8-bit RGBA and BGRA images whose rows fit in the layout's bytes; alpha stays behind and decodes opaque
bool isImage(const Layout& layout);

// Each image compressed on its own, losing some detail: a fraction of delta-LZ4's bandwidth once the picture moves
class Encoder : public IEncoder {
public:
    explicit Encoder(const Layout& layout);

    std::span<const uint8_t> encode(const uint8_t* data) override;

private:
    Layout m_layout;
    int m_pixelFormat;
    std::unique_ptr<void, void (*)(void*)> m_handle;
    std::vector<uint8_t> m_jpeg;
};

class Decoder : public IDecoder {
public:
    explicit Decoder(const Layout& layout);

    std::span<const uint8_t> decode(std::span<const uint8_t> encoded) override;

private:
    Layout m_layout;
    int m_pixelFormat;
    std::unique_ptr<void, void (*)(void*)> m_handle;
    std::vector<uint8_t> m_bytes;
};

} // namespace gfx::backend::remote::codec::jpeg

#endif // GFX_BACKEND_REMOTE_CODEC_JPEG_JPEG_H
