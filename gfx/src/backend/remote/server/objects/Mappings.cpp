#include "Mappings.h"

#include "../session/Dispatch.h"

#include <algorithm>
#include <cstring>

namespace gfx::backend::remote::server::objects {

Mappings::Mappings(ObjectTable& objects)
    : m_objects(objects)
{
}

GfxResult Mappings::map(uint64_t id, uint64_t offset, uint64_t size, protocol::MappedRange* outRange)
{
    void* data = nullptr;
    const GfxResult result = gfxBufferMap(m_objects.get<GfxBuffer>(id), offset, size, &data);
    if (result == GFX_RESULT_SUCCESS) {
        m_mappings[id] = { static_cast<uint8_t*>(data), offset, size };
        *outRange = { data, size };
    }
    return result;
}

GfxResult Mappings::unmap(uint64_t id, protocol::Bytes contents)
{
    const auto it = m_mappings.find(id);
    if (it != m_mappings.end()) {
        if (contents.data) {
            std::memcpy(it->second.data, contents.data, std::min(contents.size, it->second.size));
        }
        m_mappings.erase(it);
    }
    return gfxBufferUnmap(m_objects.get<GfxBuffer>(id));
}

GfxResult Mappings::flush(uint64_t id, uint64_t offset, protocol::Bytes contents)
{
    const auto it = m_mappings.find(id);
    if (it == m_mappings.end() || offset < it->second.offset || offset - it->second.offset + contents.size > it->second.size) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    if (contents.data) {
        std::memcpy(it->second.data + (offset - it->second.offset), contents.data, contents.size);
    }
    return gfxBufferFlushMappedRange(m_objects.get<GfxBuffer>(id), offset, contents.size);
}

GfxResult Mappings::invalidate(uint64_t id, uint64_t offset, uint64_t size, protocol::MappedRange* outRange)
{
    const auto it = m_mappings.find(id);
    if (it == m_mappings.end() || offset < it->second.offset || offset - it->second.offset + size > it->second.size) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    const GfxResult result = gfxBufferInvalidateMappedRange(m_objects.get<GfxBuffer>(id), offset, size);
    *outRange = { it->second.data + (offset - it->second.offset), size };
    return result;
}

GfxResult Mappings::destroy(uint64_t id)
{
    m_mappings.erase(id);
    return session::destroy<GfxBuffer>(m_objects, id);
}

} // namespace gfx::backend::remote::server::objects
