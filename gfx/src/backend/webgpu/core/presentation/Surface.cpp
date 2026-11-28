#include "Surface.h"

#include "../util/Utils.h"

#include <algorithm>
#include <stdexcept>

namespace gfx::backend::webgpu::core {

namespace {
#ifdef GFX_HAS_WIN32
    WGPUSurface createSurfaceWin32(WGPUInstance instance, const PlatformWindowHandle& windowHandle)
    {
        if (!windowHandle.handle.win32.hwnd || !windowHandle.handle.win32.hinstance) {
            throw std::runtime_error("Invalid Win32 window or instance handle");
        }

        WGPUSurfaceSourceWindowsHWND source = WGPU_SURFACE_SOURCE_WINDOWS_HWND_INIT;
        source.hwnd = windowHandle.handle.win32.hwnd;
        source.hinstance = windowHandle.handle.win32.hinstance;

        WGPUSurfaceDescriptor surfaceDesc = WGPU_SURFACE_DESCRIPTOR_INIT;
        surfaceDesc.label = toStringView("Win32 Surface");
        surfaceDesc.nextInChain = (WGPUChainedStruct*)&source;

        return wgpuInstanceCreateSurface(instance, &surfaceDesc);
    }
#endif
#ifdef GFX_HAS_ANDROID
    WGPUSurface createSurfaceAndroid(WGPUInstance instance, const PlatformWindowHandle& windowHandle)
    {
        if (!windowHandle.handle.android.window) {
            throw std::runtime_error("Invalid Android window handle");
        }

        WGPUSurfaceSourceAndroidNativeWindow source = WGPU_SURFACE_SOURCE_ANDROID_NATIVE_WINDOW_INIT;
        source.window = windowHandle.handle.android.window;

        WGPUSurfaceDescriptor surfaceDesc = WGPU_SURFACE_DESCRIPTOR_INIT;
        surfaceDesc.label = toStringView("Android Surface");
        surfaceDesc.nextInChain = (WGPUChainedStruct*)&source;

        return wgpuInstanceCreateSurface(instance, &surfaceDesc);
    }
#endif
#ifdef GFX_HAS_X11
    WGPUSurface createSurfaceXlib(WGPUInstance instance, const PlatformWindowHandle& windowHandle)
    {
        if (!windowHandle.handle.xlib.window || !windowHandle.handle.xlib.display) {
            throw std::runtime_error("Invalid Xlib window or display handle");
        }

        WGPUSurfaceSourceXlibWindow source = WGPU_SURFACE_SOURCE_XLIB_WINDOW_INIT;
        source.display = windowHandle.handle.xlib.display;
        source.window = windowHandle.handle.xlib.window;

        WGPUSurfaceDescriptor surfaceDesc = WGPU_SURFACE_DESCRIPTOR_INIT;
        surfaceDesc.label = toStringView("X11 Surface");
        surfaceDesc.nextInChain = (WGPUChainedStruct*)&source;

        return wgpuInstanceCreateSurface(instance, &surfaceDesc);
    }
#endif
#ifdef GFX_HAS_XCB
    WGPUSurface createSurfaceXCB(WGPUInstance instance, const PlatformWindowHandle& windowHandle)
    {
        if (!windowHandle.handle.xcb.window || !windowHandle.handle.xcb.connection) {
            throw std::runtime_error("Invalid XCB window or connection handle");
        }

        WGPUSurfaceSourceXCBWindow source = WGPU_SURFACE_SOURCE_XCB_WINDOW_INIT;
        source.connection = windowHandle.handle.xcb.connection;
        source.window = windowHandle.handle.xcb.window;

        WGPUSurfaceDescriptor surfaceDesc = WGPU_SURFACE_DESCRIPTOR_INIT;
        surfaceDesc.label = toStringView("XCB Surface");
        surfaceDesc.nextInChain = (WGPUChainedStruct*)&source;

        return wgpuInstanceCreateSurface(instance, &surfaceDesc);
    }
#endif
#ifdef GFX_HAS_WAYLAND
    WGPUSurface createSurfaceWayland(WGPUInstance instance, const PlatformWindowHandle& windowHandle)
    {
        if (!windowHandle.handle.wayland.surface || !windowHandle.handle.wayland.display) {
            throw std::runtime_error("Invalid Wayland surface or display handle");
        }

        WGPUSurfaceSourceWaylandSurface source = WGPU_SURFACE_SOURCE_WAYLAND_SURFACE_INIT;
        source.display = windowHandle.handle.wayland.display;
        source.surface = windowHandle.handle.wayland.surface;

        WGPUSurfaceDescriptor surfaceDesc = WGPU_SURFACE_DESCRIPTOR_INIT;
        surfaceDesc.label = toStringView("Wayland Surface");
        surfaceDesc.nextInChain = (WGPUChainedStruct*)&source;

        return wgpuInstanceCreateSurface(instance, &surfaceDesc);
    }
#endif
#if defined(GFX_HAS_COCOA) || defined(GFX_HAS_UIKIT)
    WGPUSurface createSurfaceMetal(WGPUInstance instance, const PlatformWindowHandle& windowHandle)
    {
        if (!windowHandle.handle.metal.layer) {
            throw std::runtime_error("Invalid Metal layer handle");
        }

        WGPUSurfaceSourceMetalLayer source = WGPU_SURFACE_SOURCE_METAL_LAYER_INIT;
        source.layer = windowHandle.handle.metal.layer;

        WGPUSurfaceDescriptor surfaceDesc = WGPU_SURFACE_DESCRIPTOR_INIT;
        surfaceDesc.label = toStringView("Metal Surface");
        surfaceDesc.nextInChain = (WGPUChainedStruct*)&source;

        return wgpuInstanceCreateSurface(instance, &surfaceDesc);
    }
#endif
#ifdef GFX_HAS_EMSCRIPTEN
    WGPUSurface createSurfaceEmscripten(WGPUInstance instance, const PlatformWindowHandle& windowHandle)
    {
        if (!windowHandle.handle.emscripten.canvasSelector) {
            throw std::runtime_error("Invalid Emscripten canvas selector");
        }

        WGPUEmscriptenSurfaceSourceCanvasHTMLSelector canvasDesc = WGPU_EMSCRIPTEN_SURFACE_SOURCE_CANVAS_HTML_SELECTOR_INIT;
        canvasDesc.selector = toStringView(windowHandle.handle.emscripten.canvasSelector);

        WGPUSurfaceDescriptor surfaceDesc = WGPU_SURFACE_DESCRIPTOR_INIT;
        surfaceDesc.nextInChain = (WGPUChainedStruct*)&canvasDesc;

        return wgpuInstanceCreateSurface(instance, &surfaceDesc);
    }
#endif

