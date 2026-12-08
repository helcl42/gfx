#include "Server.h"

#include "Dispatch.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

namespace gfx::backend::remote::server::session {

namespace {

    // Leaves out the extensions only a window needs, so the server runs without a display
    void dropExtension(const char**& names, uint32_t& count, const char* dropped, std::vector<const char*>& storage)
    {
        storage.clear();
        for (uint32_t i = 0; names && i < count; ++i) {
            if (!names[i] || std::strcmp(names[i], dropped) != 0) {
                storage.push_back(names[i]);
            }
        }
        names = storage.data();
        count = static_cast<uint32_t>(storage.size());
    }

    protocol::AdapterDescription describe(GfxAdapter adapter)
    {
        GfxAdapterInfo info{};
        gfxAdapterGetInfo(adapter, &info);

        uint32_t familyCount = 0;
        gfxAdapterEnumerateQueueFamilies(adapter, &familyCount, nullptr);
        std::vector<GfxQueueFamilyProperties> families(familyCount);
        gfxAdapterEnumerateQueueFamilies(adapter, &familyCount, families.data());

        uint32_t extensionCount = 0;
        gfxAdapterEnumerateExtensions(adapter, &extensionCount, nullptr);
        std::vector<const char*> extensions(extensionCount);
        gfxAdapterEnumerateExtensions(adapter, &extensionCount, extensions.data());

        return {
            .name = info.name ? info.name : "",
            .driverDescription = info.driverDescription ? info.driverDescription : "",
            .vendorID = info.vendorID,
            .deviceID = info.deviceID,
            .adapterType = info.adapterType,
            .backend = info.backend,
            .queueFamilies = std::move(families),
            .extensions = { extensions.begin(), extensions.end() },
        };
    }

} // namespace

GfxResult Server::createInstance(uint64_t id, const GfxInstanceDescriptor* descriptor)
{
    if (!descriptor) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    GfxInstanceDescriptor local = *descriptor;
    std::vector<const char*> extensions;
    dropExtension(local.enabledExtensions, local.enabledExtensionCount, GFX_INSTANCE_EXTENSION_SURFACE, extensions);
    local.backend = m_backend;

    GfxInstance instance = nullptr;
    const GfxResult result = gfxCreateInstance(&local, &instance);
    if (result == GFX_RESULT_SUCCESS) {
        m_objects.put(id, 0, instance, [instance] { destroyObject(instance); });
    }
    return result;
}

GfxResult Server::requestAdapter(uint64_t instanceId, uint64_t id, const GfxAdapterDescriptor* descriptor, protocol::AdapterDescription* outDescription)
{
    GfxAdapter adapter = nullptr;
    const GfxResult result = gfxInstanceRequestAdapter(m_objects.get<GfxInstance>(instanceId), descriptor, &adapter);
    if (result == GFX_RESULT_SUCCESS) {
        m_objects.put(id, instanceId, adapter);
        *outDescription = describe(adapter);
    }
    return result;
}

GfxResult Server::enumerateAdapters(uint64_t instanceId, protocol::List<uint64_t> ids, uint32_t* outCount, std::vector<protocol::AdapterDescription>* outDescriptions)
{
    const auto instance = m_objects.get<GfxInstance>(instanceId);
    GfxResult result = gfxInstanceEnumerateAdapters(instance, outCount, nullptr);
    if (result != GFX_RESULT_SUCCESS || !ids.items) {
        return result;
    }
    *outCount = std::min(*outCount, ids.count);
    std::vector<GfxAdapter> adapters(*outCount);
    result = gfxInstanceEnumerateAdapters(instance, outCount, adapters.data());
    for (uint32_t i = 0; result == GFX_RESULT_SUCCESS && i < *outCount; ++i) {
        m_objects.put(ids.items[i], instanceId, adapters[i]);
        outDescriptions->push_back(describe(adapters[i]));
    }
    return result;
}

GfxResult Server::createDevice(uint64_t adapterId, uint64_t id, const GfxDeviceDescriptor* descriptor, protocol::DeviceTraits* outTraits)
{
    if (!descriptor) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    GfxDeviceDescriptor local = *descriptor;
    std::vector<const char*> extensions;
    dropExtension(local.enabledExtensions, local.enabledExtensionCount, GFX_DEVICE_EXTENSION_SWAPCHAIN, extensions);

    GfxDevice device = nullptr;
    const GfxResult result = gfxAdapterCreateDevice(m_objects.get<GfxAdapter>(adapterId), &local, &device);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    m_objects.put(id, adapterId, device, [device] { destroyObject(device); });
    m_deviceIds.push_back(id);

    for (uint32_t layout = 0; layout < protocol::TEXTURE_LAYOUT_COUNT; ++layout) {
        outTraits->accessFlags[layout] = gfxDeviceGetAccessFlagsForLayout(device, static_cast<GfxTextureLayout>(layout));
    }
    for (uint32_t format = 0; format < protocol::FORMAT_COUNT; ++format) {
        gfxDeviceSupportsFormat(device, static_cast<GfxFormat>(format), &outTraits->supportedFormats[format]);
    }
    GfxQueue queue = nullptr;
    GfxQueueInfo queueInfo{};
    gfxDeviceGetQueue(device, &queue);
    gfxQueueGetInfo(queue, &queueInfo);
    outTraits->defaultQueueFamily = queueInfo.queueFamilyIndex;
    return result;
}

GfxResult Server::getQueue(uint64_t deviceId, uint64_t id, GfxQueueInfo* outInfo)
{
    GfxQueue queue = nullptr;
    const GfxResult result = gfxDeviceGetQueue(m_objects.get<GfxDevice>(deviceId), &queue);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    return keepQueue(deviceId, id, queue, outInfo);
}

GfxResult Server::getQueueByIndex(uint64_t deviceId, uint64_t id, uint32_t queueFamilyIndex, uint32_t queueIndex, GfxQueueInfo* outInfo)
{
    GfxQueue queue = nullptr;
    const GfxResult result = gfxDeviceGetQueueByIndex(m_objects.get<GfxDevice>(deviceId), queueFamilyIndex, queueIndex, &queue);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    return keepQueue(deviceId, id, queue, outInfo);
}

GfxResult Server::keepQueue(uint64_t deviceId, uint64_t id, GfxQueue queue, GfxQueueInfo* outInfo)
{
    m_objects.put(id, deviceId, queue);
    return gfxQueueGetInfo(queue, outInfo);
}

} // namespace gfx::backend::remote::server::session
