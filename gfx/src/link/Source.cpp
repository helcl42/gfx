#include "link/Source.h"

#include "link/Staging.h"

namespace gfx::link {

Source::Source(const Side& side, uint64_t size)
    : m_side(side)
    , m_size(size)
{
}

GfxResult Source::create(const Side& side, uint64_t size, uint32_t readbackCount, std::unique_ptr<Source>& outSource)
{
    std::unique_ptr<Source> source(new Source(side, size));
    source->m_readbacks.resize(readbackCount);
    for (Readback& readback : source->m_readbacks) {
        GfxResult result = createStaging(side.device, size, GFX_BUFFER_USAGE_MAP_READ | GFX_BUFFER_USAGE_COPY_DST, GFX_MEMORY_PROPERTY_HOST_VISIBLE | GFX_MEMORY_PROPERTY_HOST_COHERENT | GFX_MEMORY_PROPERTY_HOST_CACHED, readback.buffer);
        if (result != GFX_RESULT_SUCCESS) {
            return result;
        }
        result = createEncoder(side, readback.encoder);
        if (result != GFX_RESULT_SUCCESS) {
            return result;
        }
        result = createFence(side.device, readback.fence);
        if (result != GFX_RESULT_SUCCESS) {
            return result;
        }
    }
    outSource = std::move(source);
    return GFX_RESULT_SUCCESS;
}

Source::~Source()
{
    for (const Readback& readback : m_readbacks) {
        if (readback.mapped) {
            gfxBufferUnmap(readback.buffer);
        }
        if (readback.reading) {
            gfxFenceWait(readback.fence, GFX_TIMEOUT_INFINITE);
        }
        if (readback.fence) {
            gfxFenceDestroy(readback.fence);
        }
        if (readback.encoder) {
            gfxCommandEncoderDestroy(readback.encoder);
        }
        if (readback.buffer) {
            gfxBufferDestroy(readback.buffer);
        }
    }
}

GfxResult Source::read(const Region& region, const Semaphores& waits, uint32_t& outReadback)
{
    Readback& readback = m_readbacks[m_next];
    if (readback.reading) {
        return GFX_RESULT_ERROR_UNKNOWN;
    }

    GfxResult result = gfxCommandEncoderBegin(readback.encoder);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    result = recordRead(readback.encoder, region, readback.buffer);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    GfxBufferBarrier toHost{};
    toHost.buffer = readback.buffer;
    toHost.srcStageMask = GFX_PIPELINE_STAGE_TRANSFER;
    toHost.dstStageMask = GFX_PIPELINE_STAGE_HOST;
    toHost.srcAccessMask = GFX_ACCESS_TRANSFER_WRITE;
    toHost.dstAccessMask = GFX_ACCESS_HOST_READ;
    toHost.size = GFX_WHOLE_SIZE;
    toHost.srcQueueFamilyIndex = GFX_QUEUE_FAMILY_IGNORED;
    toHost.dstQueueFamilyIndex = GFX_QUEUE_FAMILY_IGNORED;
    GfxPipelineBarrierDescriptor barrier{};
    barrier.sType = GFX_STRUCTURE_TYPE_PIPELINE_BARRIER_DESCRIPTOR;
    barrier.bufferBarriers = &toHost;
    barrier.bufferBarrierCount = 1;
    result = gfxCommandEncoderPipelineBarrier(readback.encoder, &barrier);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    result = gfxCommandEncoderEnd(readback.encoder);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    result = submit(m_side.queue, readback.encoder, waits, {}, readback.fence);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    readback.reading = true;
    outReadback = m_next;
    m_next = (m_next + 1) % static_cast<uint32_t>(m_readbacks.size());
    return GFX_RESULT_SUCCESS;
}

GfxFence Source::fence(uint32_t readback) const
{
    return m_readbacks[readback].fence;
}

GfxResult Source::map(uint32_t readback, const uint8_t*& outBytes)
{
    Readback& slot = m_readbacks[readback];
    void* bytes = nullptr;
    const GfxResult result = gfxBufferMap(slot.buffer, 0, stagingSize(m_size), &bytes);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    slot.mapped = true;
    outBytes = static_cast<const uint8_t*>(bytes);
    return GFX_RESULT_SUCCESS;
}

GfxResult Source::release(uint32_t readback)
{
    Readback& slot = m_readbacks[readback];
    GfxResult result = GFX_RESULT_SUCCESS;
    if (slot.mapped) {
        result = gfxBufferUnmap(slot.buffer);
        slot.mapped = false;
    }
    if (slot.reading) {
        const GfxResult reset = gfxFenceReset(slot.fence);
        result = result == GFX_RESULT_SUCCESS ? reset : result;
        slot.reading = false;
    }
    return result;
}

} // namespace gfx::link
