#ifndef GFX_BACKEND_REMOTE_SERVER_DECODER_H
#define GFX_BACKEND_REMOTE_SERVER_DECODER_H

#include "ObjectTable.h"
#include "backend/remote/protocol/Serialization.h"
#include "backend/remote/protocol/Wire.h"

#include <cstring>

namespace gfx::backend::remote::server {

// The reading Archive of Serialization.h: pointers land in the arena, handles are looked up by id
class Decoder {
public:
    Decoder(protocol::Reader& reader, protocol::Arena& arena, const ObjectTable& objects)
        : m_reader(reader)
        , m_arena(arena)
        , m_objects(objects)
    {
    }

    template <typename T>
    void value(T& value)
    {
        m_reader.value(value);
    }

    template <typename H>
    void handle(H& handle)
    {
        const auto id = m_reader.value<uint64_t>();
        handle = m_objects.get<H>(id);
        m_unknown = m_unknown || (id != 0 && !handle);
    }

    // Whether a handle named an object this connection does not have, such as one of another connection
    bool unknown() const
    {
        return m_unknown;
    }

    void string(const char*& text)
    {
        const auto length = m_reader.value<uint32_t>();
        if (length == protocol::NULL_STRING) {
            text = nullptr;
            return;
        }
        const uint8_t* bytes = m_reader.view(length);
        if (!m_reader.ok()) {
            text = nullptr;
            return;
        }
        char* copy = m_arena.make<char>(length + 1);
        std::memcpy(copy, bytes, length);
        text = copy;
    }

    void blob(const void*& data, size_t& size)
    {
        if (!present(data)) {
            return;
        }
        const auto length = m_reader.value<uint64_t>();
        const uint8_t* bytes = m_reader.view(length);
        if (!m_reader.ok()) {
            data = nullptr;
            size = 0;
            return;
        }
        char* copy = m_arena.make<char>(length + 1);
        std::memcpy(copy, bytes, length);
        data = copy;
        size = length;
    }

    template <typename T>
    void values(const T*& items, uint32_t& count)
    {
        if (!present(items)) {
            return;
        }
        count = readCount();
        T* storage = m_arena.make<T>(count);
        for (uint32_t i = 0; i < count; ++i) {
            m_reader.value(storage[i]);
        }
        items = storage;
    }

    template <typename T>
    void optionalValues(const T*& items, uint32_t count)
    {
        if (!m_reader.value<bool>()) {
            items = nullptr;
            return;
        }
        if (count > m_reader.remaining()) {
            m_reader.fail();
            items = nullptr;
            return;
        }
        T* storage = m_arena.make<T>(count);
        for (uint32_t i = 0; i < count; ++i) {
            m_reader.value(storage[i]);
        }
        items = storage;
    }

    template <typename H>
    void handles(const H*& items, uint32_t& count)
    {
        if (!present(items)) {
            return;
        }
        count = readCount();
        H* storage = m_arena.make<H>(count);
        for (uint32_t i = 0; i < count; ++i) {
            handle(storage[i]);
        }
        items = storage;
    }

    void strings(const char**& items, uint32_t& count)
    {
        if (!present(items)) {
            return;
        }
        count = readCount();
        const char** storage = m_arena.make<const char*>(count);
        for (uint32_t i = 0; i < count; ++i) {
            string(storage[i]);
        }
        items = storage;
    }

    template <typename T, typename F>
    void array(const T*& items, uint32_t& count, F&& each)
    {
        if (!present(items)) {
            return;
        }
        count = readCount();
        T* storage = m_arena.make<T>(count);
        for (uint32_t i = 0; i < count; ++i) {
            each(storage[i]);
        }
        items = storage;
    }

    template <typename T, typename F>
    void optional(const T*& item, F&& each)
    {
        if (!m_reader.value<bool>()) {
            item = nullptr;
            return;
        }
        T* storage = m_arena.make<T>(1);
        each(*storage);
        item = storage;
    }

    template <typename T>
    void optional(const T*& item)
    {
        optional(item, [this](T& value) { this->value(value); });
    }

    void chain(const void*& next)
    {
        next = nullptr;
        const void** link = &next;
        while (m_reader.ok()) {
            const auto type = m_reader.value<GfxStructureType>();
            if (type == 0) {
                return;
            }
            const bool known = protocol::withExtension(type, [&](auto tag) {
                using T = typename decltype(tag)::type;
                T* node = m_arena.make<T>(1);
                protocol::serialize(*this, *node);
                node->pNext = nullptr;
                *link = node;
                link = &node->pNext;
            });
            if (!known) {
                m_reader.fail();
            }
        }
    }

private:
    template <typename P>
    bool present(P& pointer)
    {
        if (m_reader.value<bool>()) {
            return true;
        }
        pointer = nullptr;
        return false;
    }

    // Each element takes at least a byte
    uint32_t readCount()
    {
        const auto count = m_reader.value<uint32_t>();
        if (count > m_reader.remaining()) {
            m_reader.fail();
            return 0;
        }
        return count;
    }

    protocol::Reader& m_reader;
    protocol::Arena& m_arena;
    const ObjectTable& m_objects;
    bool m_unknown{};
};

} // namespace gfx::backend::remote::server

#endif // GFX_BACKEND_REMOTE_SERVER_DECODER_H
