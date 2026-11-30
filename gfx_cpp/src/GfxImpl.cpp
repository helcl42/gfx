#include <gfx_cpp/gfx.hpp>

#include <gfx/gfx.h>

// Include all implementation headers
#include "converter/Conversions.h"
#include "core/util/HandleExtractor.h"
#include "core/util/Utils.h"

// Resource implementations
#include "core/resource/BindGroup.h"
#include "core/resource/BindGroupLayout.h"
#include "core/resource/Buffer.h"
#include "core/resource/Sampler.h"
#include "core/resource/Shader.h"
#include "core/resource/Texture.h"
#include "core/resource/TextureView.h"

// Command implementations
#include "core/command/CommandEncoder.h"
#include "core/command/ComputePassEncoder.h"
#include "core/command/RenderPassEncoder.h"

// Render implementations
#include "core/render/Framebuffer.h"
#include "core/render/RenderPass.h"
#include "core/render/RenderPipeline.h"

// Compute implementations
#include "core/compute/ComputePipeline.h"

// Presentation implementations
#include "core/presentation/Surface.h"
#include "core/presentation/Swapchain.h"

// Sync implementations
#include "core/sync/Fence.h"
#include "core/sync/Semaphore.h"

// Query implementations
#include "core/query/QuerySet.h"

// Link implementations
#include "core/link/DeviceLink.h"

// Remote implementations
#include "core/remote/RemoteServer.h"

// System implementations
#include "core/system/Adapter.h"
#include "core/system/Device.h"
#include "core/system/Instance.h"
#include "core/system/Queue.h"

#include <cstring>
#include <memory>
#include <stdexcept>

