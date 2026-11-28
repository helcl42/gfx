#ifndef GFX_BACKEND_REMOTE_CLIENT_CALLS_H
#define GFX_BACKEND_REMOTE_CLIENT_CALLS_H

#include "Connection.h"
#include "Encoder.h"
#include "Objects.h"

#include "backend/remote/protocol/Wire.h"

#include <gfx/gfx.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>

// The calls the components make of the server
namespace gfx::backend::remote::client {

// Only a synchronous connection learns whether the server could create it
template <typename T = Object, typename Parent, typename D, typename H>
GfxResult create(protocol::Command command, Parent parentHandle, const D* descriptor, H* out)
{
    Object* parent = toObject(parentHandle);
    auto object = std::make_unique<T>(parent->connection);
    const GfxResult result = parent->connection.post(command, [&](protocol::Writer& writer) {
        writer.value(parent->id);
        writer.value(object->id);
        encode(writer, descriptor);
    });
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    *out = toHandle<H>(object.release());
    return GFX_RESULT_SUCCESS;
}

template <typename H>
GfxResult destroy(protocol::Command command, H handle)
{
    Object* object = toObject(handle);
    const GfxResult result = object->connection.post(command, [&](protocol::Writer& writer) { writer.value(object->id); });
    delete object;
    return result;
}

template <typename H, typename... Args>
GfxResult send(protocol::Command command, H handle, const Args&... args)
{
    Object* object = toObject(handle);
    return object->connection.post(command, [&](protocol::Writer& writer) {
        writer.value(object->id);
        (writer.value(args), ...);
    });
}

template <typename D>
GfxResult record(protocol::Command command, GfxCommandEncoder encoder, const D* descriptor)
{
    Object* object = toObject(encoder);
    return object->connection.post(command, [&](protocol::Writer& writer) {
        writer.value(object->id);
        encode(writer, descriptor);
    });
}

template <typename H, typename... Args>
GfxResult call(protocol::Command command, H handle, const Args&... args)
{
    Object* object = toObject(handle);
    return object->connection.call(command, [&](protocol::Writer& writer) {
        writer.value(object->id);
        (writer.value(args), ...);
    });
}

template <typename T, typename H>
GfxResult query(protocol::Command command, H handle, T* out)
{
    Object* object = toObject(handle);
    return object->connection.call(command, [&](protocol::Writer& writer) { writer.value(object->id); }, [&](protocol::Reader& reader) { reader.value(*out); });
}

inline bool enables(const char* const* extensions, uint32_t count, const char* name)
{
    return extensions && std::any_of(extensions, extensions + count, [&](const char* extension) { return extension && std::strcmp(extension, name) == 0; });
}

inline std::string readString(protocol::Reader& reader)
{
    const auto length = reader.value<uint32_t>();
    if (length == protocol::NULL_STRING) {
        return {};
    }
    const uint8_t* bytes = reader.view(length);
    return bytes ? std::string(reinterpret_cast<const char*>(bytes), length) : std::string();
}

template <typename T>
GfxResult enumerate(const T* items, size_t available, uint32_t* count, T* out)
{
    if (!out) {
        *count = static_cast<uint32_t>(available);
        return GFX_RESULT_SUCCESS;
    }
    *count = static_cast<uint32_t>(std::min<size_t>(*count, available));
    std::copy(items, items + *count, out);
    return GFX_RESULT_SUCCESS;
}

template <typename T>
void writeHandles(protocol::Writer& writer, const T* handles, uint32_t count)
{
    writer.value(count);
    Encoder(writer).handles(handles, count);
}

inline void writeValues(protocol::Writer& writer, const uint32_t* values, uint32_t count)
{
    writer.value(count);
    Encoder(writer).values(values, count);
}

} // namespace gfx::backend::remote::client

#endif // GFX_BACKEND_REMOTE_CLIENT_CALLS_H
