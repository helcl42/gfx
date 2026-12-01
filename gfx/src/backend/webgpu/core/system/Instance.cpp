#include "Instance.h"

#include "Adapter.h"

#include "common/Extensions.h"
#include "common/Logger.h"
#include "common/Strings.h"

#include "../util/Utils.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <string>
#include <utility>

namespace gfx::backend::webgpu::core {

namespace {
    constexpr std::pair<const char*, InstanceExtension> KNOWN_EXTENSIONS[] = {
        { extensions::SURFACE, InstanceExtension::Surface },
        { extensions::XR_COMPATIBLE, InstanceExtension::XrCompatible },
    };

    uint64_t parseEnabledExtensions(const std::vector<std::string>& enabledExtensions)
    {
        uint64_t mask = 0;
        for (const auto& [name, bit] : KNOWN_EXTENSIONS) {
            if (gfx::common::containsString(enabledExtensions, name)) {
                mask |= static_cast<uint64_t>(bit);
            }
        }
        return mask;
    }

    bool hasExtension(uint64_t enabledExtensions, InstanceExtension extension)
    {
        return (enabledExtensions & static_cast<uint64_t>(extension)) != 0;
    }

    struct DeviceIdentity {
        WGPUBackendType backendType;
        WGPUAdapterType adapterType;
        uint32_t vendorID;
        uint32_t deviceID;
        std::string vendor;
        std::string architecture;
        std::string device;
        std::string description;

        bool operator==(const DeviceIdentity&) const = default;
    };

    DeviceIdentity identifyDevice(WGPUAdapter adapter)
    {
        WGPUAdapterInfo info = WGPU_ADAPTER_INFO_INIT;
        wgpuAdapterGetInfo(adapter, &info);
        DeviceIdentity identity{ info.backendType, info.adapterType, info.vendorID, info.deviceID, toString(info.vendor), toString(info.architecture), toString(info.device), toString(info.description) };
        wgpuAdapterInfoFreeMembers(info);
        return identity;
    }