namespace gfx {

// ============================================================================
// Factory Function and Utilities
// ============================================================================

std::shared_ptr<Instance> createInstance(const InstanceDescriptor& descriptor)
{
    // Load the backend first (required by the C API)
    GfxBackend cBackend = cppBackendToCBackend(descriptor.backend);
    if (gfxLoadBackend(cBackend) != GFX_RESULT_SUCCESS) {
        throw std::runtime_error("Failed to load graphics backend");
    }

    // Convert C++ descriptor to C descriptor
    std::vector<const char*> extensionsStorage;
    std::vector<const char*> nativeExtStorage;
    std::vector<const char*> nativeLayerStorage;
    GfxNativeExtensionsDescriptor cNativeExt = {};
    GfxNativeLayersDescriptor cNativeLayers = {};
    GfxRemoteInstanceDescriptor cRemote = {};
    GfxInstanceDescriptor cDesc = cppInstanceDescriptorToCDescriptor(
        descriptor, cBackend, extensionsStorage, nativeExtStorage, cNativeExt, nativeLayerStorage, cNativeLayers, cRemote);

    GfxInstance instance = nullptr;
    GfxResult result = gfxCreateInstance(&cDesc, &instance);
    if (result != GFX_RESULT_SUCCESS || !instance) {
        throw std::runtime_error("Failed to create instance");
    }

    return std::make_shared<InstanceImpl>(instance);
}

std::shared_ptr<DeviceLink> createBufferToBufferLink(const BufferToBufferLinkDescriptor& descriptor)
{
    GfxBufferToBufferLinkDescriptor cDesc;
    convertBufferToBufferLinkDescriptor(descriptor, cDesc);
    GfxDeviceLink link = nullptr;
    if (gfxCreateBufferToBufferLink(&cDesc, &link) != GFX_RESULT_SUCCESS || !link) {
        throw std::runtime_error("Failed to create buffer-to-buffer link");
    }
    return std::make_shared<DeviceLinkImpl>(link);
}

std::shared_ptr<DeviceLink> createBufferToTextureLink(const BufferToTextureLinkDescriptor& descriptor)
{
    GfxBufferToTextureLinkDescriptor cDesc;
    convertBufferToTextureLinkDescriptor(descriptor, cDesc);
    GfxDeviceLink link = nullptr;
    if (gfxCreateBufferToTextureLink(&cDesc, &link) != GFX_RESULT_SUCCESS || !link) {
        throw std::runtime_error("Failed to create buffer-to-texture link");
    }
    return std::make_shared<DeviceLinkImpl>(link);
}

std::shared_ptr<DeviceLink> createTextureToBufferLink(const TextureToBufferLinkDescriptor& descriptor)
{
    GfxTextureToBufferLinkDescriptor cDesc;
    convertTextureToBufferLinkDescriptor(descriptor, cDesc);
    GfxDeviceLink link = nullptr;
    if (gfxCreateTextureToBufferLink(&cDesc, &link) != GFX_RESULT_SUCCESS || !link) {
        throw std::runtime_error("Failed to create texture-to-buffer link");
    }
    return std::make_shared<DeviceLinkImpl>(link);
}

std::shared_ptr<DeviceLink> createTextureToTextureLink(const TextureToTextureLinkDescriptor& descriptor)
{
    GfxTextureToTextureLinkDescriptor cDesc;
    convertTextureToTextureLinkDescriptor(descriptor, cDesc);
    GfxDeviceLink link = nullptr;
    if (gfxCreateTextureToTextureLink(&cDesc, &link) != GFX_RESULT_SUCCESS || !link) {
        throw std::runtime_error("Failed to create texture-to-texture link");
    }
    return std::make_shared<DeviceLinkImpl>(link);
}

std::shared_ptr<RemoteServer> createRemoteServer(const RemoteServerDescriptor& descriptor)
{
    GfxRemoteServerDescriptor cDesc;
    convertRemoteServerDescriptor(descriptor, cDesc);
    GfxRemoteServer server = nullptr;
    if (gfxCreateRemoteServer(&cDesc, &server) != GFX_RESULT_SUCCESS || !server) {
        throw std::runtime_error("Failed to create remote server");
    }
    return std::make_shared<RemoteServerImpl>(server);
}

Result loadBackend(Backend backend)
{
    GfxBackend cBackend = cppBackendToCBackend(backend);
    GfxResult result = gfxLoadBackend(cBackend);
    return cResultToCppResult(result);
}

Result unloadBackend(Backend backend)
{
    GfxBackend cBackend = cppBackendToCBackend(backend);
    GfxResult result = gfxUnloadBackend(cBackend);
    return cResultToCppResult(result);
}

Result loadAllBackends()
{
    GfxResult result = gfxLoadAllBackends();
    return cResultToCppResult(result);
}

Result unloadAllBackends()
{
    GfxResult result = gfxUnloadAllBackends();
    return cResultToCppResult(result);
}

std::vector<std::string> enumerateInstanceExtensions(Backend backend)
{
    GfxBackend cBackend = cppBackendToCBackend(backend);

    uint32_t count = 0;
    GfxResult result = gfxEnumerateInstanceExtensions(cBackend, &count, nullptr);
    if (result != GFX_RESULT_SUCCESS) {
        throw std::runtime_error("Failed to enumerate instance extensions");
    }

    std::vector<const char*> extensionNames(count);
    result = gfxEnumerateInstanceExtensions(cBackend, &count, extensionNames.data());
    if (result != GFX_RESULT_SUCCESS) {
        throw std::runtime_error("Failed to enumerate instance extensions");
    }

    return cStringArrayToCppStringVector(extensionNames.data(), count);
}

// Global log callback storage (needed because gfxSetLogCallback requires a C function pointer)
Result setLogCallback(LogCallback callback)
{
    static LogCallback logCallback = callback;
    GfxResult result{};
    if (callback) {
        result = gfxSetLogCallback([](GfxLogLevel level, const char* message, void* userData) {
            (void)userData;
            if (logCallback) {
                logCallback(cLogLevelToCppLogLevel(level), std::string(message));
            }
        },
            nullptr);
    } else {
        result = gfxSetLogCallback(nullptr, nullptr);
    }
    return cResultToCppResult(result);
}

std::tuple<uint32_t, uint32_t, uint32_t> getVersion()
{
    uint32_t major = 0, minor = 0, patch = 0;
    GfxResult result = gfxGetVersion(&major, &minor, &patch);
    if (result != GFX_RESULT_SUCCESS) {
        throw std::runtime_error("Failed to query library version");
    }
    return std::make_tuple(major, minor, patch);
}

PlatformWindowHandle PlatformWindowHandle::fromWin32(void* hinstance, void* hwnd)
{
    GfxPlatformWindowHandle handle = gfxPlatformWindowHandleFromWin32(hinstance, hwnd);
    return cPlatformWindowHandleWin32ToCpp(handle);
}

PlatformWindowHandle PlatformWindowHandle::fromXlib(void* display, unsigned long window)
{
    GfxPlatformWindowHandle handle = gfxPlatformWindowHandleFromXlib(display, window);
    return cPlatformWindowHandleXlibToCpp(handle);
}

PlatformWindowHandle PlatformWindowHandle::fromWayland(void* display, void* surface)
{
    GfxPlatformWindowHandle handle = gfxPlatformWindowHandleFromWayland(display, surface);
    return cPlatformWindowHandleWaylandToCpp(handle);
}

PlatformWindowHandle PlatformWindowHandle::fromXCB(void* connection, uint32_t window)
{
    GfxPlatformWindowHandle handle = gfxPlatformWindowHandleFromXCB(connection, window);
    return cPlatformWindowHandleXCBToCpp(handle);
}

PlatformWindowHandle PlatformWindowHandle::fromMetalLayer(void* metalLayer)
{
    GfxPlatformWindowHandle handle = gfxPlatformWindowHandleFromMetalLayer(metalLayer);
    return cPlatformWindowHandleMetalToCpp(handle);
}

PlatformWindowHandle PlatformWindowHandle::fromCocoaWindow(void* nsWindow)
{
    GfxPlatformWindowHandle handle = gfxPlatformWindowHandleFromCocoaWindow(nsWindow);
    return cPlatformWindowHandleMetalToCpp(handle);
}

PlatformWindowHandle PlatformWindowHandle::fromEmscripten(const char* canvasSelector)
{
    GfxPlatformWindowHandle handle = gfxPlatformWindowHandleFromEmscripten(canvasSelector);
    return cPlatformWindowHandleEmscriptenToCpp(handle);
}

PlatformWindowHandle PlatformWindowHandle::fromAndroid(void* window)
{
    GfxPlatformWindowHandle handle = gfxPlatformWindowHandleFromAndroid(window);
    return cPlatformWindowHandleAndroidToCpp(handle);
}

} // namespace gfx
