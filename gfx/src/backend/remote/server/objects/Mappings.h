#ifndef GFX_BACKEND_REMOTE_SERVER_OBJECTS_MAPPINGS_H
#define GFX_BACKEND_REMOTE_SERVER_OBJECTS_MAPPINGS_H

#include "ObjectTable.h"

#include "../../protocol/Serialization.h"
#include "../../protocol/Signatures.h"

#include <gfx/gfx.h>

#include <cstdint>
#include <unordered_map>

namespace gfx::backend::remote::server::objects {

// The buffers the client mapped: their contents go to it at a map and come back at an unmap or a flush
class Mappings {
public:
    explicit Mappings(ObjectTable& objects);

    GfxResult map(uint64_t id, uint64_t offset, uint64_t size, protocol::MappedRange* outRange);
    // The client's copy replaces the mapping's contents
    GfxResult unmap(uint64_t id, protocol::Bytes contents);
    GfxResult flush(uint64_t id, uint64_t offset, protocol::Bytes contents);
    GfxResult invalidate(uint64_t id, uint64_t offset, uint64_t size, protocol::MappedRange* outRange);
    // Drops the buffer's mapping with it
    GfxResult destroy(uint64_t id);

private:
    struct Mapping {
        uint8_t* data;
        uint64_t offset;
        uint64_t size;
    };

    ObjectTable& m_objects;
    std::unordered_map<uint64_t, Mapping> m_mappings;
};

} // namespace gfx::backend::remote::server::objects

#endif // GFX_BACKEND_REMOTE_SERVER_OBJECTS_MAPPINGS_H
