#include "SystemComponent.h"

#include "backend/remote/client/Calls.h"
#include "backend/remote/codec/FrameCodec.h"
#include "backend/remote/protocol/Handshake.h"
#include "backend/remote/transport/Transport.h"
#include "validator/Validations.h"
#ifdef GFX_REMOTE_SERVER
#include "backend/remote/server/Server.h"
#include "backend/remote/transport/Loopback.h"
#endif

#include "common/Logger.h"
#include "util/Utils.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace gfx::backend::remote::component {

namespace {

#ifdef GFX_REMOTE_SERVER
    GfxBackend loopbackBackend()
    {
        const char* name = std::getenv("GFX_REMOTE_BACKEND");
        return name && std::strcmp(name, "webgpu") == 0 ? GFX_BACKEND_WEBGPU : GFX_BACKEND_VULKAN;
    }
#endif

    // What an instance connects to: its GfxRemoteInstanceDescriptor, each field overridden by its environment variable
    struct Settings {
        const char* address;
        std::string token;
        codec::FrameEncoding frameEncoding;
    };

    GfxResult readSettings(const GfxInstanceDescriptor* descriptor, Settings& settings)
    {
        const GfxRemoteInstanceDescriptor* remote = util::findRemoteInstance(descriptor);
        settings.address = remote ? remote->address : nullptr;
        if (const char* address = std::getenv("GFX_REMOTE")) {
            settings.address = address;
        }
        settings.token = remote && remote->token ? remote->token : "";
        if (const char* token = std::getenv("GFX_REMOTE_TOKEN")) {
            settings.token = token;
        }
        if (settings.token.size() > GFX_REMOTE_MAX_TOKEN_SIZE) {
            common::Logger::instance().logError("remote: the token is longer than {} bytes", GFX_REMOTE_MAX_TOKEN_SIZE);
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }
        if (const char* name = std::getenv("GFX_REMOTE_ENCODING")) {
            if (!codec::parseFrameEncoding(name, settings.frameEncoding)) {
                common::Logger::instance().logError("remote: this build has no frame encoding called {}", name);
                return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
            }
            return GFX_RESULT_SUCCESS;
        }
        const GfxFrameEncoding frameEncoding = remote ? remote->frameEncoding : GFX_FRAME_ENCODING_DEFAULT;
        if (frameEncoding < GFX_FRAME_ENCODING_DEFAULT || frameEncoding > GFX_FRAME_ENCODING_JPEG) {
            common::Logger::instance().logError("remote: there is no frame encoding {}", static_cast<int>(frameEncoding));
            return GFX_RESULT_ERROR_INVALID_ARGUMENT;
        }
        if (!codec::swapchainFrameEncoding(frameEncoding, settings.frameEncoding)) {
            common::Logger::instance().logError("remote: this build lacks frame encoding {}", static_cast<int>(frameEncoding));
            return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
        }
        return GFX_RESULT_SUCCESS;
    }

    GfxResult greet(transport::Transport& stream, const char* serverName, const std::string& token, GfxBackend& serverBackend)
    {
        switch (protocol::greetServer(stream, token, serverBackend)) {
        case protocol::Greeting::Accepted:
            return GFX_RESULT_SUCCESS;
        case protocol::Greeting::Refused:
            common::Logger::instance().logError("remote: {} runs another protocol version or struct layout", serverName);
            return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
        case protocol::Greeting::Unauthorized:
            common::Logger::instance().logError("remote: {} refused the token", serverName);
            return GFX_RESULT_ERROR_ACCESS_DENIED;
        case protocol::Greeting::Lost:
            break;
        }
        common::Logger::instance().logError("remote: {} did not finish the handshake", serverName);
        return GFX_RESULT_ERROR_NOT_FOUND;
    }

    bool isSynchronous(bool loopback)
    {
        const char* value = std::getenv("GFX_REMOTE_SYNC");
        return value ? std::strcmp(value, "0") != 0 : loopback;
    }

