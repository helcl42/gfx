#ifndef GFX_BACKEND_REMOTE_CLIENT_CALLS_H
#define GFX_BACKEND_REMOTE_CLIENT_CALLS_H

#include "Connection.h"
#include "Encoder.h"
#include "Objects.h"

#include "backend/remote/protocol/Serialization.h"
#include "backend/remote/protocol/Signatures.h"
#include "backend/remote/protocol/Wire.h"

#include <gfx/gfx.h>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

// The calls the components make of the server, each command's arguments converted to the types of its Signature
namespace gfx::backend::remote::client {

template <protocol::Command C>
using Arguments = typename protocol::Signature<C>::Parameters;

template <protocol::Command C>
void writeArguments(protocol::Writer& writer, Arguments<C>& arguments)
{
    Encoder encoder(writer);
    std::apply([&](auto&... argument) { (protocol::argument(encoder, argument), ...); }, arguments);
}

template <typename T>
void readOutput(protocol::Reader& reader, T& argument)
{
    if constexpr (protocol::Output<T>) {
        reader.value(*argument);
    }
}

// Without a reply, batched unless the connection is synchronous
template <protocol::Command C, typename... Args>
GfxResult send(Connection& connection, Args&&... args)
{
    Arguments<C> arguments(std::forward<Args>(args)...);
    return connection.post(C, [&](protocol::Writer& writer) { writeArguments<C>(writer, arguments); });
}

// Waits for the reply, which fills in the outputs
template <protocol::Command C, typename... Args>
GfxResult call(Connection& connection, Args&&... args)
{
    Arguments<C> arguments(std::forward<Args>(args)...);
    return connection.call(
        C, [&](protocol::Writer& writer) { writeArguments<C>(writer, arguments); },
        [&](protocol::Reader& reader) { std::apply([&](auto&... argument) { (readOutput(reader, argument), ...); }, arguments); });
}

// Connection::collect takes the reply
template <protocol::Command C, typename... Args>
uint32_t request(Connection& connection, Args&&... args)
{
    Arguments<C> arguments(std::forward<Args>(args)...);
    return connection.request(C, [&](protocol::Writer& writer) { writeArguments<C>(writer, arguments); });
}

// On the connection of the handle that comes first
template <protocol::Command C, protocol::Handle H, typename... Args>
GfxResult send(H handle, Args&&... args)
{
    return send<C>(toObject(handle)->connection, handle, std::forward<Args>(args)...);
}

template <protocol::Command C, protocol::Handle H, typename... Args>
GfxResult call(H handle, Args&&... args)
{
    return call<C>(toObject(handle)->connection, handle, std::forward<Args>(args)...);
}

// Only a synchronous connection learns whether the server could create it
template <protocol::Command C, typename T = Object, typename Parent, typename D, typename H>
GfxResult create(Parent parentHandle, const D* descriptor, H* out)
{
    Object* parent = toObject(parentHandle);
    auto object = std::make_unique<T>(parent->connection);
    const GfxResult result = send<C>(parent->connection, parent->id, object->id, descriptor);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    *out = toHandle<H>(object.release());
    return GFX_RESULT_SUCCESS;
}

template <protocol::Command C, typename H>
GfxResult destroy(H handle)
{
    Object* object = toObject(handle);
    const GfxResult result = send<C>(object->connection, object->id);
    delete object;
    return result;
}

inline std::vector<std::string> copyNames(const char* const* names, uint32_t count)
{
    return names ? std::vector<std::string>(names, names + count) : std::vector<std::string>();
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

} // namespace gfx::backend::remote::client

#endif // GFX_BACKEND_REMOTE_CLIENT_CALLS_H
