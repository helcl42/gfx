#ifndef GFX_BACKEND_REMOTE_CLIENT_OBJECTS_H
#define GFX_BACKEND_REMOTE_CLIENT_OBJECTS_H

#include "Client.h"
#include "display/Display.h"
#include "display/Presenter.h"
#include "wire/Connection.h"

#include "common/Strings.h"
#include "validator/Facts.h"

#include "../codec/IDecoder.h"
#include "../protocol/Signatures.h"
#include "../protocol/Wire.h"

#include <gfx/gfx.h>

#include <chrono>
#include <cstdint>
#include <deque>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace gfx::backend::remote::client {

// What a handle points to on the client: the server knows the object by its id
struct Object {
    explicit Object(wire::Connection& connection)
        : Object(connection, wire::Connection::newId())
    {
    }
    Object(wire::Connection& connection, uint64_t id)
        : connection(connection)
        , id(id)
    {
    }
    virtual ~Object() = default;

    wire::Connection& connection;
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
    // Points the info and extension names into the server's description
    Adapter(wire::Connection& connection, uint64_t id, protocol::AdapterDescription served)
        : Object(connection, id)
        , description(std::move(served))
    {
        info = {
            .name = description.name.c_str(),
            .driverDescription = description.driverDescription.c_str(),
            .vendorID = description.vendorID,
            .deviceID = description.deviceID,
            .adapterType = description.adapterType,
            .backend = description.backend,
        };
        // Every adapter presents here, in the local window
        if (!common::containsString(description.extensions, GFX_DEVICE_EXTENSION_SWAPCHAIN)) {
            description.extensions.push_back(GFX_DEVICE_EXTENSION_SWAPCHAIN);
        }
        for (const std::string& extension : description.extensions) {
            extensionNames.push_back(extension.c_str());
        }
    }

    protocol::AdapterDescription description;
    // Point into the description
    GfxAdapterInfo info{};
    std::vector<const char*> extensionNames;
};

struct Instance : Object {
    explicit Instance(std::unique_ptr<Client> owned)
        : Object(owned->connection())
        , client(std::move(owned))
    {
    }

    std::unique_ptr<Client> client;
    std::vector<std::string> enabledExtensions;
    std::vector<std::unique_ptr<Adapter>> adapters;
    std::unique_ptr<display::Presenter> presenter;

    bool isExtensionEnabled(const char* name) const
    {
        return common::containsString(enabledExtensions, name);
    }
};

struct Queue : Object {
    using Object::Object;

    uint64_t deviceId{};
    GfxQueueInfo info{};
};

struct Device : Object {
    using Object::Object;

    std::vector<std::string> enabledExtensions;
    protocol::DeviceTraits traits{};
    std::vector<std::unique_ptr<Queue>> queues;

    bool isExtensionEnabled(const char* name) const
    {
        return common::containsString(enabledExtensions, name);
    }
};

struct Buffer : Object {
    using Object::Object;

    GfxBufferInfo info{};
    bool mapped{};
    std::vector<uint8_t> mapping;
    uint64_t mappingOffset{};
};

struct Texture : Object {
    using Object::Object;

    GfxTextureInfo info{};
};

struct BindGroupLayout : Object {
    using Object::Object;

    std::vector<gfx::validator::LayoutBinding> bindings;
};

struct CommandEncoder : Object {
    using Object::Object;

    bool bundle{};
    uint32_t queueFamily{};
};

struct RenderPassEncoder : Object {
    using Object::Object;

    uint64_t occlusionQuerySetId{};
};

struct Semaphore : Object {
    using Object::Object;

    GfxSemaphoreType type{};
};

// Lives only on the client, in the presenter
struct Surface : Object {
    Surface(wire::Connection& connection, const display::Presenter& presenter, GfxSurface local)
        : Object(connection)
        , presenter(presenter)
        , local(local)
    {
    }

    const display::Presenter& presenter;
    GfxSurface local;
};

struct PresentStatistics {
    std::chrono::steady_clock::time_point start;
    wire::Traffic traffic{};
    uint32_t presents{};
    uint32_t frames{};
    uint64_t frameBytes{};
    std::chrono::steady_clock::duration blocked{};
};

struct Swapchain : Object {
    using Object::Object;

    GfxSwapchainInfo info{};
    std::vector<std::unique_ptr<Object>> views;
    uint32_t imageIndex{};
    std::unique_ptr<display::Display> display;
    // The newest frame, the decoder's own bytes
    std::span<const uint8_t> frame;
    uint32_t frameBytesPerRow{};
    std::unique_ptr<codec::IDecoder> decoder;
    // Requests of the presents on their way, oldest first
    std::deque<uint32_t> presents;
    PresentStatistics statistics;
};

} // namespace gfx::backend::remote::client

#endif // GFX_BACKEND_REMOTE_CLIENT_OBJECTS_H