    // The connection a new instance talks over. Without an address, or with "loopback", the server runs in this process
    // on GFX_REMOTE_BACKEND (vulkan, webgpu). GFX_REMOTE_SYNC=1 makes every call wait for the server's result, =0
    // batches; in-process defaults to 1, a remote server to 0
    GfxResult openConnection(const Settings& settings, std::unique_ptr<client::Connection>& outConnection)
    {
        GfxBackend serverBackend{};
        if (settings.address && std::strcmp(settings.address, "loopback") != 0) {
            auto stream = transport::openTransport(settings.address, std::chrono::steady_clock::now() + protocol::HANDSHAKE_TIMEOUT);
            if (!stream) {
                common::Logger::instance().logError("remote: cannot connect to {}", settings.address);
                return GFX_RESULT_ERROR_NOT_FOUND;
            }
            const GfxResult greeted = greet(*stream, settings.address, settings.token, serverBackend);
            if (greeted != GFX_RESULT_SUCCESS) {
                return greeted;
            }
            stream->setDeadline(transport::NO_DEADLINE);
            common::Logger::instance().logInfo("remote: connected to {}", settings.address);
            outConnection = std::make_unique<client::Connection>(std::move(stream), serverBackend, settings.frameEncoding, std::thread(), isSynchronous(false));
            return GFX_RESULT_SUCCESS;
        }

#ifdef GFX_REMOTE_SERVER
        auto [clientEnd, serverEnd] = transport::createLoopback();
        std::thread thread([stream = std::move(serverEnd), backend = loopbackBackend()]() mutable {
            server::Server(std::move(stream), backend, {}).run();
        });
        const GfxResult greeted = greet(*clientEnd, "the loopback server", {}, serverBackend);
        if (greeted != GFX_RESULT_SUCCESS) {
            clientEnd->close();
            thread.join();
            return greeted;
        }
        outConnection = std::make_unique<client::Connection>(std::move(clientEnd), serverBackend, settings.frameEncoding, std::move(thread), isSynchronous(true));
        return GFX_RESULT_SUCCESS;
#else
        common::Logger::instance().logError("remote: a browser needs the server's address, from GfxRemoteInstanceDescriptor or GFX_REMOTE");
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
#endif
    }

    // Points the adapter's info and extension names into its description
    void describe(client::Adapter& adapter)
    {
        protocol::AdapterDescription& description = adapter.description;
        adapter.info = {
            .name = description.name.c_str(),
            .driverDescription = description.driverDescription.c_str(),
            .vendorID = description.vendorID,
            .deviceID = description.deviceID,
            .adapterType = description.adapterType,
            .backend = description.backend,
        };
        // Every adapter presents here, in the local window
        if (std::find(description.extensions.begin(), description.extensions.end(), GFX_DEVICE_EXTENSION_SWAPCHAIN) == description.extensions.end()) {
            description.extensions.push_back(GFX_DEVICE_EXTENSION_SWAPCHAIN);
        }
        for (const std::string& extension : description.extensions) {
            adapter.extensionNames.push_back(extension.c_str());
        }
    }

} // namespace

// Global functions
GfxResult SystemComponent::enumerateInstanceExtensions(uint32_t* extensionCount, const char** extensionNames) const
{
    GfxResult validationResult = gfx::validator::validateEnumerateInstanceExtensions(extensionCount);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    const std::vector<const char*> names = m_facts.supportedInstanceExtensions();
    return client::enumerate(names.data(), names.size(), extensionCount, extensionNames);
}

GfxResult SystemComponent::createInstance(const GfxInstanceDescriptor* descriptor, GfxInstance* outInstance) const
{
    GfxResult validationResult = gfx::validator::validateCreateInstance(m_facts, descriptor, outInstance);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    Settings settings{};
    const GfxResult read = readSettings(descriptor, settings);
    if (read != GFX_RESULT_SUCCESS) {
        return read;
    }
    std::unique_ptr<client::Connection> connection;
    const GfxResult connected = openConnection(settings, connection);
    if (connected != GFX_RESULT_SUCCESS) {
        return connected;
    }
    auto instance = std::make_unique<client::Instance>(std::move(connection));
    const GfxResult result = client::call<protocol::Command::CreateInstance>(instance->connection, instance->id, descriptor);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    instance->enabledExtensions = client::copyNames(descriptor->enabledExtensions, descriptor->enabledExtensionCount);
    *outInstance = client::toHandle<GfxInstance>(instance.release());
    return GFX_RESULT_SUCCESS;
}

