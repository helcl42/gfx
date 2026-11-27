#include "Backend.h"

#include "Connection.h"
#include "Encoder.h"
#include "Objects.h"
#include "Presenter.h"

#include "common/Logger.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <memory>

namespace gfx::backend::remote {

namespace {

    // Only a synchronous connection learns whether the server could create it
    template <typename T = Object, typename Parent, typename D, typename H>
    GfxResult create(Command command, Parent parentHandle, const D* descriptor, H* out)
    {
        Object* parent = toObject(parentHandle);
        auto object = std::make_unique<T>(parent->connection);
        const GfxResult result = parent->connection.post(command, [&](Writer& writer) {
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
    GfxResult destroy(Command command, H handle)
    {
        Object* object = toObject(handle);
        const GfxResult result = object->connection.post(command, [&](Writer& writer) { writer.value(object->id); });
        delete object;
        return result;
    }

    template <typename H, typename... Args>
    GfxResult send(Command command, H handle, const Args&... args)
    {
        Object* object = toObject(handle);
        return object->connection.post(command, [&](Writer& writer) {
            writer.value(object->id);
            (writer.value(args), ...);
        });
    }

    template <typename D>
    GfxResult record(Command command, GfxCommandEncoder encoder, const D* descriptor)
    {
        Object* object = toObject(encoder);
        return object->connection.post(command, [&](Writer& writer) {
            writer.value(object->id);
            encode(writer, descriptor);
        });
    }

    template <typename H, typename... Args>
    GfxResult call(Command command, H handle, const Args&... args)
    {
        Object* object = toObject(handle);
        return object->connection.call(command, [&](Writer& writer) {
            writer.value(object->id);
            (writer.value(args), ...);
        });
    }

    template <typename T, typename H>
    GfxResult query(Command command, H handle, T* out)
    {
        Object* object = toObject(handle);
        return object->connection.call(command, [&](Writer& writer) { writer.value(object->id); }, [&](Reader& reader) { reader.value(*out); });
    }

    bool enables(const char* const* extensions, uint32_t count, const char* name)
    {
        return extensions && std::any_of(extensions, extensions + count, [&](const char* extension) { return extension && std::strcmp(extension, name) == 0; });
    }

    std::string readString(Reader& reader)
    {
        const auto length = reader.value<uint32_t>();
        if (length == NULL_STRING) {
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
    void writeHandles(Writer& writer, const T* handles, uint32_t count)
    {
        writer.value(count);
        Encoder(writer).handles(handles, count);
    }

    void writeValues(Writer& writer, const uint32_t* values, uint32_t count)
    {
        writer.value(count);
        Encoder(writer).values(values, count);
    }

    // GFX_REMOTE_STATS logs the presents of each second
    void count(Swapchain& swapchain, std::chrono::steady_clock::duration blocked, uint32_t frames, uint64_t encodedBytes)
    {
        static const bool enabled = std::getenv("GFX_REMOTE_STATS") != nullptr;
        if (!enabled) {
            return;
        }
        PresentStatistics& statistics = swapchain.statistics;
        ++statistics.presents;
        statistics.frames += frames;
        statistics.frameBytes += uint64_t{ frames } * swapchain.frame.size();
        statistics.encodedBytes += encodedBytes;
        statistics.blocked += blocked;

        const auto now = std::chrono::steady_clock::now();
        const double seconds = std::chrono::duration<double>(now - statistics.start).count();
        if (seconds < 1.0 || statistics.frames == 0) {
            return;
        }
        const Traffic traffic = swapchain.connection.traffic();
        const double presents = statistics.presents;
        common::Logger::instance().logInfo("remote: {:.1f} fps, present blocks {:.1f} ms, down {:.2f} MB/s (frames encoded to {:.1f}%), up {:.2f} MB/s, {:.1f} calls per frame",
            statistics.frames / seconds,
            std::chrono::duration<double, std::milli>(statistics.blocked).count() / presents,
            (traffic.received - statistics.traffic.received) / seconds / 1e6,
            100.0 * statistics.encodedBytes / statistics.frameBytes,
            (traffic.sent - statistics.traffic.sent) / seconds / 1e6,
            (traffic.calls - statistics.traffic.calls) / presents);
        statistics = { now, traffic };
    }

    // Takes the oldest frame on its way into the swapchain's copy of the window
    GfxResult receiveFrame(Swapchain& swapchain, uint64_t& encodedBytes)
    {
        const uint32_t request = swapchain.presents.front();
        swapchain.presents.pop_front();
        return swapchain.connection.collect(request, [&](Reader& reader) {
            const size_t size = reader.remaining();
            const uint8_t* encoded = reader.view(size);
            if (!swapchain.decoder->decode(encoded, size, swapchain.frame.data())) {
                reader.fail();
                return;
            }
            encodedBytes += size;
        });
    }

} // namespace

// Global functions
GfxResult Backend::enumerateInstanceExtensions(uint32_t* extensionCount, const char** extensionNames) const
{
    static const char* const names[] = { GFX_INSTANCE_EXTENSION_SURFACE, GFX_INSTANCE_EXTENSION_DEBUG };
    return enumerate(names, std::size(names), extensionCount, extensionNames);
}

GfxResult Backend::createInstance(const GfxInstanceDescriptor* descriptor, GfxInstance* outInstance) const
{
    auto connection = Connection::open();
    if (!connection) {
        return GFX_RESULT_ERROR_BACKEND_NOT_LOADED;
    }
    auto instance = std::make_unique<Instance>(std::move(connection));
    const GfxResult result = instance->connection.call(Command::CreateInstance, [&](Writer& writer) {
        writer.value(instance->id);
        encode(writer, descriptor);
    });
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    instance->surfaceEnabled = enables(descriptor->enabledExtensions, descriptor->enabledExtensionCount, GFX_INSTANCE_EXTENSION_SURFACE);
    *outInstance = toHandle<GfxInstance>(instance.release());
    return GFX_RESULT_SUCCESS;
}

// Instance functions
GfxResult Backend::instanceDestroy(GfxInstance instance) const
{
    auto* object = toObject<Instance>(instance);
    const GfxResult result = call(Command::InstanceDestroy, instance);
    delete object;
    return result;
}

GfxResult Backend::instanceGetNativeHandle(GfxInstance, void**) const
{
    return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
}

GfxResult Backend::instanceRequestAdapter(GfxInstance instance, const GfxAdapterDescriptor* descriptor, GfxAdapter* outAdapter) const
{
    auto* object = toObject<Instance>(instance);
    auto adapter = std::make_unique<Adapter>(object->connection);
    const GfxResult result = object->connection.call(Command::InstanceRequestAdapter, [&](Writer& writer) {
        writer.value(object->id);
        writer.value(adapter->id);
        encode(writer, descriptor);
    });
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    *outAdapter = toHandle<GfxAdapter>(adapter.get());
    object->adapters.push_back(std::move(adapter));
    return GFX_RESULT_SUCCESS;
}

GfxResult Backend::instanceEnumerateAdapters(GfxInstance instance, uint32_t* adapterCount, GfxAdapter* adapters) const
{
    auto* object = toObject<Instance>(instance);
    std::vector<std::unique_ptr<Adapter>> created;
    for (uint32_t i = 0; adapters && i < *adapterCount; ++i) {
        created.push_back(std::make_unique<Adapter>(object->connection));
    }
    uint32_t count = 0;
    const GfxResult result = object->connection.call(
        Command::InstanceEnumerateAdapters,
        [&](Writer& writer) {
            writer.value(object->id);
            writer.value(static_cast<uint32_t>(created.size()));
            for (const auto& adapter : created) {
                writer.value(adapter->id);
            }
        },
        [&](Reader& reader) { reader.value(count); });
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    *adapterCount = count;
    for (uint32_t i = 0; adapters && i < count; ++i) {
        adapters[i] = toHandle<GfxAdapter>(created[i].get());
        object->adapters.push_back(std::move(created[i]));
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult Backend::instanceCreateSurface(GfxInstance instance, const GfxSurfaceDescriptor* descriptor, GfxSurface* outSurface) const
{
    auto* object = toObject<Instance>(instance);
    if (!descriptor) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    if (!object->surfaceEnabled) {
        return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
    }
    if (!object->presenter) {
        object->presenter = Presenter::create();
        if (!object->presenter) {
            return GFX_RESULT_ERROR_BACKEND_NOT_LOADED;
        }
    }
    GfxSurface local = nullptr;
    const GfxResult result = gfxInstanceCreateSurface(object->presenter->instance(), descriptor, &local);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    *outSurface = toHandle<GfxSurface>(new Surface(object->connection, *object->presenter, local));
    return GFX_RESULT_SUCCESS;
}

// Adapter functions
GfxResult Backend::adapterCreateDevice(GfxAdapter adapter, const GfxDeviceDescriptor* descriptor, GfxDevice* outDevice) const
{
    auto* object = toObject<Adapter>(adapter);
    auto device = std::make_unique<Device>(object->connection);
    const GfxResult result = object->connection.call(
        Command::AdapterCreateDevice,
        [&](Writer& writer) {
            writer.value(object->id);
            writer.value(device->id);
            encode(writer, descriptor);
        },
        [&](Reader& reader) { reader.value(device->accessFlags); });
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    device->swapchainEnabled = enables(descriptor->enabledExtensions, descriptor->enabledExtensionCount, GFX_DEVICE_EXTENSION_SWAPCHAIN);
    *outDevice = toHandle<GfxDevice>(device.release());
    return GFX_RESULT_SUCCESS;
}

GfxResult Backend::adapterGetNativeHandle(GfxAdapter, void**) const
{
    return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
}

GfxResult Backend::adapterGetInfo(GfxAdapter adapter, GfxAdapterInfo* outInfo) const
{
    auto* object = toObject<Adapter>(adapter);
    if (!object->info.name) {
        const GfxResult result = object->connection.call(
            Command::AdapterGetInfo, [&](Writer& writer) { writer.value(object->id); },
            [&](Reader& reader) {
                object->name = readString(reader);
                object->driverDescription = readString(reader);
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

GfxResult Backend::adapterGetLimits(GfxAdapter adapter, GfxDeviceLimits* outLimits) const
{
    return query(Command::AdapterGetLimits, adapter, outLimits);
}

GfxResult Backend::adapterEnumerateQueueFamilies(GfxAdapter adapter, uint32_t* queueFamilyCount, GfxQueueFamilyProperties* queueFamilies) const
{
    auto* object = toObject<Adapter>(adapter);
    std::vector<GfxQueueFamilyProperties> families;
    const GfxResult result = object->connection.call(
        Command::AdapterEnumerateQueueFamilies, [&](Writer& writer) { writer.value(object->id); },
        [&](Reader& reader) {
            families.resize(std::min<size_t>(reader.value<uint32_t>(), reader.remaining() / sizeof(GfxQueueFamilyProperties)));
            reader.bytes(families.data(), sizeof(GfxQueueFamilyProperties) * families.size());
        });
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    return enumerate(families.data(), families.size(), queueFamilyCount, queueFamilies);
}

GfxResult Backend::adapterGetQueueFamilySurfaceSupport(GfxAdapter, uint32_t, GfxSurface surface, bool* outSupported) const
{
    if (!surface || !outSupported) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    // Every queue can present: presenting reads the image back to this machine
    *outSupported = true;
    return GFX_RESULT_SUCCESS;
}

GfxResult Backend::adapterEnumerateExtensions(GfxAdapter adapter, uint32_t* extensionCount, const char** extensionNames) const
{
    auto* object = toObject<Adapter>(adapter);
    if (object->extensionNames.empty()) {
        const GfxResult result = object->connection.call(
            Command::AdapterEnumerateExtensions, [&](Writer& writer) { writer.value(object->id); },
            [&](Reader& reader) {
                const auto count = reader.value<uint32_t>();
                for (uint32_t i = 0; i < count && reader.ok(); ++i) {
                    object->extensions.push_back(readString(reader));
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
    return enumerate(object->extensionNames.data(), object->extensionNames.size(), extensionCount, extensionNames);
}

// Device functions
GfxResult Backend::deviceDestroy(GfxDevice device) const
{
    return destroy(Command::DeviceDestroy, device);
}

GfxResult Backend::deviceGetNativeHandle(GfxDevice, void**) const
{
    return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
}

GfxResult Backend::deviceGetQueue(GfxDevice device, GfxQueue* outQueue) const
{
    auto* object = toObject<Device>(device);
    if (!object->queues.empty()) {
        *outQueue = toHandle<GfxQueue>(object->queues.front().get());
        return GFX_RESULT_SUCCESS;
    }
    auto queue = std::make_unique<Queue>(object->connection);
    const GfxResult result = object->connection.call(
        Command::DeviceGetQueue,
        [&](Writer& writer) {
            writer.value(object->id);
            writer.value(queue->id);
        },
        [&](Reader& reader) { reader.value(queue->info); });
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    *outQueue = toHandle<GfxQueue>(queue.get());
    object->queues.push_back(std::move(queue));
    return GFX_RESULT_SUCCESS;
}

GfxResult Backend::deviceGetQueueByIndex(GfxDevice device, uint32_t queueFamilyIndex, uint32_t queueIndex, GfxQueue* outQueue) const
{
    auto* object = toObject<Device>(device);
    auto queue = std::make_unique<Queue>(object->connection);
    const GfxResult result = object->connection.call(
        Command::DeviceGetQueueByIndex,
        [&](Writer& writer) {
            writer.value(object->id);
            writer.value(queue->id);
            writer.value(queueFamilyIndex);
            writer.value(queueIndex);
        },
        [&](Reader& reader) { reader.value(queue->info); });
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    *outQueue = toHandle<GfxQueue>(queue.get());
    object->queues.push_back(std::move(queue));
    return GFX_RESULT_SUCCESS;
}

GfxResult Backend::deviceWaitIdle(GfxDevice device) const
{
    return call(Command::DeviceWaitIdle, device);
}

GfxResult Backend::deviceGetLimits(GfxDevice device, GfxDeviceLimits* outLimits) const
{
    return query(Command::DeviceGetLimits, device, outLimits);
}

GfxResult Backend::deviceSupportsShaderFormat(GfxDevice device, GfxShaderSourceType format, bool* outSupported) const
{
    Object* object = toObject(device);
    return object->connection.call(
        Command::DeviceSupportsShaderFormat,
        [&](Writer& writer) {
            writer.value(object->id);
            writer.value(format);
        },
        [&](Reader& reader) { reader.value(*outSupported); });
}

GfxResult Backend::deviceSupportsFormat(GfxDevice device, GfxFormat format, bool* outSupported) const
{
    Object* object = toObject(device);
    return object->connection.call(
        Command::DeviceSupportsFormat,
        [&](Writer& writer) {
            writer.value(object->id);
            writer.value(format);
        },
        [&](Reader& reader) { reader.value(*outSupported); });
}

// Queue functions
GfxResult Backend::queueSubmit(GfxQueue queue, const GfxSubmitDescriptor* submitDescriptor) const
{
    Object* object = toObject(queue);
    const GfxResult result = object->connection.post(Command::QueueSubmit, [&](Writer& writer) {
        writer.value(object->id);
        encode(writer, submitDescriptor);
    });
    object->connection.flush();
    return result;
}

GfxResult Backend::queueGetInfo(GfxQueue queue, GfxQueueInfo* outInfo) const
{
    *outInfo = toObject<Queue>(queue)->info;
    return GFX_RESULT_SUCCESS;
}

GfxResult Backend::queueGetNativeHandle(GfxQueue, void**) const
{
    return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
}

GfxResult Backend::queueWriteBuffer(GfxQueue queue, GfxBuffer buffer, uint64_t offset, const void* data, uint64_t size) const
{
    Object* object = toObject(queue);
    return object->connection.post(Command::QueueWriteBuffer, [&](Writer& writer) {
        writer.value(object->id);
        writer.value(objectId(buffer));
        writer.value(offset);
        writer.value(size);
        writer.value(data != nullptr);
        if (data) {
            writer.bytes(data, size);
        }
    });
}

GfxResult Backend::queueWriteTexture(GfxQueue queue, const GfxWriteTextureDescriptor* descriptor, const void* data, uint64_t dataSize) const
{
    Object* object = toObject(queue);
    return object->connection.post(Command::QueueWriteTexture, [&](Writer& writer) {
        writer.value(object->id);
        encode(writer, descriptor);
        writer.value(dataSize);
        writer.value(data != nullptr);
        if (data) {
            writer.bytes(data, dataSize);
        }
    });
}

GfxResult Backend::queueWaitIdle(GfxQueue queue) const
{
    return call(Command::QueueWaitIdle, queue);
}

// Surface functions
GfxResult Backend::surfaceDestroy(GfxSurface surface) const
{
    auto* object = toObject<Surface>(surface);
    const GfxResult result = gfxSurfaceDestroy(object->local);
    delete object;
    return result;
}

GfxResult Backend::surfaceGetInfo(GfxSurface surface, GfxAdapter, GfxSurfaceInfo* outInfo) const
{
    auto* object = toObject<Surface>(surface);
    return gfxSurfaceGetInfo(object->local, object->presenter.adapter(), outInfo);
}

GfxResult Backend::surfaceEnumerateSupportedFormats(GfxSurface surface, GfxAdapter, uint32_t* formatCount, GfxFormat* formats) const
{
    auto* object = toObject<Surface>(surface);
    return gfxSurfaceEnumerateSupportedFormats(object->local, object->presenter.adapter(), formatCount, formats);
}

GfxResult Backend::surfaceEnumerateSupportedPresentModes(GfxSurface surface, GfxAdapter, uint32_t* presentModeCount, GfxPresentMode* presentModes) const
{
    auto* object = toObject<Surface>(surface);
    return gfxSurfaceEnumerateSupportedPresentModes(object->local, object->presenter.adapter(), presentModeCount, presentModes);
}

// Swapchain functions
GfxResult Backend::deviceCreateSwapchain(GfxDevice device, const GfxSwapchainDescriptor* descriptor, GfxSwapchain* outSwapchain) const
{
    if (!descriptor || !descriptor->surface) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    auto* object = toObject<Device>(device);
    if (!object->swapchainEnabled) {
        return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
    }
    auto* surface = toObject<Surface>(descriptor->surface);
    auto swapchain = std::make_unique<Swapchain>(object->connection);
    swapchain->display = Display::create(surface->presenter, surface->local, *descriptor);
    if (!swapchain->display) {
        return GFX_RESULT_ERROR_UNKNOWN;
    }

    FrameEncoding encoding{};
    if (!parseFrameEncoding(std::getenv("GFX_REMOTE_ENCODING"), encoding)) {
        common::Logger::instance().logError("remote: no frame encoding is called {}", std::getenv("GFX_REMOTE_ENCODING"));
        return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
    }
    swapchain->frameBytesPerRow = frameBytesPerRow(descriptor->extent.width, descriptor->format);
    swapchain->decoder = createFrameDecoder(encoding, { descriptor->extent.width, descriptor->extent.height, swapchain->frameBytesPerRow, descriptor->format });
    if (!swapchain->decoder) {
        return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
    }
    swapchain->frame.resize(size_t{ swapchain->frameBytesPerRow } * descriptor->extent.height);

    const uint32_t imageCount = swapchain->display->info().imageCount;
    swapchain->info = {
        .extent = descriptor->extent,
        .format = descriptor->format,
        .imageCount = imageCount,
        .presentMode = descriptor->presentMode,
    };
    swapchain->imageIndex = imageCount - 1;
    swapchain->statistics = { std::chrono::steady_clock::now(), object->connection.traffic() };
    for (uint32_t i = 0; i < imageCount; ++i) {
        swapchain->views.push_back(std::make_unique<Object>(object->connection));
    }
    const GfxResult result = object->connection.post(Command::DeviceCreateSwapchain, [&](Writer& writer) {
        writer.value(object->id);
        writer.value(swapchain->id);
        writer.value(descriptor->extent);
        writer.value(descriptor->format);
        writer.value(descriptor->usage);
        writer.value(encoding);
        writer.value(imageCount);
        for (const auto& view : swapchain->views) {
            writer.value(view->id);
        }
    });
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    *outSwapchain = toHandle<GfxSwapchain>(swapchain.release());
    return GFX_RESULT_SUCCESS;
}

GfxResult Backend::swapchainDestroy(GfxSwapchain swapchain) const
{
    auto* object = toObject<Swapchain>(swapchain);
    for (const uint32_t request : object->presents) {
        object->connection.forget(request);
    }
    object->display.reset();
    return destroy(Command::SwapchainDestroy, swapchain);
}

GfxResult Backend::swapchainGetInfo(GfxSwapchain swapchain, GfxSwapchainInfo* outInfo) const
{
    *outInfo = toObject<Swapchain>(swapchain)->info;
    return GFX_RESULT_SUCCESS;
}

GfxResult Backend::swapchainAcquireNextImage(GfxSwapchain swapchain, uint64_t, GfxSemaphore imageAvailableSemaphore, GfxFence fence, uint32_t* outImageIndex) const
{
    auto* object = toObject<Swapchain>(swapchain);
    const GfxResult result = send(Command::SwapchainAcquireNextImage, swapchain, objectId(imageAvailableSemaphore), objectId(fence));
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    object->imageIndex = (object->imageIndex + 1) % object->info.imageCount;
    *outImageIndex = object->imageIndex;
    return GFX_RESULT_SUCCESS;
}

GfxResult Backend::swapchainGetTextureView(GfxSwapchain swapchain, uint32_t imageIndex, GfxTextureView* outView) const
{
    auto* object = toObject<Swapchain>(swapchain);
    if (imageIndex >= object->views.size()) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    *outView = toHandle<GfxTextureView>(object->views[imageIndex].get());
    return GFX_RESULT_SUCCESS;
}

GfxResult Backend::swapchainGetCurrentTextureView(GfxSwapchain swapchain, GfxTextureView* outView) const
{
    return swapchainGetTextureView(swapchain, toObject<Swapchain>(swapchain)->imageIndex, outView);
}

// The frame of a present comes back while the app renders the next ones; each present shows the newest frame
// that has arrived, and waits only when PRESENTS_IN_FLIGHT are on their way. A synchronous connection waits for its own
GfxResult Backend::swapchainPresent(GfxSwapchain swapchain, const GfxPresentDescriptor* presentDescriptor) const
{
    auto* object = toObject<Swapchain>(swapchain);
    const auto start = std::chrono::steady_clock::now();
    uint32_t frames = 0;
    uint64_t encodedBytes = 0;
    GfxResult result = GFX_RESULT_SUCCESS;
    while (result == GFX_RESULT_SUCCESS && object->presents.size() >= PRESENTS_IN_FLIGHT) {
        result = receiveFrame(*object, encodedBytes);
        ++frames;
    }
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    const auto blocked = std::chrono::steady_clock::now() - start;

    object->presents.push_back(object->connection.request(Command::SwapchainPresent, [&](Writer& writer) {
        writer.value(object->id);
        writer.value(object->imageIndex);
        writeHandles(writer, presentDescriptor ? presentDescriptor->waitSemaphores : nullptr, presentDescriptor ? presentDescriptor->waitSemaphoreCount : 0);
    }));
    const bool waitForOwn = object->connection.synchronous();
    while (result == GFX_RESULT_SUCCESS && !object->presents.empty() && (waitForOwn || object->connection.arrived(object->presents.front()))) {
        result = receiveFrame(*object, encodedBytes);
        ++frames;
    }
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    count(*object, waitForOwn ? std::chrono::steady_clock::now() - start : blocked, frames, encodedBytes);
    return frames > 0 ? object->display->show(object->frame.data(), object->frameBytesPerRow) : GFX_RESULT_SUCCESS;
}

// Buffer functions
GfxResult Backend::deviceCreateBuffer(GfxDevice device, const GfxBufferDescriptor* descriptor, GfxBuffer* outBuffer) const
{
    const GfxResult result = create<Buffer>(Command::DeviceCreateBuffer, device, descriptor, outBuffer);
    if (result == GFX_RESULT_SUCCESS && descriptor) {
        toObject<Buffer>(*outBuffer)->info = { descriptor->size, descriptor->usage, descriptor->memoryProperties };
    }
    return result;
}

GfxResult Backend::deviceImportBuffer(GfxDevice, const GfxBufferImportDescriptor*, GfxBuffer*) const
{
    return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
}

GfxResult Backend::bufferDestroy(GfxBuffer buffer) const
{
    return destroy(Command::BufferDestroy, buffer);
}

GfxResult Backend::bufferGetInfo(GfxBuffer buffer, GfxBufferInfo* outInfo) const
{
    *outInfo = toObject<Buffer>(buffer)->info;
    return GFX_RESULT_SUCCESS;
}

GfxResult Backend::bufferGetNativeHandle(GfxBuffer, void**) const
{
    return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
}

GfxResult Backend::bufferMap(GfxBuffer buffer, uint64_t offset, uint64_t size, void** outMappedPointer) const
{
    auto* object = toObject<Buffer>(buffer);
    if (offset > object->info.size) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    // The client's copy starts as the buffer's contents, so writing part of it keeps the rest
    const uint64_t length = size == GFX_WHOLE_SIZE ? object->info.size - offset : size;
    const GfxResult result = object->connection.call(
        Command::BufferMap,
        [&](Writer& writer) {
            writer.value(object->id);
            writer.value(offset);
            writer.value(length);
        },
        [&](Reader& reader) {
            object->mapping.resize(length);
            reader.bytes(object->mapping.data(), length);
        });
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    object->mappingOffset = offset;
    *outMappedPointer = object->mapping.data();
    return GFX_RESULT_SUCCESS;
}

GfxResult Backend::bufferMapAsync(GfxBuffer buffer, uint64_t offset, uint64_t size, void** outMappedPointer) const
{
    return bufferMap(buffer, offset, size, outMappedPointer);
}

GfxResult Backend::bufferUnmap(GfxBuffer buffer) const
{
    auto* object = toObject<Buffer>(buffer);
    const GfxResult result = object->connection.post(Command::BufferUnmap, [&](Writer& writer) {
        writer.value(object->id);
        writer.value(uint64_t{ object->mapping.size() });
        writer.bytes(object->mapping.data(), object->mapping.size());
    });
    object->mapping.clear();
    return result;
}

GfxResult Backend::bufferFlushMappedRange(GfxBuffer buffer, uint64_t offset, uint64_t size) const
{
    auto* object = toObject<Buffer>(buffer);
    const uint64_t end = object->mappingOffset + object->mapping.size();
    const uint64_t length = size == GFX_WHOLE_SIZE ? end - offset : size;
    if (offset < object->mappingOffset || offset > end || length > end - offset) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return object->connection.post(Command::BufferFlushMappedRange, [&](Writer& writer) {
        writer.value(object->id);
        writer.value(offset);
        writer.value(length);
        writer.bytes(object->mapping.data() + (offset - object->mappingOffset), length);
    });
}

GfxResult Backend::bufferInvalidateMappedRange(GfxBuffer buffer, uint64_t offset, uint64_t size) const
{
    auto* object = toObject<Buffer>(buffer);
    const uint64_t end = object->mappingOffset + object->mapping.size();
    const uint64_t length = size == GFX_WHOLE_SIZE ? end - offset : size;
    if (offset < object->mappingOffset || offset > end || length > end - offset) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    return object->connection.call(
        Command::BufferInvalidateMappedRange,
        [&](Writer& writer) {
            writer.value(object->id);
            writer.value(offset);
            writer.value(length);
        },
        [&](Reader& reader) { reader.bytes(object->mapping.data() + (offset - object->mappingOffset), length); });
}

// Texture functions
GfxResult Backend::deviceCreateTexture(GfxDevice device, const GfxTextureDescriptor* descriptor, GfxTexture* outTexture) const
{
    const GfxResult result = create<Texture>(Command::DeviceCreateTexture, device, descriptor, outTexture);
    if (result == GFX_RESULT_SUCCESS && descriptor) {
        toObject<Texture>(*outTexture)->info = {
            .type = descriptor->type,
            .size = descriptor->size,
            .arrayLayerCount = descriptor->arrayLayerCount,
            .mipLevelCount = descriptor->mipLevelCount,
            .sampleCount = descriptor->sampleCount,
            .format = descriptor->format,
            .usage = descriptor->usage,
        };
    }
    return result;
}

GfxResult Backend::deviceImportTexture(GfxDevice, const GfxTextureImportDescriptor*, GfxTexture*) const
{
    return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
}

GfxResult Backend::textureDestroy(GfxTexture texture) const
{
    return destroy(Command::TextureDestroy, texture);
}

GfxResult Backend::textureGetInfo(GfxTexture texture, GfxTextureInfo* outInfo) const
{
    *outInfo = toObject<Texture>(texture)->info;
    return GFX_RESULT_SUCCESS;
}

GfxResult Backend::textureGetNativeHandle(GfxTexture, void**) const
{
    return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
}

GfxResult Backend::textureGetLayout(GfxTexture texture, GfxTextureLayout* outLayout) const
{
    return query(Command::TextureGetLayout, texture, outLayout);
}

GfxResult Backend::textureCreateView(GfxTexture texture, const GfxTextureViewDescriptor* descriptor, GfxTextureView* outView) const
{
    return create(Command::TextureCreateView, texture, descriptor, outView);
}

// TextureView functions
GfxResult Backend::textureViewDestroy(GfxTextureView textureView) const
{
    return destroy(Command::TextureViewDestroy, textureView);
}

// Sampler functions
GfxResult Backend::deviceCreateSampler(GfxDevice device, const GfxSamplerDescriptor* descriptor, GfxSampler* outSampler) const
{
    return create(Command::DeviceCreateSampler, device, descriptor, outSampler);
}

GfxResult Backend::samplerDestroy(GfxSampler sampler) const
{
    return destroy(Command::SamplerDestroy, sampler);
}

// Shader functions
GfxResult Backend::deviceCreateShader(GfxDevice device, const GfxShaderDescriptor* descriptor, GfxShader* outShader) const
{
    return create(Command::DeviceCreateShader, device, descriptor, outShader);
}

GfxResult Backend::shaderDestroy(GfxShader shader) const
{
    return destroy(Command::ShaderDestroy, shader);
}

// BindGroupLayout functions
GfxResult Backend::deviceCreateBindGroupLayout(GfxDevice device, const GfxBindGroupLayoutDescriptor* descriptor, GfxBindGroupLayout* outLayout) const
{
    return create(Command::DeviceCreateBindGroupLayout, device, descriptor, outLayout);
}

GfxResult Backend::bindGroupLayoutDestroy(GfxBindGroupLayout bindGroupLayout) const
{
    return destroy(Command::BindGroupLayoutDestroy, bindGroupLayout);
}

// BindGroup functions
GfxResult Backend::deviceCreateBindGroup(GfxDevice device, const GfxBindGroupDescriptor* descriptor, GfxBindGroup* outBindGroup) const
{
    return create(Command::DeviceCreateBindGroup, device, descriptor, outBindGroup);
}

GfxResult Backend::bindGroupDestroy(GfxBindGroup bindGroup) const
{
    return destroy(Command::BindGroupDestroy, bindGroup);
}

// RenderPipeline functions
GfxResult Backend::deviceCreateRenderPipeline(GfxDevice device, const GfxRenderPipelineDescriptor* descriptor, GfxRenderPipeline* outPipeline) const
{
    return create(Command::DeviceCreateRenderPipeline, device, descriptor, outPipeline);
}

GfxResult Backend::renderPipelineDestroy(GfxRenderPipeline renderPipeline) const
{
    return destroy(Command::RenderPipelineDestroy, renderPipeline);
}

// ComputePipeline functions
GfxResult Backend::deviceCreateComputePipeline(GfxDevice device, const GfxComputePipelineDescriptor* descriptor, GfxComputePipeline* outPipeline) const
{
    return create(Command::DeviceCreateComputePipeline, device, descriptor, outPipeline);
}

GfxResult Backend::computePipelineDestroy(GfxComputePipeline computePipeline) const
{
    return destroy(Command::ComputePipelineDestroy, computePipeline);
}

// RenderPass functions
GfxResult Backend::deviceCreateRenderPass(GfxDevice device, const GfxRenderPassDescriptor* descriptor, GfxRenderPass* outRenderPass) const
{
    return create(Command::DeviceCreateRenderPass, device, descriptor, outRenderPass);
}

GfxResult Backend::renderPassDestroy(GfxRenderPass renderPass) const
{
    return destroy(Command::RenderPassDestroy, renderPass);
}

// Framebuffer functions
GfxResult Backend::deviceCreateFramebuffer(GfxDevice device, const GfxFramebufferDescriptor* descriptor, GfxFramebuffer* outFramebuffer) const
{
    return create(Command::DeviceCreateFramebuffer, device, descriptor, outFramebuffer);
}

GfxResult Backend::framebufferDestroy(GfxFramebuffer framebuffer) const
{
    return destroy(Command::FramebufferDestroy, framebuffer);
}

// CommandEncoder functions
GfxResult Backend::deviceCreateCommandEncoder(GfxDevice device, const GfxCommandEncoderDescriptor* descriptor, GfxCommandEncoder* outEncoder) const
{
    return create(Command::DeviceCreateCommandEncoder, device, descriptor, outEncoder);
}

GfxResult Backend::deviceCreateRenderBundleCommandEncoder(GfxDevice device, const GfxRenderBundleEncoderDescriptor* descriptor, GfxCommandEncoder* outEncoder) const
{
    return create(Command::DeviceCreateRenderBundleCommandEncoder, device, descriptor, outEncoder);
}

GfxResult Backend::commandEncoderDestroy(GfxCommandEncoder commandEncoder) const
{
    return destroy(Command::CommandEncoderDestroy, commandEncoder);
}

GfxResult Backend::commandEncoderBeginRenderPass(GfxCommandEncoder commandEncoder, const GfxRenderPassBeginDescriptor* beginDescriptor, GfxRenderPassEncoder* outRenderPass) const
{
    return create(Command::CommandEncoderBeginRenderPass, commandEncoder, beginDescriptor, outRenderPass);
}

GfxResult Backend::commandEncoderBeginComputePass(GfxCommandEncoder commandEncoder, const GfxComputePassBeginDescriptor* beginDescriptor, GfxComputePassEncoder* outComputePass) const
{
    return create(Command::CommandEncoderBeginComputePass, commandEncoder, beginDescriptor, outComputePass);
}

GfxResult Backend::commandEncoderCopyBufferToBuffer(GfxCommandEncoder commandEncoder, const GfxCopyBufferToBufferDescriptor* descriptor) const
{
    return record(Command::CommandEncoderCopyBufferToBuffer, commandEncoder, descriptor);
}

GfxResult Backend::commandEncoderCopyBufferToTexture(GfxCommandEncoder commandEncoder, const GfxCopyBufferToTextureDescriptor* descriptor) const
{
    return record(Command::CommandEncoderCopyBufferToTexture, commandEncoder, descriptor);
}

GfxResult Backend::commandEncoderCopyTextureToBuffer(GfxCommandEncoder commandEncoder, const GfxCopyTextureToBufferDescriptor* descriptor) const
{
    return record(Command::CommandEncoderCopyTextureToBuffer, commandEncoder, descriptor);
}

GfxResult Backend::commandEncoderCopyTextureToTexture(GfxCommandEncoder commandEncoder, const GfxCopyTextureToTextureDescriptor* descriptor) const
{
    return record(Command::CommandEncoderCopyTextureToTexture, commandEncoder, descriptor);
}

GfxResult Backend::commandEncoderBlitTextureToTexture(GfxCommandEncoder commandEncoder, const GfxBlitTextureToTextureDescriptor* descriptor) const
{
    return record(Command::CommandEncoderBlitTextureToTexture, commandEncoder, descriptor);
}

GfxResult Backend::commandEncoderPipelineBarrier(GfxCommandEncoder commandEncoder, const GfxPipelineBarrierDescriptor* descriptor) const
{
    return record(Command::CommandEncoderPipelineBarrier, commandEncoder, descriptor);
}

GfxResult Backend::commandEncoderGenerateMipmaps(GfxCommandEncoder commandEncoder, GfxTexture texture) const
{
    return send(Command::CommandEncoderGenerateMipmaps, commandEncoder, objectId(texture));
}

GfxResult Backend::commandEncoderGenerateMipmapsRange(GfxCommandEncoder commandEncoder, GfxTexture texture, uint32_t baseMipLevel, uint32_t levelCount) const
{
    return send(Command::CommandEncoderGenerateMipmapsRange, commandEncoder, objectId(texture), baseMipLevel, levelCount);
}

GfxResult Backend::commandEncoderWriteTimestamp(GfxCommandEncoder commandEncoder, GfxQuerySet querySet, uint32_t queryIndex) const
{
    return send(Command::CommandEncoderWriteTimestamp, commandEncoder, objectId(querySet), queryIndex);
}

GfxResult Backend::commandEncoderResetQuerySet(GfxCommandEncoder commandEncoder, GfxQuerySet querySet, uint32_t firstQuery, uint32_t queryCount) const
{
    return send(Command::CommandEncoderResetQuerySet, commandEncoder, objectId(querySet), firstQuery, queryCount);
}

GfxResult Backend::commandEncoderResolveQuerySet(GfxCommandEncoder commandEncoder, GfxQuerySet querySet, uint32_t firstQuery, uint32_t queryCount, GfxBuffer destinationBuffer, uint64_t destinationOffset) const
{
    return send(Command::CommandEncoderResolveQuerySet, commandEncoder, objectId(querySet), firstQuery, queryCount, objectId(destinationBuffer), destinationOffset);
}

GfxResult Backend::commandEncoderEnd(GfxCommandEncoder commandEncoder) const
{
    return send(Command::CommandEncoderEnd, commandEncoder);
}

GfxResult Backend::commandEncoderBegin(GfxCommandEncoder commandEncoder) const
{
    return send(Command::CommandEncoderBegin, commandEncoder);
}

// RenderPassEncoder functions
GfxResult Backend::renderPassEncoderSetPipeline(GfxRenderPassEncoder renderPassEncoder, GfxRenderPipeline pipeline) const
{
    return send(Command::RenderPassEncoderSetPipeline, renderPassEncoder, objectId(pipeline));
}

GfxResult Backend::renderPassEncoderSetBindGroup(GfxRenderPassEncoder renderPassEncoder, uint32_t index, GfxBindGroup bindGroup, const uint32_t* dynamicOffsets, uint32_t dynamicOffsetCount) const
{
    Object* object = toObject(renderPassEncoder);
    return object->connection.post(Command::RenderPassEncoderSetBindGroup, [&](Writer& writer) {
        writer.value(object->id);
        writer.value(index);
        writer.value(objectId(bindGroup));
        writeValues(writer, dynamicOffsets, dynamicOffsetCount);
    });
}

GfxResult Backend::renderPassEncoderSetVertexBuffer(GfxRenderPassEncoder renderPassEncoder, uint32_t slot, GfxBuffer buffer, uint64_t offset, uint64_t size) const
{
    return send(Command::RenderPassEncoderSetVertexBuffer, renderPassEncoder, slot, objectId(buffer), offset, size);
}

GfxResult Backend::renderPassEncoderSetIndexBuffer(GfxRenderPassEncoder renderPassEncoder, GfxBuffer buffer, GfxIndexFormat format, uint64_t offset, uint64_t size) const
{
    return send(Command::RenderPassEncoderSetIndexBuffer, renderPassEncoder, objectId(buffer), format, offset, size);
}

GfxResult Backend::renderPassEncoderSetViewport(GfxRenderPassEncoder renderPassEncoder, const GfxViewport* viewport) const
{
    return send(Command::RenderPassEncoderSetViewport, renderPassEncoder, *viewport);
}

GfxResult Backend::renderPassEncoderSetScissorRect(GfxRenderPassEncoder renderPassEncoder, const GfxScissorRect* scissor) const
{
    return send(Command::RenderPassEncoderSetScissorRect, renderPassEncoder, *scissor);
}

GfxResult Backend::renderPassEncoderSetBlendConstant(GfxRenderPassEncoder renderPassEncoder, const GfxColor* color) const
{
    return send(Command::RenderPassEncoderSetBlendConstant, renderPassEncoder, *color);
}

GfxResult Backend::renderPassEncoderSetStencilReference(GfxRenderPassEncoder renderPassEncoder, uint32_t reference) const
{
    return send(Command::RenderPassEncoderSetStencilReference, renderPassEncoder, reference);
}

GfxResult Backend::renderPassEncoderDraw(GfxRenderPassEncoder renderPassEncoder, uint32_t vertexCount, uint32_t instanceCount, uint32_t firstVertex, uint32_t firstInstance) const
{
    return send(Command::RenderPassEncoderDraw, renderPassEncoder, vertexCount, instanceCount, firstVertex, firstInstance);
}

GfxResult Backend::renderPassEncoderDrawIndexed(GfxRenderPassEncoder renderPassEncoder, uint32_t indexCount, uint32_t instanceCount, uint32_t firstIndex, int32_t baseVertex, uint32_t firstInstance) const
{
    return send(Command::RenderPassEncoderDrawIndexed, renderPassEncoder, indexCount, instanceCount, firstIndex, baseVertex, firstInstance);
}

GfxResult Backend::renderPassEncoderDrawIndirect(GfxRenderPassEncoder renderPassEncoder, GfxBuffer indirectBuffer, uint64_t indirectOffset) const
{
    return send(Command::RenderPassEncoderDrawIndirect, renderPassEncoder, objectId(indirectBuffer), indirectOffset);
}

GfxResult Backend::renderPassEncoderDrawIndexedIndirect(GfxRenderPassEncoder renderPassEncoder, GfxBuffer indirectBuffer, uint64_t indirectOffset) const
{
    return send(Command::RenderPassEncoderDrawIndexedIndirect, renderPassEncoder, objectId(indirectBuffer), indirectOffset);
}

GfxResult Backend::renderPassEncoderBeginOcclusionQuery(GfxRenderPassEncoder renderPassEncoder, GfxQuerySet querySet, uint32_t queryIndex) const
{
    return send(Command::RenderPassEncoderBeginOcclusionQuery, renderPassEncoder, objectId(querySet), queryIndex);
}

GfxResult Backend::renderPassEncoderEndOcclusionQuery(GfxRenderPassEncoder renderPassEncoder) const
{
    return send(Command::RenderPassEncoderEndOcclusionQuery, renderPassEncoder);
}

GfxResult Backend::renderPassEncoderEnd(GfxRenderPassEncoder renderPassEncoder) const
{
    return destroy(Command::RenderPassEncoderEnd, renderPassEncoder);
}

GfxResult Backend::renderPassEncoderExecuteBundles(GfxRenderPassEncoder renderPassEncoder, const GfxCommandEncoder* bundleEncoders, uint32_t bundleCount) const
{
    Object* object = toObject(renderPassEncoder);
    return object->connection.post(Command::RenderPassEncoderExecuteBundles, [&](Writer& writer) {
        writer.value(object->id);
        writeHandles(writer, bundleEncoders, bundleCount);
    });
}

// ComputePassEncoder functions
GfxResult Backend::computePassEncoderSetPipeline(GfxComputePassEncoder computePassEncoder, GfxComputePipeline pipeline) const
{
    return send(Command::ComputePassEncoderSetPipeline, computePassEncoder, objectId(pipeline));
}

GfxResult Backend::computePassEncoderSetBindGroup(GfxComputePassEncoder computePassEncoder, uint32_t index, GfxBindGroup bindGroup, const uint32_t* dynamicOffsets, uint32_t dynamicOffsetCount) const
{
    Object* object = toObject(computePassEncoder);
    return object->connection.post(Command::ComputePassEncoderSetBindGroup, [&](Writer& writer) {
        writer.value(object->id);
        writer.value(index);
        writer.value(objectId(bindGroup));
        writeValues(writer, dynamicOffsets, dynamicOffsetCount);
    });
}

GfxResult Backend::computePassEncoderDispatch(GfxComputePassEncoder computePassEncoder, uint32_t workgroupCountX, uint32_t workgroupCountY, uint32_t workgroupCountZ) const
{
    return send(Command::ComputePassEncoderDispatch, computePassEncoder, workgroupCountX, workgroupCountY, workgroupCountZ);
}

GfxResult Backend::computePassEncoderDispatchIndirect(GfxComputePassEncoder computePassEncoder, GfxBuffer indirectBuffer, uint64_t indirectOffset) const
{
    return send(Command::ComputePassEncoderDispatchIndirect, computePassEncoder, objectId(indirectBuffer), indirectOffset);
}

GfxResult Backend::computePassEncoderEnd(GfxComputePassEncoder computePassEncoder) const
{
    return destroy(Command::ComputePassEncoderEnd, computePassEncoder);
}

// Fence functions
GfxResult Backend::deviceCreateFence(GfxDevice device, const GfxFenceDescriptor* descriptor, GfxFence* outFence) const
{
    return create(Command::DeviceCreateFence, device, descriptor, outFence);
}

GfxResult Backend::fenceDestroy(GfxFence fence) const
{
    return destroy(Command::FenceDestroy, fence);
}

GfxResult Backend::fenceGetStatus(GfxFence fence, bool* isSignaled) const
{
    return query(Command::FenceGetStatus, fence, isSignaled);
}

GfxResult Backend::fenceWait(GfxFence fence, uint64_t timeoutNs) const
{
    return call(Command::FenceWait, fence, timeoutNs);
}

GfxResult Backend::fenceReset(GfxFence fence) const
{
    return send(Command::FenceReset, fence);
}

// Semaphore functions
GfxResult Backend::deviceCreateSemaphore(GfxDevice device, const GfxSemaphoreDescriptor* descriptor, GfxSemaphore* outSemaphore) const
{
    const GfxResult result = create<Semaphore>(Command::DeviceCreateSemaphore, device, descriptor, outSemaphore);
    if (result == GFX_RESULT_SUCCESS && descriptor) {
        toObject<Semaphore>(*outSemaphore)->type = descriptor->type;
    }
    return result;
}

GfxResult Backend::semaphoreDestroy(GfxSemaphore semaphore) const
{
    return destroy(Command::SemaphoreDestroy, semaphore);
}

GfxResult Backend::semaphoreGetType(GfxSemaphore semaphore, GfxSemaphoreType* outType) const
{
    *outType = toObject<Semaphore>(semaphore)->type;
    return GFX_RESULT_SUCCESS;
}

GfxResult Backend::semaphoreSignal(GfxSemaphore semaphore, uint64_t value) const
{
    return send(Command::SemaphoreSignal, semaphore, value);
}

GfxResult Backend::semaphoreWait(GfxSemaphore semaphore, uint64_t value, uint64_t timeoutNs) const
{
    return call(Command::SemaphoreWait, semaphore, value, timeoutNs);
}

GfxResult Backend::semaphoreGetValue(GfxSemaphore semaphore, uint64_t* outValue) const
{
    return query(Command::SemaphoreGetValue, semaphore, outValue);
}

// QuerySet functions
GfxResult Backend::deviceCreateQuerySet(GfxDevice device, const GfxQuerySetDescriptor* descriptor, GfxQuerySet* outQuerySet) const
{
    return create(Command::DeviceCreateQuerySet, device, descriptor, outQuerySet);
}

GfxResult Backend::querySetDestroy(GfxQuerySet querySet) const
{
    return destroy(Command::QuerySetDestroy, querySet);
}

// Helper functions
GfxAccessFlags Backend::getAccessFlagsForLayout(GfxDevice device, GfxTextureLayout layout) const
{
    if (layout >= TEXTURE_LAYOUT_COUNT) {
        return GFX_ACCESS_NONE;
    }
    return toObject<Device>(device)->accessFlags[layout];
}

} // namespace gfx::backend::remote
