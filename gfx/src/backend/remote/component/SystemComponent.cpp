#include "SystemComponent.h"

#include "backend/remote/client/Calls.h"
#include "backend/remote/protocol/Handshake.h"
#include "backend/remote/transport/Transport.h"
#ifdef GFX_REMOTE_SERVER
#include "backend/remote/server/Server.h"
#include "backend/remote/transport/Loopback.h"
#endif

#include "common/Logger.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <thread>
#include <vector>

namespace gfx::backend::remote::component {

namespace {

#ifdef GFX_REMOTE_SERVER
    GfxBackend serverBackend()
    {
        const char* name = std::getenv("GFX_REMOTE_BACKEND");
        return name && std::strcmp(name, "webgpu") == 0 ? GFX_BACKEND_WEBGPU : GFX_BACKEND_VULKAN;
    }
#endif

    bool greeted(transport::Transport& stream, const char* serverName)
    {
        switch (protocol::greetServer(stream)) {
        case protocol::Greeting::Accepted:
            return true;
        case protocol::Greeting::Refused:
            common::Logger::instance().logError("remote: {} runs another protocol version or struct layout", serverName);
            return false;
        case protocol::Greeting::Lost:
            break;
        }
        common::Logger::instance().logError("remote: {} closed the connection before the handshake", serverName);
        return false;
    }

    bool isSynchronous(bool loopback)
    {
        const char* value = std::getenv("GFX_REMOTE_SYNC");
        return value ? std::strcmp(value, "0") != 0 : loopback;
    }