// Instance functions
GfxResult SystemComponent::instanceDestroy(GfxInstance instance) const
{
    GfxResult validationResult = gfx::validator::validateInstanceDestroy(instance);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    auto* object = client::toObject<client::Instance>(instance);
    const GfxResult result = client::call<protocol::Command::InstanceDestroy>(object->connection, object->id);
    delete object;
    return result;
}

GfxResult SystemComponent::instanceGetNativeHandle(GfxInstance instance, void** outHandle) const
{
    GfxResult validationResult = gfx::validator::validateInstanceGetNativeHandle(instance, outHandle);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
}

GfxResult SystemComponent::instanceRequestAdapter(GfxInstance instance, const GfxAdapterDescriptor* descriptor, GfxAdapter* outAdapter) const
{
    GfxResult validationResult = gfx::validator::validateInstanceRequestAdapter(instance, descriptor, outAdapter);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    auto* object = client::toObject<client::Instance>(instance);
    auto adapter = std::make_unique<client::Adapter>(object->connection);
    const GfxResult result = client::call<protocol::Command::InstanceRequestAdapter>(object->connection, object->id, adapter->id, descriptor, &adapter->description);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    describe(*adapter);
    *outAdapter = client::toHandle<GfxAdapter>(adapter.get());
    object->adapters.push_back(std::move(adapter));
    return GFX_RESULT_SUCCESS;
}

GfxResult SystemComponent::instanceEnumerateAdapters(GfxInstance instance, uint32_t* adapterCount, GfxAdapter* adapters) const
{
    GfxResult validationResult = gfx::validator::validateInstanceEnumerateAdapters(instance, adapterCount);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    auto* object = client::toObject<client::Instance>(instance);
    std::vector<std::unique_ptr<client::Adapter>> created;
    std::vector<uint64_t> ids;
    for (uint32_t i = 0; adapters && i < *adapterCount; ++i) {
        created.push_back(std::make_unique<client::Adapter>(object->connection));
        ids.push_back(created.back()->id);
    }
    uint32_t count = 0;
    std::vector<protocol::AdapterDescription> descriptions;
    const GfxResult result = client::call<protocol::Command::InstanceEnumerateAdapters>(object->connection, object->id, protocol::List<uint64_t>{ ids.data(), static_cast<uint32_t>(ids.size()) }, &count, &descriptions);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    if (!adapters) {
        *adapterCount = count;
        return GFX_RESULT_SUCCESS;
    }
    *adapterCount = static_cast<uint32_t>(std::min(descriptions.size(), created.size()));
    for (uint32_t i = 0; i < *adapterCount; ++i) {
        created[i]->description = std::move(descriptions[i]);
        describe(*created[i]);
        adapters[i] = client::toHandle<GfxAdapter>(created[i].get());
        object->adapters.push_back(std::move(created[i]));
    }
    return GFX_RESULT_SUCCESS;
}

// Adapter functions
GfxResult SystemComponent::adapterCreateDevice(GfxAdapter adapter, const GfxDeviceDescriptor* descriptor, GfxDevice* outDevice) const
{
    GfxResult validationResult = gfx::validator::validateAdapterCreateDevice(m_facts, adapter, descriptor, outDevice);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    auto* object = client::toObject<client::Adapter>(adapter);
    auto device = std::make_unique<client::Device>(object->connection);
    const GfxResult result = client::call<protocol::Command::AdapterCreateDevice>(object->connection, object->id, device->id, descriptor, &device->traits);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    device->enabledExtensions = client::copyNames(descriptor->enabledExtensions, descriptor->enabledExtensionCount);
    *outDevice = client::toHandle<GfxDevice>(device.release());
    return GFX_RESULT_SUCCESS;
}

