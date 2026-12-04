#include "Wire.h"

#include <cstring>

namespace gfx::backend::remote::protocol {

void Writer::bytes(const void* data, size_t size)
{
    if (size == 0) {
        return;
    }
    const auto* begin = static_cast<const uint8_t*>(data);
    m_data.insert(m_data.end(), begin, begin + size);
}

void Writer::string(const char* text)
{
    if (!text) {
        value(NULL_STRING);
        return;
    }
    const auto length = static_cast<uint32_t>(std::strlen(text));
    value(length);
    bytes(text, length);
}

void Writer::patch(size_t offset, uint32_t value)
{
    std::memcpy(m_data.data() + offset, &value, sizeof(value));
}

const uint8_t* Writer::data() const
{
    return m_data.data();
}

size_t Writer::size() const
{
    return m_data.size();
}

void Writer::clear()
{
    m_data.clear();
}

Reader::Reader(const uint8_t* data, size_t size)
    : m_data(data)
    , m_size(size)
{
}

void Reader::bytes(void* out, size_t size)
{
    const uint8_t* source = view(size);
    if (!source) {
        if (size > 0) {
            std::memset(out, 0, size);
        }
        return;
    }
    if (size > 0) {
        std::memcpy(out, source, size);
    }
}

const uint8_t* Reader::view(size_t size)
{
    if (!m_ok || size > m_size - m_offset) {
        m_ok = false;
        return nullptr;
    }
    const uint8_t* result = m_data + m_offset;
    m_offset += size;
    return result;
}

std::optional<std::string_view> Reader::string()
{
    const auto length = value<uint32_t>();
    if (length == NULL_STRING) {
        return std::nullopt;
    }
    const uint8_t* bytes = view(length);
    if (!m_ok) {
        return std::nullopt;
    }
    return std::string_view(reinterpret_cast<const char*>(bytes), length);
}

size_t Reader::remaining() const
{
    return m_size - m_offset;
}

bool Reader::ok() const
{
    return m_ok;
}

void Reader::fail()
{
    m_ok = false;
}

void Arena::clear()
{
    m_blocks.clear();
}

} // namespace gfx::backend::remote::protocol
