#ifndef GFX_BACKEND_REMOTE_CLIENT_OBJECTS_H
#define GFX_BACKEND_REMOTE_CLIENT_OBJECTS_H

#include "Connection.h"
#include "Presenter.h"
#include "backend/remote/codec/FrameCodec.h"
#include "backend/remote/protocol/Wire.h"

#include <gfx/gfx.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <vector>

namespace gfx::backend::remote::client {

// What a handle points to on the client: the server knows the object by its id
struct Object {
    explicit Object(Connection& connection)
        : connection(connection)
        , id(Connection::newId())
    {
    }
    virtual ~Object() = default;

    Connection& connection;
    const uint64_t id;
};

template <typename H>
H toHandle(Object* object)
{
    return reinterpret_cast<H>(object);
}

template <typename T = Object, typename H>
T* toObject(H handle)
{
    return static_cast<T*>(reinterpret_cast<Object*>(handle));
}

template <typename H>
uint64_t objectId(H handle)
{
    return handle ? toObject(handle)->id : 0;
}

struct Adapter : Object {
    using Object::Object;

    GfxAdapterInfo info{};
    std::string name;
    std::string driverDescription;
    std::vector<std::string> extensions;
    std::vector<const char*> extensionNames;
};

struct Instance : Object {
    explicit Instance(std::unique_ptr<Connection> owned)
        : Object(*owned)
        , ownedConnection(std::move(owned))
    {
    }

    std::unique_ptr<Connection> ownedConnection;
    bool surfaceEnabled{};
    bool debugEnabled{};
    std::vector<std::unique_ptr<Adapter>> adapters;
    std::unique_ptr<Presenter> presenter;
};

struct Queue : Object {
    using Object::Object;

    GfxQueueInfo info{};
};

struct Device : Object {
    using Object::Object;

    bool swapchainEnabled{};
    // The server's answers for each layout, taken when the device is created
    std::array<GfxAccessFlags, protocol::TEXTURE_LAYOUT_COUNT> accessFlags{};
    std::vector<std::unique_ptr<Queue>> queues;
};

struct Buffer : Object {
    using Object::Object;

    GfxBufferInfo info{};
    std::vector<uint8_t> mapping;
    uint64_t mappingOffset{};
};

struct Texture : Object {
    using Object::Object;

    GfxTextureInfo info{};
};

struct Semaphore : Object {
    using Object::Object;

    GfxSemaphoreType type{};
};

// Lives only on the client, in the presenter
struct Surface : Object {
    Surface(Connection& connection, const Presenter& presenter, GfxSurface local)
        : Object(connection)
        , presenter(presenter)
        , local(local)
    {
    }

    const Presenter& presenter;
    GfxSurface local;
};

struct PresentStatistics {
    std::chrono::steady_clock::time_point start;
    Traffic traffic{};
    uint32_t presents{};
    uint32_t frames{};
    uint64_t frameBytes{};
    uint64_t encodedBytes{};
    std::chrono::steady_clock::duration blocked{};
};

struct Swapchain : Object {
    using Object::Object;

    GfxSwapchainInfo info{};
    std::vector<std::unique_ptr<Object>> views;
    uint32_t imageIndex{};
    std::unique_ptr<Display> display;
    // The frame shown last; the decoder builds each next one in it
    std::vector<uint8_t> frame;
    uint32_t frameBytesPerRow{};
    std::unique_ptr<codec::FrameDecoder> decoder;
    // Requests of the presents on their way, oldest first
    std::deque<uint32_t> presents;
    PresentStatistics statistics;
};

} // namespace gfx::backend::remote::client

#endif // GFX_BACKEND_REMOTE_CLIENT_OBJECTS_H
