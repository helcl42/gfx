#ifndef GFX_BACKEND_REMOTE_CLIENT_WIRE_ARGUMENT_WRITER_H
#define GFX_BACKEND_REMOTE_CLIENT_WIRE_ARGUMENT_WRITER_H

#include "../Objects.h"

#include "../../protocol/Serialization.h"
#include "../../protocol/Wire.h"

#include <cstdint>
#include <cstring>
#include <variant>

namespace gfx::backend::remote::client::wire {

// The writing Archive of Serialization.h: handles travel as their ids
class ArgumentWriter {
public:
    explicit ArgumentWriter(protocol::Writer& writer)
        : m_writer(writer)
    {
    }

    template <typename T>
    void value(T& value)
    {
        m_writer.value(value);
    }

    template <typename H>
    void handle(H& handle)
    {
        m_writer.value(objectId(handle));
    }

    void string(const char*& text)
    {
        m_writer.string(text);
    }

    // A WGSL source of size 0 is null-terminated
    void blob(const void*& data, size_t& size)
    {
        if (!present(data)) {
            return;
        }
        const uint64_t length = size > 0 ? size : std::strlen(static_cast<const char*>(data));
        m_writer.value(length);
        m_writer.bytes(data, length);
    }

    // Of a size that has traveled already
    void bytes(const void*& data, uint64_t size)
    {
        if (present(data)) {
            m_writer.bytes(data, static_cast<size_t>(size));
        }
    }

    template <typename T>
    void values(const T*& items, uint32_t& count)
    {
        if (!present(items)) {
            return;
        }
        for (uint32_t i = 0; i < count; ++i) {
            m_writer.value(items[i]);
        }
    }

    template <typename T>
    void optionalValues(const T*& items, uint32_t count)
    {
        m_writer.value(items != nullptr);
        for (uint32_t i = 0; items && i < count; ++i) {
            m_writer.value(items[i]);
        }
    }

    template <typename H>
    void handles(const H*& items, uint32_t& count)
    {
        if (!present(items)) {
            return;
        }
        for (uint32_t i = 0; i < count; ++i) {
            m_writer.value(objectId(items[i]));
        }
    }

    void strings(const char**& items, uint32_t& count)
    {
        if (!present(items)) {
            return;
        }
        for (uint32_t i = 0; i < count; ++i) {
            m_writer.string(items[i]);
        }
    }

    template <typename T, typename F>
    void array(const T*& items, uint32_t& count, F&& each)
    {
        if (!present(items)) {
            return;
        }
        for (uint32_t i = 0; i < count; ++i) {
            T copy = items[i];
            each(copy);
        }
    }

    template <typename T, typename F>
    void optional(const T*& item, F&& each)
    {
        m_writer.value(item != nullptr);
        if (item) {
            T copy = *item;
            each(copy);
        }
    }

    template <typename T>
    void optional(const T*& item)
    {
        optional(item, [this](T& value) { this->value(value); });
    }

    template <typename... T>
    void alternative(std::variant<T...>& value)
    {
        m_writer.value(static_cast<uint8_t>(value.index()));
        std::visit([this](auto& item) { protocol::argument(*this, item); }, value);
    }

    // Writes the extensions the server knows; it drops the rest
    void chain(const void*& next)
    {
        for (auto* node = static_cast<const GfxChainHeader*>(next); node; node = static_cast<const GfxChainHeader*>(node->pNext)) {
            protocol::withExtension(node->sType, [&](auto tag) {
                using T = typename decltype(tag)::type;
                m_writer.value(node->sType);
                T copy = *reinterpret_cast<const T*>(node);
                protocol::serialize(*this, copy);
            });
        }
        m_writer.value(GfxStructureType{});
    }

private:
    // A null pointer travels as absent and keeps its count, for the server's backend to judge
    bool present(const void* pointer)
    {
        m_writer.value(pointer != nullptr);
        return pointer != nullptr;
    }

    protocol::Writer& m_writer;
};

} // namespace gfx::backend::remote::client::wire

#endif // GFX_BACKEND_REMOTE_CLIENT_WIRE_ARGUMENT_WRITER_H
