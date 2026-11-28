#include "link/Destination.h"

#include "link/Staging.h"

#include <cstring>

namespace gfx::link {

Destination::Destination(const Side& side, const Step& step, uint64_t size)
    : m_side(side)
    , m_step(step)
    , m_size(size)
{
}

GfxResult Destination::create(const Side& side, const Step& step, uint64_t size, uint32_t uploadCount, std::unique_ptr<Destination>& outDestination)
{
    std::unique_ptr<Destination> destination(new Destination(side, step, size));
    destination->m_uploads.resize(uploadCount);
    GfxResult result = GFX_RESULT_SUCCESS;
    for (Upload& upload : destination->m_uploads) {
        if (result == GFX_RESULT_SUCCESS) {
            result = createStaging(side.device, size, GFX_BUFFER_USAGE_MAP_WRITE | GFX_BUFFER_USAGE_COPY_SRC, GFX_MEMORY_PROPERTY_HOST_VISIBLE | GFX_MEMORY_PROPERTY_HOST_COHERENT, upload.buffer);
        }
        if (result == GFX_RESULT_SUCCESS) {
            result = createEncoder(side, upload.encoder);
        }
        if (result == GFX_RESULT_SUCCESS) {
            result = createFence(side.device, upload.fence);
        }
    }
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    outDestination = std::move(destination);
    return GFX_RESULT_SUCCESS;
}

Destination::~Destination()
{
    for (const Upload& upload : m_uploads) {
        if (upload.copying) {
            gfxFenceWait(upload.fence, GFX_TIMEOUT_INFINITE);
        }
        if (upload.fence) {
            gfxFenceDestroy(upload.fence);
        }
        if (upload.encoder) {
            gfxCommandEncoderDestroy(upload.encoder);
        }
        if (upload.buffer) {
            gfxBufferDestroy(upload.buffer);
        }
    }
}

GfxResult Destination::write(const uint8_t* bytes, const Semaphores& waits, const Semaphores& signals, GfxFence fence)
{
    Upload& upload = m_uploads[m_next];
    GfxResult result = GFX_RESULT_SUCCESS;
    if (upload.copying) {
        result = waitAndReset(upload.fence);
        if (result != GFX_RESULT_SUCCESS) {
            return result;
        }
        upload.copying = false;
    }

    void* mapped = nullptr;
    result = gfxBufferMap(upload.buffer, 0, stagingSize(m_size), &mapped);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    std::memcpy(mapped, bytes, m_size);
    result = gfxBufferUnmap(upload.buffer);

    if (result == GFX_RESULT_SUCCESS) {
        result = gfxCommandEncoderBegin(upload.encoder);
    }
    if (result == GFX_RESULT_SUCCESS) {
        result = record(upload.encoder, m_step, upload.buffer);
    }
    if (result == GFX_RESULT_SUCCESS) {
        result = gfxCommandEncoderEnd(upload.encoder);
    }
    if (result == GFX_RESULT_SUCCESS) {
        result = submit(m_side.queue, upload.encoder, waits, signals, upload.fence);
    }
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    upload.copying = true;
    m_next = (m_next + 1) % static_cast<uint32_t>(m_uploads.size());
    // A fence covers all earlier submissions
    return fence ? submit(m_side.queue, nullptr, {}, {}, fence) : GFX_RESULT_SUCCESS;
}

} // namespace gfx::link