    std::vector<WGPUAdapter> discoverAdapters(WGPUInstance instance, bool xrCompatible)
    {
        std::vector<WGPUAdapter> adapters;

        // WebGPU doesn't have a true enumerate API, so we request with different preferences
        // and deduplicate by device
        const WGPUPowerPreference preferences[] = {
            WGPUPowerPreference_HighPerformance,
            WGPUPowerPreference_LowPower,
            WGPUPowerPreference_Undefined
        };

        for (auto preference : preferences) {
            for (auto forceFallback : { WGPU_FALSE, WGPU_TRUE }) {
                WGPURequestAdapterOptions options = WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
                options.powerPreference = preference;
                options.forceFallbackAdapter = forceFallback;
#if defined(__EMSCRIPTEN__)
                WGPURequestAdapterWebXROptions xrOptions = WGPU_REQUEST_ADAPTER_WEBXR_OPTIONS_INIT;
                if (xrCompatible) {
                    xrOptions.xrCompatible = WGPU_TRUE;
                    options.nextInChain = &xrOptions.chain;
                }
#else
                (void)xrCompatible; // Not applicable for native Dawn
#endif

                WGPUAdapter adapter = nullptr;

                WGPURequestAdapterCallbackInfo callbackInfo = WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
                callbackInfo.mode = WGPUCallbackMode_WaitAnyOnly;
                callbackInfo.callback = [](WGPURequestAdapterStatus status, WGPUAdapter adapterResult, WGPUStringView, void* userdata1, void*) {
                    auto* adapterPtr = static_cast<WGPUAdapter*>(userdata1);
                    if (status == WGPURequestAdapterStatus_Success && adapterResult) {
                        *adapterPtr = adapterResult;
                    }
                };
                callbackInfo.userdata1 = &adapter;

                WGPUFuture future = wgpuInstanceRequestAdapter(instance, &options, callbackInfo);
                if (waitForFuture(instance, future, UINT64_MAX) && adapter) {
                    // Each request returns a new adapter, even for a device found already
                    auto isDuplicate = std::any_of(adapters.begin(), adapters.end(),
                        [adapter](WGPUAdapter existing) { return identifyDevice(existing) == identifyDevice(adapter); });

                    if (!isDuplicate) {
                        adapters.push_back(adapter);
                    } else {
                        wgpuAdapterRelease(adapter); // Release duplicate
                    }
                }
            }
        }

        return adapters;
    }
} // namespace

Instance::Instance(const InstanceCreateInfo& createInfo)
    : m_enabledExtensions(parseEnabledExtensions(createInfo.enabledExtensions))
{
    gfx::common::requireSupportedExtensions(enumerateSupportedExtensions(), createInfo.enabledExtensions);

    // Request TimedWaitAny feature for proper async callback handling
    // For native Dawn, also request ShaderSourceSPIRV for SPIR-V shader support
    static const WGPUInstanceFeatureName requiredFeatures[] = {
        WGPUInstanceFeatureName_TimedWaitAny,
#ifndef __EMSCRIPTEN__
        WGPUInstanceFeatureName_ShaderSourceSPIRV,
        WGPUInstanceFeatureName_MultipleDevicesPerAdapter
#endif
    };

#ifndef __EMSCRIPTEN__
    // Enable Dawn toggles to allow SPIR-V at instance level (Dawn-specific)
    static const char* enabledToggles[] = { "allow_unsafe_apis" };
    WGPUDawnTogglesDescriptor instanceTogglesDesc = {};
    instanceTogglesDesc.chain.sType = WGPUSType_DawnTogglesDescriptor;
    instanceTogglesDesc.enabledToggleCount = 1;
    instanceTogglesDesc.enabledToggles = enabledToggles;
    instanceTogglesDesc.disabledToggleCount = 0;
    instanceTogglesDesc.disabledToggles = nullptr;

    gfx::common::Logger::instance().logDebug("WebGPU Instance: Enabling allow_unsafe_apis toggle and requesting ShaderSourceSPIRV feature");
#endif

    WGPUInstanceDescriptor wgpuDesc = WGPU_INSTANCE_DESCRIPTOR_INIT;
    wgpuDesc.requiredFeatureCount = sizeof(requiredFeatures) / sizeof(requiredFeatures[0]);
    wgpuDesc.requiredFeatures = requiredFeatures;
#ifndef __EMSCRIPTEN__
    wgpuDesc.nextInChain = reinterpret_cast<WGPUChainedStruct*>(&instanceTogglesDesc);
#endif
    m_instance = wgpuCreateInstance(&wgpuDesc);
    if (!m_instance) {
        throw std::runtime_error("Failed to create WebGPU instance");
    }

    std::vector<WGPUAdapter> discoveredAdapters = discoverAdapters(m_instance, isExtensionEnabled(InstanceExtension::XrCompatible));
    m_adapters.reserve(discoveredAdapters.size());
    for (auto adapter : discoveredAdapters) {
        m_adapters.push_back(std::make_unique<Adapter>(adapter, this));
    }
}

Instance::~Instance()
{
    // Clear adapters before destroying instance
    m_adapters.clear();

    if (m_instance) {
        wgpuInstanceRelease(m_instance);
    }
}

WGPUInstance Instance::handle() const
{
    return m_instance;
}

bool Instance::isExtensionEnabled(InstanceExtension extension) const
{
    return hasExtension(m_enabledExtensions, extension);
}

bool Instance::isExtensionEnabled(const char* name) const
{
    for (const auto& [knownName, bit] : KNOWN_EXTENSIONS) {
        if (std::strcmp(knownName, name) == 0) {
            return isExtensionEnabled(bit);
        }
    }
    return false;
}

std::vector<const char*> Instance::enumerateSupportedExtensions()
{
    static const std::vector<const char*> supportedExtensions = {
#ifndef GFX_HEADLESS_BUILD
        extensions::SURFACE,
#endif
        extensions::DEBUG,
#ifdef __EMSCRIPTEN__
        extensions::XR_COMPATIBLE, // WebXR exists only in browsers
#endif
    };
    return supportedExtensions;
}

Adapter* Instance::requestAdapter(const AdapterCreateInfo& createInfo) const
{
    if (m_adapters.empty()) {
        throw std::runtime_error("No adapters available");
    }

    // If specific adapter index requested, return that adapter
    if (createInfo.adapterIndex != UINT32_MAX) {
        if (createInfo.adapterIndex >= m_adapters.size()) {
            throw std::runtime_error("Adapter index out of range");
        }
        return m_adapters[createInfo.adapterIndex].get();
    }

    // Match based on power preference
    WGPUAdapterType preferredType;

    switch (createInfo.powerPreference) {
    case WGPUPowerPreference_HighPerformance:
        preferredType = WGPUAdapterType_DiscreteGPU;
        break;
    case WGPUPowerPreference_LowPower:
        preferredType = WGPUAdapterType_IntegratedGPU;
        break;
    case WGPUPowerPreference_Undefined:
    default:
        // Prefer discrete GPU if available
        preferredType = WGPUAdapterType_DiscreteGPU;
        break;
    }

    // Search for preferred adapter type
    for (const auto& adapter : m_adapters) {
        if (adapter->getInfo().adapterType == preferredType) {
            return adapter.get();
        }
    }

    // Fallback to first available if no match
    return m_adapters[0].get();
}

const std::vector<std::unique_ptr<Adapter>>& Instance::getAdapters() const
{
    return m_adapters;
}

} // namespace gfx::backend::webgpu::core