GfxResult SystemComponent::adapterGetNativeHandle(GfxAdapter adapter, void** outHandle) const
{
    GfxResult validationResult = gfx::validator::validateAdapterGetNativeHandle(adapter, outHandle);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
}

GfxResult SystemComponent::adapterGetInfo(GfxAdapter adapter, GfxAdapterInfo* outInfo) const
{
    GfxResult validationResult = gfx::validator::validateAdapterGetInfo(adapter, outInfo);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    *outInfo = client::toObject<client::Adapter>(adapter)->info;
    return GFX_RESULT_SUCCESS;
}

GfxResult SystemComponent::adapterGetLimits(GfxAdapter adapter, GfxDeviceLimits* outLimits) const
{
    GfxResult validationResult = gfx::validator::validateAdapterGetLimits(adapter, outLimits);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::call<protocol::Command::AdapterGetLimits>(adapter, outLimits);
}

GfxResult SystemComponent::adapterEnumerateQueueFamilies(GfxAdapter adapter, uint32_t* queueFamilyCount, GfxQueueFamilyProperties* queueFamilies) const
{
    GfxResult validationResult = gfx::validator::validateAdapterEnumerateQueueFamilies(adapter, queueFamilyCount);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    const auto& families = client::toObject<client::Adapter>(adapter)->description.queueFamilies;
    return client::enumerate(families.data(), families.size(), queueFamilyCount, queueFamilies);
}

GfxResult SystemComponent::adapterGetQueueFamilySurfaceSupport(GfxAdapter adapter, uint32_t, GfxSurface surface, bool* outSupported) const
{
    GfxResult validationResult = gfx::validator::validateAdapterGetQueueFamilySurfaceSupport(adapter, surface, outSupported);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    // Every queue can present: presenting reads the image back to this machine
    *outSupported = true;
    return GFX_RESULT_SUCCESS;
}

GfxResult SystemComponent::adapterEnumerateExtensions(GfxAdapter adapter, uint32_t* extensionCount, const char** extensionNames) const
{
    GfxResult validationResult = gfx::validator::validateAdapterEnumerateExtensions(adapter, extensionCount);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    const auto& names = client::toObject<client::Adapter>(adapter)->extensionNames;
    return client::enumerate(names.data(), names.size(), extensionCount, extensionNames);
}

// Device functions
GfxResult SystemComponent::deviceDestroy(GfxDevice device) const
{
    GfxResult validationResult = gfx::validator::validateDeviceDestroy(device);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::destroy<protocol::Command::DeviceDestroy>(device);
}

GfxResult SystemComponent::deviceGetNativeHandle(GfxDevice device, void** outHandle) const
{
    GfxResult validationResult = gfx::validator::validateDeviceGetNativeHandle(device, outHandle);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
}

GfxResult SystemComponent::deviceGetQueue(GfxDevice device, GfxQueue* outQueue) const
{
    GfxResult validationResult = gfx::validator::validateDeviceGetQueue(device, outQueue);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    auto* object = client::toObject<client::Device>(device);
    if (!object->queues.empty()) {
        *outQueue = client::toHandle<GfxQueue>(object->queues.front().get());
        return GFX_RESULT_SUCCESS;
    }
    auto queue = std::make_unique<client::Queue>(object->connection);
    queue->deviceId = object->id;
    const GfxResult result = client::call<protocol::Command::DeviceGetQueue>(object->connection, object->id, queue->id, &queue->info);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    *outQueue = client::toHandle<GfxQueue>(queue.get());
    object->queues.push_back(std::move(queue));
    return GFX_RESULT_SUCCESS;
}

