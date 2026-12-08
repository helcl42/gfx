#include "DecodingDestination.h"

#include "CodecFactory.h"

#include <utility>

namespace gfx::backend::remote::codec {

GfxResult DecodingDestination::create(const gfx::link::Side& side, Encoding encoding, const Layout& layout, uint32_t uploadCount, std::unique_ptr<DecodingDestination>& outDestination)
{
    std::unique_ptr<DecodingDestination> destination(new DecodingDestination());
    destination->m_decoder = createDecoder(encoding, layout);
    if (!destination->m_decoder) {
        return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
    }
    const GfxResult result = gfx::link::Destination::create(side, layout.size, uploadCount, destination->m_destination);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    outDestination = std::move(destination);
    return GFX_RESULT_SUCCESS;
}

GfxResult DecodingDestination::write(std::span<const uint8_t> encoded, const gfx::link::Region& region, const gfx::link::Semaphores& waits, const gfx::link::Semaphores& signals, GfxFence fence)
{
    const std::span<const uint8_t> bytes = m_decoder->decode(encoded);
    if (bytes.empty()) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return m_destination->write(bytes.data(), region, waits, signals, fence);
}

} // namespace gfx::backend::remote::codec