    // The connection a new instance talks over; null when no server answers.
    // GFX_REMOTE is the server's address (see transport::openTransport); unset or "loopback" serves in this process on
    // GFX_REMOTE_BACKEND (vulkan, webgpu). GFX_REMOTE_SYNC=1 makes every call wait for the server's result, =0 batches;
    // loopback defaults to 1, TCP to 0; a browser needs GFX_REMOTE
    std::unique_ptr<client::Connection> openConnection()
    {
        const char* address = std::getenv("GFX_REMOTE");
        if (address && std::strcmp(address, "loopback") != 0) {
            auto stream = transport::openTransport(address);
            if (!stream) {
                common::Logger::instance().logError("remote: cannot connect to {}", address);
                return nullptr;
            }
            if (!greeted(*stream, address)) {
                return nullptr;
            }
            common::Logger::instance().logInfo("remote: connected to {}", address);
            return std::make_unique<client::Connection>(std::move(stream), std::thread(), isSynchronous(false));
        }

#ifdef GFX_REMOTE_SERVER
        auto [clientEnd, serverEnd] = transport::createLoopback();
        std::thread thread([stream = std::move(serverEnd), backend = serverBackend()]() mutable {
            server::Server(std::move(stream), backend).run();
        });
        if (!greeted(*clientEnd, "the loopback server")) {
            clientEnd->close();
            thread.join();
            return nullptr;
        }
        return std::make_unique<client::Connection>(std::move(clientEnd), std::move(thread), isSynchronous(true));
#else
        common::Logger::instance().logError("remote: set GFX_REMOTE to the server's address");
        return nullptr;
#endif
    }

} // namespace

// Global functions
GfxResult SystemComponent::enumerateInstanceExtensions(uint32_t* extensionCount, const char** extensionNames) const
{
    static const char* const names[] = { GFX_INSTANCE_EXTENSION_SURFACE, GFX_INSTANCE_EXTENSION_DEBUG };
    return client::enumerate(names, std::size(names), extensionCount, extensionNames);
}

GfxResult SystemComponent::createInstance(const GfxInstanceDescriptor* descriptor, GfxInstance* outInstance) const
{
    auto connection = openConnection();
    if (!connection) {
        return GFX_RESULT_ERROR_BACKEND_NOT_LOADED;
    }
    auto instance = std::make_unique<client::Instance>(std::move(connection));
    const GfxResult result = instance->connection.call(protocol::Command::CreateInstance, [&](protocol::Writer& writer) {
        writer.value(instance->id);
        client::encode(writer, descriptor);
    });
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    instance->surfaceEnabled = client::enables(descriptor->enabledExtensions, descriptor->enabledExtensionCount, GFX_INSTANCE_EXTENSION_SURFACE);
    instance->debugEnabled = client::enables(descriptor->enabledExtensions, descriptor->enabledExtensionCount, GFX_INSTANCE_EXTENSION_DEBUG);
    *outInstance = client::toHandle<GfxInstance>(instance.release());
    return GFX_RESULT_SUCCESS;
}

// Instance functions
GfxResult SystemComponent::instanceDestroy(GfxInstance instance) const
{
    auto* object = client::toObject<client::Instance>(instance);
    const GfxResult result = client::call(protocol::Command::InstanceDestroy, instance);
    delete object;
    return result;
}

GfxResult SystemComponent::instanceGetNativeHandle(GfxInstance, void**) const
{
    return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
}

GfxResult SystemComponent::instanceRequestAdapter(GfxInstance instance, const GfxAdapterDescriptor* descriptor, GfxAdapter* outAdapter) const
{
    auto* object = client::toObject<client::Instance>(instance);
    auto adapter = std::make_unique<client::Adapter>(object->connection);
    const GfxResult result = object->connection.call(protocol::Command::InstanceRequestAdapter, [&](protocol::Writer& writer) {
        writer.value(object->id);
        writer.value(adapter->id);
        client::encode(writer, descriptor);
    });
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    *outAdapter = client::toHandle<GfxAdapter>(adapter.get());
    object->adapters.push_back(std::move(adapter));
    return GFX_RESULT_SUCCESS;
}

GfxResult SystemComponent::instanceEnumerateAdapters(GfxInstance instance, uint32_t* adapterCount, GfxAdapter* adapters) const
{
    auto* object = client::toObject<client::Instance>(instance);
    std::vector<std::unique_ptr<client::Adapter>> created;
    for (uint32_t i = 0; adapters && i < *adapterCount; ++i) {
        created.push_back(std::make_unique<client::Adapter>(object->connection));
    }
    uint32_t count = 0;
    const GfxResult result = object->connection.call(
        protocol::Command::InstanceEnumerateAdapters,
        [&](protocol::Writer& writer) {
            writer.value(object->id);
            writer.value(static_cast<uint32_t>(created.size()));
            for (const auto& adapter : created) {
                writer.value(adapter->id);
            }
        },
        [&](protocol::Reader& reader) { reader.value(count); });
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    *adapterCount = count;
    for (uint32_t i = 0; adapters && i < count; ++i) {
        adapters[i] = client::toHandle<GfxAdapter>(created[i].get());
        object->adapters.push_back(std::move(created[i]));
    }
    return GFX_RESULT_SUCCESS;
}

// Adapter functions
GfxResult SystemComponent::adapterCreateDevice(GfxAdapter adapter, const GfxDeviceDescriptor* descriptor, GfxDevice* outDevice) const
{
    auto* object = client::toObject<client::Adapter>(adapter);
    auto device = std::make_unique<client::Device>(object->connection);
    const GfxResult result = object->connection.call(
        protocol::Command::AdapterCreateDevice,
        [&](protocol::Writer& writer) {
            writer.value(object->id);
            writer.value(device->id);
            client::encode(writer, descriptor);
        },
        [&](protocol::Reader& reader) { reader.value(device->accessFlags); });
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    device->swapchainEnabled = client::enables(descriptor->enabledExtensions, descriptor->enabledExtensionCount, GFX_DEVICE_EXTENSION_SWAPCHAIN);
    *outDevice = client::toHandle<GfxDevice>(device.release());
    return GFX_RESULT_SUCCESS;
}

GfxResult SystemComponent::adapterGetNativeHandle(GfxAdapter, void**) const
{
    return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
}

GfxResult SystemComponent::adapterGetInfo(GfxAdapter adapter, GfxAdapterInfo* outInfo) const
{
    auto* object = client::toObject<client::Adapter>(adapter);
    if (!object->info.name) {
        const GfxResult result = object->connection.call(
            protocol::Command::AdapterGetInfo, [&](protocol::Writer& writer) { writer.value(object->id); },
            [&](protocol::Reader& reader) {
                object->name = client::readString(reader);
                object->driverDescription = client::readString(reader);
                reader.value(object->info.vendorID);
                reader.value(object->info.deviceID);
                reader.value(object->info.adapterType);
                reader.value(object->info.backend);
            });
        if (result != GFX_RESULT_SUCCESS) {
            return result;
        }
        object->info.name = object->name.c_str();
        object->info.driverDescription = object->driverDescription.c_str();
    }
    *outInfo = object->info;
    return GFX_RESULT_SUCCESS;
}

GfxResult SystemComponent::adapterGetLimits(GfxAdapter adapter, GfxDeviceLimits* outLimits) const
{
    return client::query(protocol::Command::AdapterGetLimits, adapter, outLimits);
}

GfxResult SystemComponent::adapterEnumerateQueueFamilies(GfxAdapter adapter, uint32_t* queueFamilyCount, GfxQueueFamilyProperties* queueFamilies) const
{
    auto* object = client::toObject<client::Adapter>(adapter);
    std::vector<GfxQueueFamilyProperties> families;
    const GfxResult result = object->connection.call(
        protocol::Command::AdapterEnumerateQueueFamilies, [&](protocol::Writer& writer) { writer.value(object->id); },
        [&](protocol::Reader& reader) {
            families.resize(std::min<size_t>(reader.value<uint32_t>(), reader.remaining()));
            for (GfxQueueFamilyProperties& family : families) {
                reader.value(family);
            }
        });
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    return client::enumerate(families.data(), families.size(), queueFamilyCount, queueFamilies);
}

GfxResult SystemComponent::adapterGetQueueFamilySurfaceSupport(GfxAdapter, uint32_t, GfxSurface surface, bool* outSupported) const
{
    if (!surface || !outSupported) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    // Every queue can present: presenting reads the image back to this machine
    *outSupported = true;
    return GFX_RESULT_SUCCESS;
}

GfxResult SystemComponent::adapterEnumerateExtensions(GfxAdapter adapter, uint32_t* extensionCount, const char** extensionNames) const
{
    auto* object = client::toObject<client::Adapter>(adapter);
    if (object->extensionNames.empty()) {
        const GfxResult result = object->connection.call(
            protocol::Command::AdapterEnumerateExtensions, [&](protocol::Writer& writer) { writer.value(object->id); },
            [&](protocol::Reader& reader) {
                const auto count = reader.value<uint32_t>();
                for (uint32_t i = 0; i < count && reader.ok(); ++i) {
                    object->extensions.push_back(client::readString(reader));
                }
            });
        if (result != GFX_RESULT_SUCCESS) {
            return result;
        }
        if (std::find(object->extensions.begin(), object->extensions.end(), GFX_DEVICE_EXTENSION_SWAPCHAIN) == object->extensions.end()) {
            object->extensions.push_back(GFX_DEVICE_EXTENSION_SWAPCHAIN);
        }
        for (const auto& extension : object->extensions) {
            object->extensionNames.push_back(extension.c_str());
        }
    }
    return client::enumerate(object->extensionNames.data(), object->extensionNames.size(), extensionCount, extensionNames);
}

// Device functions
GfxResult SystemComponent::deviceDestroy(GfxDevice device) const
{
    return client::destroy(protocol::Command::DeviceDestroy, device);
}

GfxResult SystemComponent::deviceGetNativeHandle(GfxDevice, void**) const
{
    return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
}

GfxResult SystemComponent::deviceGetQueue(GfxDevice device, GfxQueue* outQueue) const
{
    auto* object = client::toObject<client::Device>(device);
    if (!object->queues.empty()) {
        *outQueue = client::toHandle<GfxQueue>(object->queues.front().get());
        return GFX_RESULT_SUCCESS;
    }
    auto queue = std::make_unique<client::Queue>(object->connection);
    const GfxResult result = object->connection.call(
        protocol::Command::DeviceGetQueue,
        [&](protocol::Writer& writer) {
            writer.value(object->id);
            writer.value(queue->id);
        },
        [&](protocol::Reader& reader) { reader.value(queue->info); });
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    *outQueue = client::toHandle<GfxQueue>(queue.get());
    object->queues.push_back(std::move(queue));
    return GFX_RESULT_SUCCESS;
}

GfxResult SystemComponent::deviceGetQueueByIndex(GfxDevice device, uint32_t queueFamilyIndex, uint32_t queueIndex, GfxQueue* outQueue) const
{
    auto* object = client::toObject<client::Device>(device);
    auto queue = std::make_unique<client::Queue>(object->connection);
    const GfxResult result = object->connection.call(
        protocol::Command::DeviceGetQueueByIndex,
        [&](protocol::Writer& writer) {
            writer.value(object->id);
            writer.value(queue->id);
            writer.value(queueFamilyIndex);
            writer.value(queueIndex);
        },
        [&](protocol::Reader& reader) { reader.value(queue->info); });
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    *outQueue = client::toHandle<GfxQueue>(queue.get());
    object->queues.push_back(std::move(queue));
    return GFX_RESULT_SUCCESS;
}

GfxResult SystemComponent::deviceWaitIdle(GfxDevice device) const
{
    return client::call(protocol::Command::DeviceWaitIdle, device);
}

GfxResult SystemComponent::deviceGetLimits(GfxDevice device, GfxDeviceLimits* outLimits) const
{
    return client::query(protocol::Command::DeviceGetLimits, device, outLimits);
}

GfxResult SystemComponent::deviceSupportsShaderFormat(GfxDevice device, GfxShaderSourceType format, bool* outSupported) const
{
    client::Object* object = client::toObject(device);
    return object->connection.call(
        protocol::Command::DeviceSupportsShaderFormat,
        [&](protocol::Writer& writer) {
            writer.value(object->id);
            writer.value(format);
        },
        [&](protocol::Reader& reader) { reader.value(*outSupported); });
}

GfxResult SystemComponent::deviceSupportsFormat(GfxDevice device, GfxFormat format, bool* outSupported) const
{
    client::Object* object = client::toObject(device);
    return object->connection.call(
        protocol::Command::DeviceSupportsFormat,
        [&](protocol::Writer& writer) {
            writer.value(object->id);
            writer.value(format);
        },
        [&](protocol::Reader& reader) { reader.value(*outSupported); });
}

// Queue functions
GfxResult SystemComponent::queueSubmit(GfxQueue queue, const GfxSubmitDescriptor* submitDescriptor) const
{
    client::Object* object = client::toObject(queue);
    const GfxResult result = object->connection.post(protocol::Command::QueueSubmit, [&](protocol::Writer& writer) {
        writer.value(object->id);
        client::encode(writer, submitDescriptor);
    });
    object->connection.flush();
    return result;
}

GfxResult SystemComponent::queueGetInfo(GfxQueue queue, GfxQueueInfo* outInfo) const
{
    *outInfo = client::toObject<client::Queue>(queue)->info;
    return GFX_RESULT_SUCCESS;
}

GfxResult SystemComponent::queueGetNativeHandle(GfxQueue, void**) const
{
    return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
}

GfxResult SystemComponent::queueWriteBuffer(GfxQueue queue, GfxBuffer buffer, uint64_t offset, const void* data, uint64_t size) const
{
    client::Object* object = client::toObject(queue);
    return object->connection.post(protocol::Command::QueueWriteBuffer, [&](protocol::Writer& writer) {
        writer.value(object->id);
        writer.value(client::objectId(buffer));
        writer.value(offset);
        writer.value(size);
        writer.value(data != nullptr);
        if (data) {
            writer.bytes(data, size);
        }
    });
}

GfxResult SystemComponent::queueWriteTexture(GfxQueue queue, const GfxWriteTextureDescriptor* descriptor, const void* data, uint64_t dataSize) const
{
    client::Object* object = client::toObject(queue);
    return object->connection.post(protocol::Command::QueueWriteTexture, [&](protocol::Writer& writer) {
        writer.value(object->id);
        client::encode(writer, descriptor);
        writer.value(dataSize);
        writer.value(data != nullptr);
        if (data) {
            writer.bytes(data, dataSize);
        }
    });
}

GfxResult SystemComponent::queueWaitIdle(GfxQueue queue) const
{
    return client::call(protocol::Command::QueueWaitIdle, queue);
}

} // namespace gfx::backend::remote::component