    WGPUTextureFormat srgbView(WGPUTextureFormat surfaceFormat)
    {
        switch (surfaceFormat) {
        case WGPUTextureFormat_RGBA8Unorm:
            return WGPUTextureFormat_RGBA8UnormSrgb;
        case WGPUTextureFormat_BGRA8Unorm:
            return WGPUTextureFormat_BGRA8UnormSrgb;
        default:
            return WGPUTextureFormat_Undefined;
        }
    }

} // namespace

Surface::Surface(WGPUInstance instance, const SurfaceCreateInfo& createInfo)
{
    switch (createInfo.windowHandle.platform) {
#ifdef GFX_HAS_WIN32
    case PlatformWindowHandle::Platform::Win32:
        m_surface = createSurfaceWin32(instance, createInfo.windowHandle);
        break;
#endif
#ifdef GFX_HAS_ANDROID
    case PlatformWindowHandle::Platform::Android:
        m_surface = createSurfaceAndroid(instance, createInfo.windowHandle);
        break;
#endif
#ifdef GFX_HAS_X11
    case PlatformWindowHandle::Platform::Xlib:
        m_surface = createSurfaceXlib(instance, createInfo.windowHandle);
        break;
#endif
#ifdef GFX_HAS_XCB
    case PlatformWindowHandle::Platform::Xcb:
        m_surface = createSurfaceXCB(instance, createInfo.windowHandle);
        break;
#endif
#ifdef GFX_HAS_WAYLAND
    case PlatformWindowHandle::Platform::Wayland:
        m_surface = createSurfaceWayland(instance, createInfo.windowHandle);
        break;
#endif
#if defined(GFX_HAS_COCOA) || defined(GFX_HAS_UIKIT)
    case PlatformWindowHandle::Platform::Metal:
        m_surface = createSurfaceMetal(instance, createInfo.windowHandle);
        break;
#endif
#ifdef GFX_HAS_EMSCRIPTEN
    case PlatformWindowHandle::Platform::Emscripten:
        m_surface = createSurfaceEmscripten(instance, createInfo.windowHandle);
        break;
#endif
    default:
        throw std::runtime_error("Unsupported windowing system for WebGPU surface creation");
    }
}

Surface::~Surface()
{
    if (m_capabilities) {
        wgpuSurfaceCapabilitiesFreeMembers(*m_capabilities);
    }

    if (m_surface) {
        wgpuSurfaceRelease(m_surface);
    }
}

WGPUSurface Surface::handle() const
{
    return m_surface;
}

const WGPUSurfaceCapabilities& Surface::getCapabilities(WGPUAdapter adapter) const
{
    if (m_capabilities) {
        wgpuSurfaceCapabilitiesFreeMembers(*m_capabilities);
    }

    WGPUSurfaceCapabilities caps = WGPU_SURFACE_CAPABILITIES_INIT;
    wgpuSurfaceGetCapabilities(m_surface, adapter, &caps);
    m_capabilities = caps; // Cache capabilities for future queries

    return *m_capabilities;
}

std::vector<WGPUTextureFormat> Surface::getSupportedFormats(WGPUAdapter adapter) const
{
    const WGPUSurfaceCapabilities& capabilities = getCapabilities(adapter);
    std::vector<WGPUTextureFormat> formats(capabilities.formats, capabilities.formats + capabilities.formatCount);
    for (size_t i = 0; i < capabilities.formatCount; ++i) {
        const WGPUTextureFormat view = srgbView(capabilities.formats[i]);
        if (view != WGPUTextureFormat_Undefined && std::find(formats.begin(), formats.end(), view) == formats.end()) {
            formats.push_back(view);
        }
    }
    return formats;
}

WGPUTextureFormat Surface::getSurfaceFormat(WGPUAdapter adapter, WGPUTextureFormat swapchainFormat) const
{
    const WGPUSurfaceCapabilities& capabilities = getCapabilities(adapter);
    for (size_t i = 0; i < capabilities.formatCount; ++i) {
        if (capabilities.formats[i] == swapchainFormat) {
            return capabilities.formats[i];
        }
    }
    for (size_t i = 0; i < capabilities.formatCount; ++i) {
        if (srgbView(capabilities.formats[i]) == swapchainFormat) {
            return capabilities.formats[i];
        }
    }
    return WGPUTextureFormat_Undefined;
}

SurfaceInfo Surface::getInfo() const
{
    SurfaceInfo info{};
    // WebGPU doesn't provide image count limits, use reasonable defaults
    info.minImageCount = 3;
    info.maxImageCount = 4;
    // WebGPU doesn't provide explicit size limits, use reasonable defaults
    // Most implementations support at least 8192x8192
    info.minWidth = 1;
    info.minHeight = 1;
    info.maxWidth = 8192;
    info.maxHeight = 8192;
    return info;
}

} // namespace gfx::backend::webgpu::core