GfxResult SystemComponent::deviceGetQueueByIndex(GfxDevice device, uint32_t queueFamilyIndex, uint32_t queueIndex, GfxQueue* outQueue) const
{
    GfxResult validationResult = gfx::validator::validateDeviceGetQueueByIndex(device, outQueue);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    auto* object = client::toObject<client::Device>(device);
    auto queue = std::make_unique<client::Queue>(object->connection);
    queue->deviceId = object->id;
    const GfxResult result = client::call<protocol::Command::DeviceGetQueueByIndex>(object->connection, object->id, queue->id, queueFamilyIndex, queueIndex, &queue->info);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    *outQueue = client::toHandle<GfxQueue>(queue.get());
    object->queues.push_back(std::move(queue));
    return GFX_RESULT_SUCCESS;
}

GfxResult SystemComponent::deviceWaitIdle(GfxDevice device) const
{
    GfxResult validationResult = gfx::validator::validateDeviceWaitIdle(device);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::call<protocol::Command::DeviceWaitIdle>(device);
}

GfxResult SystemComponent::deviceGetLimits(GfxDevice device, GfxDeviceLimits* outLimits) const
{
    GfxResult validationResult = gfx::validator::validateDeviceGetLimits(device, outLimits);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::call<protocol::Command::DeviceGetLimits>(device, outLimits);
}

GfxResult SystemComponent::deviceSupportsShaderFormat(GfxDevice device, GfxShaderSourceType format, bool* outSupported) const
{
    GfxResult validationResult = gfx::validator::validateDeviceSupportsShaderFormat(device, outSupported);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::call<protocol::Command::DeviceSupportsShaderFormat>(device, format, outSupported);
}

GfxResult SystemComponent::deviceSupportsFormat(GfxDevice device, GfxFormat format, bool* outSupported) const
{
    GfxResult validationResult = gfx::validator::validateDeviceSupportsFormat(device, outSupported);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    *outSupported = m_facts.isFormatSupported(device, format);
    return GFX_RESULT_SUCCESS;
}

// Queue functions
GfxResult SystemComponent::queueSubmit(GfxQueue queue, const GfxSubmitDescriptor* submitDescriptor) const
{
    GfxResult validationResult = gfx::validator::validateQueueSubmit(m_facts, queue, submitDescriptor);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    const GfxResult result = client::send<protocol::Command::QueueSubmit>(queue, submitDescriptor);
    client::toObject(queue)->connection.flush();
    return result;
}

GfxResult SystemComponent::queueGetInfo(GfxQueue queue, GfxQueueInfo* outInfo) const
{
    GfxResult validationResult = gfx::validator::validateQueueGetInfo(queue, outInfo);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    *outInfo = client::toObject<client::Queue>(queue)->info;
    return GFX_RESULT_SUCCESS;
}

GfxResult SystemComponent::queueGetNativeHandle(GfxQueue queue, void** outHandle) const
{
    GfxResult validationResult = gfx::validator::validateQueueGetNativeHandle(queue, outHandle);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
}

GfxResult SystemComponent::queueWriteBuffer(GfxQueue queue, GfxBuffer buffer, uint64_t offset, const void* data, uint64_t size) const
{
    GfxResult validationResult = gfx::validator::validateQueueWriteBuffer(m_facts, queue, buffer, data);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::send<protocol::Command::QueueWriteBuffer>(queue, buffer, offset, protocol::Bytes{ data, size });
}

GfxResult SystemComponent::queueWriteTexture(GfxQueue queue, const GfxWriteTextureDescriptor* descriptor, const void* data, uint64_t dataSize) const
{
    GfxResult validationResult = gfx::validator::validateQueueWriteTexture(m_facts, queue, descriptor, data);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::send<protocol::Command::QueueWriteTexture>(queue, descriptor, protocol::Bytes{ data, dataSize });
}

GfxResult SystemComponent::queueWaitIdle(GfxQueue queue) const
{
    GfxResult validationResult = gfx::validator::validateQueueWaitIdle(queue);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return client::call<protocol::Command::QueueWaitIdle>(queue);
}

} // namespace gfx::backend::remote::component
