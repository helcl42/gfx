#include "Presenter.h"

#include "shaders/PresentShaders.h"

#include "common/Logger.h"

#include <cstdlib>
#include <cstring>

namespace gfx::backend::remote::client {

namespace {

    GfxBackend presenterBackend()
    {
#ifdef GFX_HAS_EMSCRIPTEN
        return GFX_BACKEND_WEBGPU;
#else
        const char* name = std::getenv("GFX_REMOTE_PRESENTER");
        return name && std::strcmp(name, "webgpu") == 0 ? GFX_BACKEND_WEBGPU : GFX_BACKEND_VULKAN;
#endif
    }

    bool succeeded(GfxResult result, const char* what)
    {
        if (result != GFX_RESULT_SUCCESS) {
            common::Logger::instance().logError("remote presenter: {} failed: {}", what, gfxResultToString(result));
            return false;
        }
        return true;
    }

} // namespace

std::unique_ptr<Presenter> Presenter::create(bool debug)
{
    const GfxBackend backend = presenterBackend();
    if (!succeeded(gfxLoadBackend(backend), "loading the backend")) {
        return nullptr;
    }
    std::unique_ptr<Presenter> presenter(new Presenter());
    if (!presenter->createInstance(backend, debug)) {
        return nullptr;
    }
    if (!presenter->requestAdapter()) {
        return nullptr;
    }
    if (!presenter->createDevice()) {
        return nullptr;
    }
    if (!presenter->createShaders()) {
        return nullptr;
    }
    if (!presenter->createLayout()) {
        return nullptr;
    }
    return presenter;
}

Presenter::~Presenter()
{
    if (m_device) {
        gfxDeviceWaitIdle(m_device);
    }
    if (m_layout) {
        gfxBindGroupLayoutDestroy(m_layout);
    }
    if (m_fragmentShader) {
        gfxShaderDestroy(m_fragmentShader);
    }
    if (m_vertexShader) {
        gfxShaderDestroy(m_vertexShader);
    }
    if (m_device) {
        gfxDeviceDestroy(m_device);
    }
    if (m_instance) {
        gfxInstanceDestroy(m_instance);
    }
}

GfxInstance Presenter::instance() const
{
    return m_instance;
}

GfxAdapter Presenter::adapter() const
{
    return m_adapter;
}

std::unique_ptr<Display> Presenter::createDisplay(GfxSurface surface, const GfxSwapchainDescriptor& descriptor) const
{
    std::unique_ptr<Display> display(new Display(m_device, m_queue, descriptor.extent));
    if (!succeeded(display->createSwapchain(surface, descriptor), "creating a window's swapchain")) {
        return nullptr;
    }
    if (!succeeded(display->createRenderPass(), "creating a window's render pass")) {
        return nullptr;
    }
    if (!succeeded(display->createFramebuffers(), "creating a window's framebuffers")) {
        return nullptr;
    }
    if (!succeeded(display->createPipeline(m_vertexShader, m_fragmentShader, m_layout), "creating a window's pipeline")) {
        return nullptr;
    }
    if (!succeeded(display->createFrame(descriptor.format, m_layout), "creating a window's frame")) {
        return nullptr;
    }
    if (!succeeded(display->createSubmission(), "creating a window's encoder, semaphores and fence")) {
        return nullptr;
    }
    return display;
}

bool Presenter::createInstance(GfxBackend backend, bool debug)
{
    const char* extensions[] = { GFX_INSTANCE_EXTENSION_SURFACE, GFX_INSTANCE_EXTENSION_DEBUG };
    GfxInstanceDescriptor descriptor{};
    descriptor.sType = GFX_STRUCTURE_TYPE_INSTANCE_DESCRIPTOR;
    descriptor.backend = backend;
    descriptor.applicationName = "gfx remote presenter";
    descriptor.applicationVersion = 1;
    descriptor.enabledExtensions = extensions;
    descriptor.enabledExtensionCount = debug ? 2 : 1;
    return succeeded(gfxCreateInstance(&descriptor, &m_instance), "creating the instance");
}

bool Presenter::requestAdapter()
{
    GfxAdapterDescriptor descriptor{};
    descriptor.sType = GFX_STRUCTURE_TYPE_ADAPTER_DESCRIPTOR;
    descriptor.preference = GFX_ADAPTER_PREFERENCE_HIGH_PERFORMANCE;
    return succeeded(gfxInstanceRequestAdapter(m_instance, &descriptor, &m_adapter), "requesting an adapter");
}

bool Presenter::createDevice()
{
    const char* extensions[] = { GFX_DEVICE_EXTENSION_SWAPCHAIN };
    GfxDeviceDescriptor descriptor{};
    descriptor.sType = GFX_STRUCTURE_TYPE_DEVICE_DESCRIPTOR;
    descriptor.label = "gfx remote presenter";
    descriptor.enabledExtensions = extensions;
    descriptor.enabledExtensionCount = 1;
    if (!succeeded(gfxAdapterCreateDevice(m_adapter, &descriptor, &m_device), "creating the device")) {
        return false;
    }
    return succeeded(gfxDeviceGetQueue(m_device, &m_queue), "getting the queue");
}

bool Presenter::createShaders()
{
    bool spirv = false;
    gfxDeviceSupportsShaderFormat(m_device, GFX_SHADER_SOURCE_SPIRV, &spirv);
    GfxShaderDescriptor descriptor{};
    descriptor.sType = GFX_STRUCTURE_TYPE_SHADER_DESCRIPTOR;
    descriptor.sourceType = spirv ? GFX_SHADER_SOURCE_SPIRV : GFX_SHADER_SOURCE_WGSL;
    descriptor.entryPoint = "main";

    descriptor.label = "remote present vertex";
    descriptor.code = spirv ? static_cast<const void*>(PRESENT_VERTEX_SPIRV.data()) : PRESENT_VERTEX_WGSL.data();
    descriptor.codeSize = spirv ? PRESENT_VERTEX_SPIRV.size() * sizeof(uint32_t) : PRESENT_VERTEX_WGSL.size();
    if (!succeeded(gfxDeviceCreateShader(m_device, &descriptor, &m_vertexShader), "creating the vertex shader")) {
        return false;
    }

    descriptor.label = "remote present fragment";
    descriptor.code = spirv ? static_cast<const void*>(PRESENT_FRAGMENT_SPIRV.data()) : PRESENT_FRAGMENT_WGSL.data();
    descriptor.codeSize = spirv ? PRESENT_FRAGMENT_SPIRV.size() * sizeof(uint32_t) : PRESENT_FRAGMENT_WGSL.size();
    return succeeded(gfxDeviceCreateShader(m_device, &descriptor, &m_fragmentShader), "creating the fragment shader");
}

bool Presenter::createLayout()
{
    GfxBindGroupLayoutEntry entry{};
    entry.binding = 0;
    entry.visibility = GFX_SHADER_STAGE_FRAGMENT;
    entry.type = GFX_BINDING_TYPE_TEXTURE;
    entry.texture.sampleType = GFX_TEXTURE_SAMPLE_TYPE_FLOAT;
    entry.texture.viewDimension = GFX_TEXTURE_VIEW_TYPE_2D;
    GfxBindGroupLayoutDescriptor descriptor{};
    descriptor.sType = GFX_STRUCTURE_TYPE_BIND_GROUP_LAYOUT_DESCRIPTOR;
    descriptor.label = "remote present";
    descriptor.entries = &entry;
    descriptor.entryCount = 1;
    return succeeded(gfxDeviceCreateBindGroupLayout(m_device, &descriptor, &m_layout), "creating the bind group layout");
}

} // namespace gfx::backend::remote::client
