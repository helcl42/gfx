#ifndef GFX_BACKEND_REMOTE_SERVER_WIRE_ARGUMENT_READER_H
#define GFX_BACKEND_REMOTE_SERVER_WIRE_ARGUMENT_READER_H

#include "../objects/ObjectTable.h"

#include "../../protocol/Serialization.h"
#include "../../protocol/Wire.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>
#include <variant>

namespace gfx::backend::remote::server::wire {

// The reading Archive of Serialization.h: pointers land in the arena, handles are looked up by id
class ArgumentReader {
public:
    ArgumentReader(protocol::Reader& reader, protocol::Arena& arena, const objects::ObjectTable& objects)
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

    // Whether a handle named no usable object: another connection's, or an orphan
    bool unknown() const
    {
        return m_unknown;
    }

    void string(const char*& text)
    {
        const auto view = m_reader.string();
        if (!view) {
            text = nullptr;
            return;
        }
        char* copy = m_arena.make<char>(view->size() + 1);
        std::copy(view->begin(), view->end(), copy);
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

    // Left in the message, which outlives the command
    void bytes(const void*& data, uint64_t size)
    {
        if (present(data)) {
            data = m_reader.view(static_cast<size_t>(size));
        }
    }

    template <typename T>
    void values(const T*& items, uint32_t& count)
    {
        if (!present(items)) {
            return;
        }
        checkCount(count);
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
        checkCount(count);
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
        checkCount(count);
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
        checkCount(count);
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
        checkCount(count);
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

    template <typename... T>
    void alternative(std::variant<T...>& value)
    {
        const auto index = m_reader.value<uint8_t>();
        const bool known = [&]<size_t... I>(std::index_sequence<I...>) {
            return ((index == I && (value.template emplace<I>(), true)) || ...);
        }(std::index_sequence_for<T...>());
        if (!known) {
            m_reader.fail();
            return;
        }
        std::visit([this](auto& item) { protocol::argument(*this, item); }, value);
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
    void checkCount(uint32_t& count)
    {
        if (count > m_reader.remaining()) {
            m_reader.fail();
            count = 0;
        }
    }

    protocol::Reader& m_reader;
    protocol::Arena& m_arena;
    const objects::ObjectTable& m_objects;
    bool m_unknown{};
};

} // namespace gfx::backend::remote::server::wire

#endif // GFX_BACKEND_REMOTE_SERVER_WIRE_ARGUMENT_READER_H
