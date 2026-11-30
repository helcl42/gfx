#ifndef GFX_BACKEND_REMOTE_CODEC_JPEG_H
#define GFX_BACKEND_REMOTE_CODEC_JPEG_H

#include "FrameCodec.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace gfx::backend::remote::codec {

// JPEG carries 8-bit RGBA and BGRA images whose rows fit in the layout's bytes; alpha stays behind and decodes opaque
bool isJpegImage(const FrameLayout& layout);

// Each frame compressed on its own, losing some detail: a fraction of delta-LZ4's bandwidth once the picture moves
class JpegEncoder : public FrameEncoder {
public:
    explicit JpegEncoder(const FrameLayout& layout);

    std::span<const uint8_t> encode(const uint8_t* pixels) override;

private:
    FrameLayout m_layout;
    int m_pixelFormat;
    std::unique_ptr<void, void (*)(void*)> m_handle;
    std::vector<uint8_t> m_jpeg;
};

class JpegDecoder : public FrameDecoder {
public:
    explicit JpegDecoder(const FrameLayout& layout);

    bool decode(const uint8_t* bytes, size_t size, uint8_t* pixels) override;

private:
    FrameLayout m_layout;
    int m_pixelFormat;
    std::unique_ptr<void, void (*)(void*)> m_handle;
};

} // namespace gfx::backend::remote::codec

#endif // GFX_BACKEND_REMOTE_CODEC_JPEG_H
