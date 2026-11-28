#include "Server.h"

#include "Dispatch.h"

#include <algorithm>
#include <vector>

namespace gfx::backend::remote::server {

namespace {

    // Leaves out the extensions only a window needs, so the server runs without a display
    void dropExtension(const char**& names, uint32_t& count, const char* dropped, std::vector<const char*>& storage)
    {
        storage.clear();
        for (uint32_t i = 0; i < count; ++i) {
            if (std::strcmp(names[i], dropped) != 0) {
                storage.push_back(names[i]);
            }
        }
        names = storage.data();
        count = static_cast<uint32_t>(storage.size());
    }

} // namespace

void Server::createInstance(protocol::Reader& reader)
{
    const auto id = reader.value<uint64_t>();
    GfxInstanceDescriptor descriptor{};
    const GfxInstanceDescriptor* decoded = nullptr;
    if (!decode(reader, descriptor, decoded)) {
        reply(GFX_RESULT_ERROR_INVALID_ARGUMENT);
        return;
    }
    std::vector<const char*> extensions;
    dropExtension(descriptor.enabledExtensions, descriptor.enabledExtensionCount, GFX_INSTANCE_EXTENSION_SURFACE, extensions);
    descriptor.backend = m_backend;

    GfxInstance instance = nullptr;
    const GfxResult result = gfxCreateInstance(decoded, &instance);
    if (result == GFX_RESULT_SUCCESS) {
        m_objects.put(id, 0, instance, [instance] { destroyObject(instance); });
    }
    reply(result);
}

void Server::createDevice(protocol::Reader& reader)
{
    const auto adapterId = reader.value<uint64_t>();
    const auto id = reader.value<uint64_t>();
    GfxDeviceDescriptor descriptor{};
    const GfxDeviceDescriptor* decoded = nullptr;
    if (!decode(reader, descriptor, decoded)) {
        reply(GFX_RESULT_ERROR_INVALID_ARGUMENT);
        return;
    }
    std::vector<const char*> extensions;
    dropExtension(descriptor.enabledExtensions, descriptor.enabledExtensionCount, GFX_DEVICE_EXTENSION_SWAPCHAIN, extensions);

    GfxDevice device = nullptr;
    const GfxResult result = gfxAdapterCreateDevice(m_objects.get<GfxAdapter>(adapterId), decoded, &device);
    if (result == GFX_RESULT_SUCCESS) {
        m_objects.put(id, adapterId, device, [device] { destroyObject(device); });
        m_deviceIds.push_back(id);
    }
    reply(result, [&](protocol::Writer& writer) {
        for (uint32_t layout = 0; layout < protocol::TEXTURE_LAYOUT_COUNT; ++layout) {
            writer.value(gfxDeviceGetAccessFlagsForLayout(device, static_cast<GfxTextureLayout>(layout)));
        }
    });
}

void Server::enumerateAdapters(protocol::Reader& reader)
{
    const auto instanceId = reader.value<uint64_t>();
    const auto instance = m_objects.get<GfxInstance>(instanceId);
    const auto capacity = reader.value<uint32_t>();
    std::vector<uint64_t> ids(capacity);
    reader.bytes(ids.data(), sizeof(uint64_t) * capacity);

    uint32_t count = 0;
    GfxResult result = gfxInstanceEnumerateAdapters(instance, &count, nullptr);
    if (result == GFX_RESULT_SUCCESS && capacity > 0) {
        count = std::min(count, capacity);
        std::vector<GfxAdapter> adapters(count);
        result = gfxInstanceEnumerateAdapters(instance, &count, adapters.data());
        for (uint32_t i = 0; i < count; ++i) {
            m_objects.put(ids[i], instanceId, adapters[i]);
        }
    }
    reply(result, [&](protocol::Writer& writer) { writer.value(count); });
}

bool Server::dispatchSystem(protocol::Command command, protocol::Reader& reader)
{
    switch (command) {
    case protocol::Command::CreateInstance:
        createInstance(reader);
        return true;
    case protocol::Command::InstanceDestroy:
        destroy<GfxInstance>(reader.value<uint64_t>());
        return true;
    case protocol::Command::InstanceRequestAdapter: {
        const auto instanceId = reader.value<uint64_t>();
        const auto id = reader.value<uint64_t>();
        GfxAdapterDescriptor descriptor{};
        const GfxAdapterDescriptor* decoded = nullptr;
        if (!decode(reader, descriptor, decoded)) {
            reply(GFX_RESULT_ERROR_INVALID_ARGUMENT);
            return true;
        }
        GfxAdapter adapter = nullptr;
        const GfxResult result = gfxInstanceRequestAdapter(m_objects.get<GfxInstance>(instanceId), decoded, &adapter);
        if (result == GFX_RESULT_SUCCESS) {
            m_objects.put(id, instanceId, adapter);
        }
        reply(result);
        return true;
    }
    case protocol::Command::InstanceEnumerateAdapters:
        enumerateAdapters(reader);
        return true;
    case protocol::Command::AdapterCreateDevice:
        createDevice(reader);
        return true;
    case protocol::Command::AdapterGetInfo: {
        GfxAdapterInfo info{};
        const GfxResult result = gfxAdapterGetInfo(object<GfxAdapter>(reader), &info);
        reply(result, [&](protocol::Writer& writer) {
            writer.string(info.name);
            writer.string(info.driverDescription);
            writer.value(info.vendorID);
            writer.value(info.deviceID);
            writer.value(info.adapterType);
            writer.value(info.backend);
        });
        return true;
    }
    case protocol::Command::AdapterGetLimits: {
        GfxDeviceLimits limits{};
        const GfxResult result = gfxAdapterGetLimits(object<GfxAdapter>(reader), &limits);
        reply(result, [&](protocol::Writer& writer) { writer.value(limits); });
        return true;
    }
    case protocol::Command::AdapterEnumerateQueueFamilies: {
        const auto adapter = object<GfxAdapter>(reader);
        uint32_t count = 0;
        GfxResult result = gfxAdapterEnumerateQueueFamilies(adapter, &count, nullptr);
        std::vector<GfxQueueFamilyProperties> families(count);
        if (result == GFX_RESULT_SUCCESS) {
            result = gfxAdapterEnumerateQueueFamilies(adapter, &count, families.data());
        }
        reply(result, [&](protocol::Writer& writer) {
            writer.value(count);
            for (uint32_t i = 0; i < count; ++i) {
                writer.value(families[i]);
            }
        });
        return true;
    }
    case protocol::Command::AdapterEnumerateExtensions: {
        const auto adapter = object<GfxAdapter>(reader);
        uint32_t count = 0;
        GfxResult result = gfxAdapterEnumerateExtensions(adapter, &count, nullptr);
        std::vector<const char*> names(count);
        if (result == GFX_RESULT_SUCCESS) {
            result = gfxAdapterEnumerateExtensions(adapter, &count, names.data());
        }
        reply(result, [&](protocol::Writer& writer) {
            writer.value(count);
            for (uint32_t i = 0; i < count; ++i) {
                writer.string(names[i]);
            }
        });
        return true;
    }
    case protocol::Command::DeviceDestroy:
        destroy<GfxDevice>(reader.value<uint64_t>());
        return true;
    case protocol::Command::DeviceGetQueue:
    case protocol::Command::DeviceGetQueueByIndex: {
        const auto deviceId = reader.value<uint64_t>();
        const auto device = m_objects.get<GfxDevice>(deviceId);
        const auto id = reader.value<uint64_t>();
        GfxQueue queue = nullptr;
        GfxResult result = GFX_RESULT_SUCCESS;
        if (command == protocol::Command::DeviceGetQueue) {
            result = gfxDeviceGetQueue(device, &queue);
        } else {
            const auto family = reader.value<uint32_t>();
            const auto index = reader.value<uint32_t>();
            result = gfxDeviceGetQueueByIndex(device, family, index, &queue);
        }
        GfxQueueInfo info{};
        if (result == GFX_RESULT_SUCCESS) {
            m_objects.put(id, deviceId, queue);
            result = gfxQueueGetInfo(queue, &info);
        }
        reply(result, [&](protocol::Writer& writer) { writer.value(info); });
        return true;
    }
    case protocol::Command::DeviceWaitIdle:
        reply(gfxDeviceWaitIdle(object<GfxDevice>(reader)));
        return true;
    case protocol::Command::DeviceGetLimits: {
        GfxDeviceLimits limits{};
        const GfxResult result = gfxDeviceGetLimits(object<GfxDevice>(reader), &limits);
        reply(result, [&](protocol::Writer& writer) { writer.value(limits); });
        return true;
    }
    case protocol::Command::DeviceSupportsShaderFormat: {
        const auto device = object<GfxDevice>(reader);
        const auto format = reader.value<GfxShaderSourceType>();
        bool supported = false;
        const GfxResult result = gfxDeviceSupportsShaderFormat(device, format, &supported);
        reply(result, [&](protocol::Writer& writer) { writer.value(supported); });
        return true;
    }
    case protocol::Command::DeviceSupportsFormat: {
        const auto device = object<GfxDevice>(reader);
        const auto format = reader.value<GfxFormat>();
        bool supported = false;
        const GfxResult result = gfxDeviceSupportsFormat(device, format, &supported);
        reply(result, [&](protocol::Writer& writer) { writer.value(supported); });
        return true;
    }
    case protocol::Command::QueueSubmit: {
        const auto queue = object<GfxQueue>(reader);
        GfxSubmitDescriptor descriptor{};
        const GfxSubmitDescriptor* decoded = nullptr;
        if (decode(reader, descriptor, decoded)) {
            check(gfxQueueSubmit(queue, decoded));
        }
        return true;
    }
    case protocol::Command::QueueWriteBuffer: {
        const auto queue = object<GfxQueue>(reader);
        const auto buffer = object<GfxBuffer>(reader);
        const auto offset = reader.value<uint64_t>();
        const auto size = reader.value<uint64_t>();
        const uint8_t* data = reader.value<bool>() ? reader.view(size) : nullptr;
        if (reader.ok()) {
            check(gfxQueueWriteBuffer(queue, buffer, offset, data, size));
        }
        return true;
    }
    case protocol::Command::QueueWriteTexture: {
        const auto queue = object<GfxQueue>(reader);
        GfxWriteTextureDescriptor descriptor{};
        const GfxWriteTextureDescriptor* decoded = nullptr;
        if (!decode(reader, descriptor, decoded)) {
            return true;
        }
        const auto size = reader.value<uint64_t>();
        const uint8_t* data = reader.value<bool>() ? reader.view(size) : nullptr;
        if (reader.ok()) {
            check(gfxQueueWriteTexture(queue, decoded, data, size));
        }
        return true;
    }
    case protocol::Command::QueueWaitIdle:
        reply(gfxQueueWaitIdle(object<GfxQueue>(reader)));
        return true;
    default:
        return false;
    }
}

} // namespace gfx::backend::remote::server
