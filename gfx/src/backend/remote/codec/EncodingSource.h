#ifndef GFX_BACKEND_REMOTE_CODEC_ENCODING_SOURCE_H
#define GFX_BACKEND_REMOTE_CODEC_ENCODING_SOURCE_H

#include "Encoding.h"
#include "IEncoder.h"
#include "Layout.h"

#include "link/Link.h"
#include "link/Plan.h"
#include "link/Source.h"

#include <gfx/gfx.h>

#include <cstdint>
#include <memory>
#include <span>

namespace gfx::backend::remote::codec {

// A link's source side whose bytes leave encoded
class EncodingSource {
public:
    static GfxResult create(const gfx::link::Side& side, Encoding encoding, const Layout& layout, uint32_t readbackCount, std::unique_ptr<EncodingSource>& outSource);

    // Copies the region into the next readback buffer; fails while that one is unreleased
    GfxResult read(const gfx::link::Region& region, const gfx::link::Semaphores& waits, uint32_t& outReadback);
    GfxFence fence(uint32_t readback) const;
    // Once the fence signals; the bytes stay valid until the next encode or the readback's release
    GfxResult encode(uint32_t readback, std::span<const uint8_t>& outEncoded);
    GfxResult release(uint32_t readback);

private:
    EncodingSource() = default;

    std::unique_ptr<IEncoder> m_encoder;
    std::unique_ptr<gfx::link::Source> m_source;
};

} // namespace gfx::backend::remote::codec

#endif // GFX_BACKEND_REMOTE_CODEC_ENCODING_SOURCE_H
