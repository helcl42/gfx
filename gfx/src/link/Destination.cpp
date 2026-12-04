#include "link/Destination.h"

#include "link/Staging.h"

#include "backend/Manager.h"

#include <cstring>
#include <vector>

namespace gfx::link {

namespace {

    GfxResult submitCopy(const Side& side, GfxCommandEncoder encoder, GfxBuffer upload, const Region& region, const Semaphores& waits, const Semaphores& signals, GfxFence uploadFence)
    {
        GfxResult result = gfxCommandEncoderBegin(encoder);
        if (result != GFX_RESULT_SUCCESS) {
            return result;
        }
        result = recordWrite(encoder, region, upload);
        if (result != GFX_RESULT_SUCCESS) {
            return result;
        }
        result = gfxCommandEncoderEnd(encoder);
        if (result != GFX_RESULT_SUCCESS) {
            return result;
        }
        return submit(side.queue, encoder, waits, signals, uploadFence);
    }

    // A fence covers all earlier submissions
    GfxResult signal(const Side& side, GfxFence fence)
    {
        if (!fence) {
            return GFX_RESULT_SUCCESS;
        }
        return submit(side.queue, nullptr, {}, {}, fence);
    }

    class MapWriteDestination : public Destination {
    public:
        static GfxResult create(const Side& side, const Region& region, uint64_t size, uint32_t uploadCount, std::unique_ptr<Destination>& outDestination)
        {
            std::unique_ptr<MapWriteDestination> destination(new MapWriteDestination(side, region, size));
            destination->m_uploads.resize(uploadCount);
            for (Upload& upload : destination->m_uploads) {
                GfxResult result = createStaging(side.device, size, GFX_BUFFER_USAGE_MAP_WRITE | GFX_BUFFER_USAGE_COPY_SRC, GFX_MEMORY_PROPERTY_HOST_VISIBLE | GFX_MEMORY_PROPERTY_HOST_COHERENT, upload.buffer);
                if (result != GFX_RESULT_SUCCESS) {
                    return result;
                }
                result = createEncoder(side, upload.encoder);
                if (result != GFX_RESULT_SUCCESS) {
                    return result;
                }
                result = createFence(side.device, upload.fence);
                if (result != GFX_RESULT_SUCCESS) {
                    return result;
                }
            }
            outDestination = std::move(destination);
            return GFX_RESULT_SUCCESS;
        }

        ~MapWriteDestination() override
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

        GfxResult write(const uint8_t* bytes, const Semaphores& waits, const Semaphores& signals, GfxFence fence) override
        {
            Upload& upload = m_uploads[m_next];
            GfxResult result = fill(upload, bytes);
            if (result != GFX_RESULT_SUCCESS) {
                return result;
            }
            result = submitCopy(m_side, upload.encoder, upload.buffer, m_region, waits, signals, upload.fence);
            if (result != GFX_RESULT_SUCCESS) {
                return result;
            }
            upload.copying = true;
            m_next = (m_next + 1) % static_cast<uint32_t>(m_uploads.size());
            return signal(m_side, fence);
        }

    private:
        struct Upload {
            GfxBuffer buffer{};
            GfxCommandEncoder encoder{};
            GfxFence fence{};
            bool copying{};
        };

        MapWriteDestination(const Side& side, const Region& region, uint64_t size)
            : m_side(side)
            , m_region(region)
            , m_size(size)
        {
        }

        // Once the GPU has copied the upload's last bytes out
        GfxResult fill(Upload& upload, const uint8_t* bytes)
        {
            if (upload.copying) {
                const GfxResult waited = waitAndReset(upload.fence);
                if (waited != GFX_RESULT_SUCCESS) {
                    return waited;
                }
                upload.copying = false;
            }
            void* mapped = nullptr;
            const GfxResult result = gfxBufferMap(upload.buffer, 0, stagingSize(m_size), &mapped);
            if (result != GFX_RESULT_SUCCESS) {
                return result;
            }
            std::memcpy(mapped, bytes, m_size);
            return gfxBufferUnmap(upload.buffer);
        }

        Side m_side;
        Region m_region;
        uint64_t m_size;
        std::vector<Upload> m_uploads;
        uint32_t m_next{};
    };

    class QueueWriteDestination : public Destination {
    public:
        static GfxResult create(const Side& side, const Region& region, uint64_t size, std::unique_ptr<Destination>& outDestination)
        {
            std::unique_ptr<QueueWriteDestination> destination(new QueueWriteDestination(side, region, size));
            GfxResult result = createStaging(side.device, size, GFX_BUFFER_USAGE_COPY_DST | GFX_BUFFER_USAGE_COPY_SRC, GFX_MEMORY_PROPERTY_DEVICE_LOCAL, destination->m_upload);
            if (result != GFX_RESULT_SUCCESS) {
                return result;
            }
            result = createEncoder(side, destination->m_encoder);
            if (result != GFX_RESULT_SUCCESS) {
                return result;
            }
            outDestination = std::move(destination);
            return GFX_RESULT_SUCCESS;
        }

        ~QueueWriteDestination() override
        {
            if (m_encoder) {
                gfxCommandEncoderDestroy(m_encoder);
            }
            if (m_upload) {
                gfxBufferDestroy(m_upload);
            }
        }

        GfxResult write(const uint8_t* bytes, const Semaphores& waits, const Semaphores& signals, GfxFence fence) override
        {
            GfxResult result = fill(bytes);
            if (result != GFX_RESULT_SUCCESS) {
                return result;
            }
            result = submitCopy(m_side, m_encoder, m_upload, m_region, waits, signals, nullptr);
            if (result != GFX_RESULT_SUCCESS) {
                return result;
            }
            return signal(m_side, fence);
        }

    private:
        QueueWriteDestination(const Side& side, const Region& region, uint64_t size)
            : m_side(side)
            , m_region(region)
            , m_size(size)
        {
        }

        // A queue writes whole 4-byte words: the bytes' tail goes padded
        GfxResult fill(const uint8_t* bytes) const
        {
            const uint64_t whole = m_size - m_size % 4;
            if (whole > 0) {
                const GfxResult result = gfxQueueWriteBuffer(m_side.queue, m_upload, 0, bytes, whole);
                if (result != GFX_RESULT_SUCCESS) {
                    return result;
                }
            }
            if (whole == m_size) {
                return GFX_RESULT_SUCCESS;
            }
            uint8_t tail[4]{};
            std::memcpy(tail, bytes + whole, m_size - whole);
            return gfxQueueWriteBuffer(m_side.queue, m_upload, whole, tail, sizeof(tail));
        }

        Side m_side;
        Region m_region;
        uint64_t m_size;
        GfxBuffer m_upload{};
        GfxCommandEncoder m_encoder{};
    };

} // namespace

GfxResult Destination::create(const Side& side, const Region& region, uint64_t size, uint32_t uploadCount, std::unique_ptr<Destination>& outDestination)
{
    if (gfx::backend::BackendManager::instance().getBackendType(side.device) == GFX_BACKEND_WEBGPU) {
        return QueueWriteDestination::create(side, region, size, outDestination);
    }
    return MapWriteDestination::create(side, region, size, uploadCount, outDestination);
}

} // namespace gfx::link
