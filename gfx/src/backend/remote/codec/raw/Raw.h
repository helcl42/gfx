#ifndef GFX_BACKEND_REMOTE_CODEC_RAW_RAW_H
#define GFX_BACKEND_REMOTE_CODEC_RAW_RAW_H

#include "../IDecoder.h"
#include "../IEncoder.h"
#include "../Layout.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace gfx::backend::remote::codec::raw {

// The bytes as they are: the reference the other encodings are measured against
class Encoder : public IEncoder {
public:
    explicit Encoder(const Layout& layout);

    std::span<const uint8_t> encode(const uint8_t* data) override;

private:
    size_t m_size;
};

class Decoder : public IDecoder {
public:
    explicit Decoder(const Layout& layout);

    std::span<const uint8_t> decode(std::span<const uint8_t> encoded) override;

private:
    std::vector<uint8_t> m_bytes;
};

} // namespace gfx::backend::remote::codec::raw

#endif // GFX_BACKEND_REMOTE_CODEC_RAW_RAW_H
