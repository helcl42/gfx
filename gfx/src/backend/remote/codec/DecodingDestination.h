#ifndef GFX_BACKEND_REMOTE_CODEC_DECODING_DESTINATION_H
#define GFX_BACKEND_REMOTE_CODEC_DECODING_DESTINATION_H

#include "Encoding.h"
#include "IDecoder.h"
#include "Layout.h"

#include "link/Destination.h"
#include "link/Link.h"
#include "link/Plan.h"

#include <gfx/gfx.h>

#include <cstdint>
#include <memory>
#include <span>

namespace gfx::backend::remote::codec {

// A link's destination side whose bytes arrive encoded
class DecodingDestination {
public:
    static GfxResult create(const gfx::link::Side& side, Encoding encoding, const Layout& layout, uint32_t uploadCount, std::unique_ptr<DecodingDestination>& outDestination);

    // INVALID_ARGUMENT for bytes that do not decode
    GfxResult write(std::span<const uint8_t> encoded, const gfx::link::Region& region, const gfx::link::Semaphores& waits, const gfx::link::Semaphores& signals, GfxFence fence);

private:
    DecodingDestination() = default;

    std::unique_ptr<IDecoder> m_decoder;
    std::unique_ptr<gfx::link::Destination> m_destination;
};

} // namespace gfx::backend::remote::codec

#endif // GFX_BACKEND_REMOTE_CODEC_DECODING_DESTINATION_H
