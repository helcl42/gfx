#include "EncodingSource.h"

#include "CodecFactory.h"

#include <utility>

namespace gfx::backend::remote::codec {

GfxResult EncodingSource::create(const gfx::link::Side& side, Encoding encoding, const Layout& layout, uint32_t readbackCount, std::unique_ptr<EncodingSource>& outSource)
{
    std::unique_ptr<EncodingSource> source(new EncodingSource());
    source->m_encoder = createEncoder(encoding, layout);
    if (!source->m_encoder) {
        return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
    }
    const GfxResult result = gfx::link::Source::create(side, layout.size, readbackCount, source->m_source);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    outSource = std::move(source);
    return GFX_RESULT_SUCCESS;
}

GfxResult EncodingSource::read(const gfx::link::Region& region, const gfx::link::Semaphores& waits, uint32_t& outReadback)
{
    return m_source->read(region, waits, outReadback);
}

GfxFence EncodingSource::fence(uint32_t readback) const
{
    return m_source->fence(readback);
}

GfxResult EncodingSource::encode(uint32_t readback, std::span<const uint8_t>& outEncoded)
{
    const uint8_t* bytes = nullptr;
    const GfxResult result = m_source->map(readback, bytes);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    outEncoded = m_encoder->encode(bytes);
    if (outEncoded.empty()) {
        return GFX_RESULT_ERROR_UNKNOWN;
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult EncodingSource::release(uint32_t readback)
{
    return m_source->release(readback);
}

} // namespace gfx::backend::remote::codec
