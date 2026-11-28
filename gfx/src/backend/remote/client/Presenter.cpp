#include "Presenter.h"

#include "PresentShaders.h"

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

    // The server's channel order, sRGB exactly when the window is, so the window shows the frame's bytes unchanged
    GfxFormat frameFormat(GfxFormat server, GfxFormat window)
    {
        const bool srgb = window == GFX_FORMAT_R8G8B8A8_UNORM_SRGB || window == GFX_FORMAT_B8G8R8A8_UNORM_SRGB;
        switch (server) {
        case GFX_FORMAT_R8G8B8A8_UNORM:
        case GFX_FORMAT_R8G8B8A8_UNORM_SRGB:
            return srgb ? GFX_FORMAT_R8G8B8A8_UNORM_SRGB : GFX_FORMAT_R8G8B8A8_UNORM;
        case GFX_FORMAT_B8G8R8A8_UNORM:
        case GFX_FORMAT_B8G8R8A8_UNORM_SRGB:
            return srgb ? GFX_FORMAT_B8G8R8A8_UNORM_SRGB : GFX_FORMAT_B8G8R8A8_UNORM;
        default:
            return server;
        }
    }

} // namespace

std::unique_ptr<Presenter> Presenter::create(bool debug)
{
    const GfxBackend backend = presenterBackend();
    if (!succeeded(gfxLoadBackend(backend), "loading the backend")) {
        return nullptr;
    }

    std::unique_ptr<Presenter> presenter(new Presenter());
    const char* instanceExtensions[] = { GFX_INSTANCE_EXTENSION_SURFACE, GFX_INSTANCE_EXTENSION_DEBUG };
    GfxInstanceDescriptor instanceDescriptor{};
    instanceDescriptor.sType = GFX_STRUCTURE_TYPE_INSTANCE_DESCRIPTOR;
    instanceDescriptor.backend = backend;
    instanceDescriptor.applicationName = "gfx remote presenter";
    instanceDescriptor.applicationVersion = 1;
    instanceDescriptor.enabledExtensions = instanceExtensions;
    instanceDescriptor.enabledExtensionCount = debug ? 2 : 1;
    GfxAdapterDescriptor adapterDescriptor{};
    adapterDescriptor.sType = GFX_STRUCTURE_TYPE_ADAPTER_DESCRIPTOR;
    adapterDescriptor.preference = GFX_ADAPTER_PREFERENCE_HIGH_PERFORMANCE;
    const char* deviceExtensions[] = { GFX_DEVICE_EXTENSION_SWAPCHAIN };
    GfxDeviceDescriptor deviceDescriptor{};
    deviceDescriptor.sType = GFX_STRUCTURE_TYPE_DEVICE_DESCRIPTOR;
    deviceDescriptor.label = "gfx remote presenter";
    deviceDescriptor.enabledExtensions = deviceExtensions;
    deviceDescriptor.enabledExtensionCount = 1;
    if (!succeeded(gfxCreateInstance(&instanceDescriptor, &presenter->m_instance), "creating the instance")
        || !succeeded(gfxInstanceRequestAdapter(presenter->m_instance, &adapterDescriptor, &presenter->m_adapter), "requesting an adapter")
        || !succeeded(gfxAdapterCreateDevice(presenter->m_adapter, &deviceDescriptor, &presenter->m_device), "creating the device")
        || !succeeded(gfxDeviceGetQueue(presenter->m_device, &presenter->m_queue), "getting the queue")) {
        return nullptr;
    }

    bool spirv = false;
    gfxDeviceSupportsShaderFormat(presenter->m_device, GFX_SHADER_SOURCE_SPIRV, &spirv);
    GfxShaderDescriptor vertexDescriptor{};
    vertexDescriptor.sType = GFX_STRUCTURE_TYPE_SHADER_DESCRIPTOR;
    vertexDescriptor.label = "remote present vertex";
    vertexDescriptor.sourceType = spirv ? GFX_SHADER_SOURCE_SPIRV : GFX_SHADER_SOURCE_WGSL;
    vertexDescriptor.code = spirv ? static_cast<const void*>(PRESENT_VERTEX_SPIRV) : PRESENT_VERTEX_WGSL;
    vertexDescriptor.codeSize = spirv ? sizeof(PRESENT_VERTEX_SPIRV) : std::strlen(PRESENT_VERTEX_WGSL);
    vertexDescriptor.entryPoint = "main";
    GfxShaderDescriptor fragmentDescriptor{};
    fragmentDescriptor.sType = GFX_STRUCTURE_TYPE_SHADER_DESCRIPTOR;
    fragmentDescriptor.label = "remote present fragment";
    fragmentDescriptor.sourceType = spirv ? GFX_SHADER_SOURCE_SPIRV : GFX_SHADER_SOURCE_WGSL;
    fragmentDescriptor.code = spirv ? static_cast<const void*>(PRESENT_FRAGMENT_SPIRV) : PRESENT_FRAGMENT_WGSL;
    fragmentDescriptor.codeSize = spirv ? sizeof(PRESENT_FRAGMENT_SPIRV) : std::strlen(PRESENT_FRAGMENT_WGSL);
    fragmentDescriptor.entryPoint = "main";
    GfxBindGroupLayoutEntry entry{};
    entry.binding = 0;
    entry.visibility = GFX_SHADER_STAGE_FRAGMENT;
    entry.type = GFX_BINDING_TYPE_TEXTURE;
    entry.texture.sampleType = GFX_TEXTURE_SAMPLE_TYPE_FLOAT;
    entry.texture.viewDimension = GFX_TEXTURE_VIEW_TYPE_2D;
    GfxBindGroupLayoutDescriptor layoutDescriptor{};
    layoutDescriptor.sType = GFX_STRUCTURE_TYPE_BIND_GROUP_LAYOUT_DESCRIPTOR;
    layoutDescriptor.label = "remote present";
    layoutDescriptor.entries = &entry;
    layoutDescriptor.entryCount = 1;
    if (!succeeded(gfxDeviceCreateShader(presenter->m_device, &vertexDescriptor, &presenter->m_vertexShader), "creating the vertex shader")
        || !succeeded(gfxDeviceCreateShader(presenter->m_device, &fragmentDescriptor, &presenter->m_fragmentShader), "creating the fragment shader")
        || !succeeded(gfxDeviceCreateBindGroupLayout(presenter->m_device, &layoutDescriptor, &presenter->m_layout), "creating the bind group layout")) {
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

GfxDevice Presenter::device() const
{
    return m_device;
}

GfxQueue Presenter::queue() const
{
    return m_queue;
}

GfxShader Presenter::vertexShader() const
{
    return m_vertexShader;
}

GfxShader Presenter::fragmentShader() const
{
    return m_fragmentShader;
}

GfxBindGroupLayout Presenter::layout() const
{
    return m_layout;
}

Display::Display(const Presenter& presenter)
    : m_presenter(presenter)
{
}

std::unique_ptr<Display> Display::create(const Presenter& presenter, GfxSurface surface, const GfxSwapchainDescriptor& descriptor)
{
    std::unique_ptr<Display> display(new Display(presenter));
    const GfxDevice device = presenter.device();
    display->m_frameExtent = descriptor.extent;

    GfxSwapchainDescriptor swapchainDescriptor{};
    swapchainDescriptor.sType = GFX_STRUCTURE_TYPE_SWAPCHAIN_DESCRIPTOR;
    swapchainDescriptor.label = "remote window";
    swapchainDescriptor.surface = surface;
    swapchainDescriptor.extent = descriptor.extent;
    swapchainDescriptor.format = descriptor.format;
    swapchainDescriptor.usage = GFX_TEXTURE_USAGE_RENDER_ATTACHMENT;
    swapchainDescriptor.presentMode = descriptor.presentMode;
    swapchainDescriptor.imageCount = descriptor.imageCount;
    if (!succeeded(gfxDeviceCreateSwapchain(device, &swapchainDescriptor, &display->m_swapchain), "creating the swapchain")
        || !succeeded(gfxSwapchainGetInfo(display->m_swapchain, &display->m_info), "reading the swapchain")) {
        return nullptr;
    }

    GfxRenderPassColorAttachment colorAttachment{};
    colorAttachment.target.format = display->m_info.format;
    colorAttachment.target.sampleCount = GFX_SAMPLE_COUNT_1;
    colorAttachment.target.ops = { GFX_LOAD_OP_CLEAR, GFX_STORE_OP_STORE };
    colorAttachment.target.finalLayout = GFX_TEXTURE_LAYOUT_PRESENT_SRC;
    GfxRenderPassDescriptor renderPassDescriptor{};
    renderPassDescriptor.sType = GFX_STRUCTURE_TYPE_RENDER_PASS_DESCRIPTOR;
    renderPassDescriptor.label = "remote window";
    renderPassDescriptor.colorAttachments = &colorAttachment;
    renderPassDescriptor.colorAttachmentCount = 1;
    if (!succeeded(gfxDeviceCreateRenderPass(device, &renderPassDescriptor, &display->m_renderPass), "creating the render pass")) {
        return nullptr;
    }

    for (uint32_t i = 0; i < display->m_info.imageCount; ++i) {
        GfxTextureView view = nullptr;
        if (!succeeded(gfxSwapchainGetTextureView(display->m_swapchain, i, &view), "getting a swapchain view")) {
            return nullptr;
        }
        GfxFramebufferAttachment attachment{};
        attachment.view = view;
        GfxFramebufferDescriptor framebufferDescriptor{};
        framebufferDescriptor.sType = GFX_STRUCTURE_TYPE_FRAMEBUFFER_DESCRIPTOR;
        framebufferDescriptor.label = "remote window";
        framebufferDescriptor.renderPass = display->m_renderPass;
        framebufferDescriptor.colorAttachments = &attachment;
        framebufferDescriptor.colorAttachmentCount = 1;
        framebufferDescriptor.extent = display->m_info.extent;
        GfxFramebuffer framebuffer = nullptr;
        if (!succeeded(gfxDeviceCreateFramebuffer(device, &framebufferDescriptor, &framebuffer), "creating a framebuffer")) {
            return nullptr;
        }
        display->m_framebuffers.push_back(framebuffer);
    }

    GfxColorTargetState target{};
    target.format = display->m_info.format;
    target.writeMask = GFX_COLOR_WRITE_MASK_ALL;
    GfxVertexState vertex{};
    vertex.module = presenter.vertexShader();
    vertex.entryPoint = "main";
    GfxFragmentState fragment{};
    fragment.module = presenter.fragmentShader();
    fragment.entryPoint = "main";
    fragment.targets = &target;
    fragment.targetCount = 1;
    GfxPrimitiveState primitive{};
    primitive.topology = GFX_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    primitive.frontFace = GFX_FRONT_FACE_COUNTER_CLOCKWISE;
    primitive.cullMode = GFX_CULL_MODE_NONE;
    primitive.polygonMode = GFX_POLYGON_MODE_FILL;
    const GfxBindGroupLayout layout = presenter.layout();
    GfxRenderPipelineDescriptor pipelineDescriptor{};
    pipelineDescriptor.sType = GFX_STRUCTURE_TYPE_RENDER_PIPELINE_DESCRIPTOR;
    pipelineDescriptor.label = "remote window";
    pipelineDescriptor.renderPass = display->m_renderPass;
    pipelineDescriptor.vertex = &vertex;
    pipelineDescriptor.fragment = &fragment;
    pipelineDescriptor.primitive = &primitive;
    pipelineDescriptor.sampleCount = GFX_SAMPLE_COUNT_1;
    pipelineDescriptor.bindGroupLayouts = &layout;
    pipelineDescriptor.bindGroupLayoutCount = 1;
    GfxTextureDescriptor frameDescriptor{};
    frameDescriptor.sType = GFX_STRUCTURE_TYPE_TEXTURE_DESCRIPTOR;
    frameDescriptor.label = "remote frame";
    frameDescriptor.type = GFX_TEXTURE_TYPE_2D;
    frameDescriptor.size = { descriptor.extent.width, descriptor.extent.height, 1 };
    frameDescriptor.arrayLayerCount = 1;
    frameDescriptor.mipLevelCount = 1;
    frameDescriptor.sampleCount = GFX_SAMPLE_COUNT_1;
    frameDescriptor.format = frameFormat(descriptor.format, display->m_info.format);
    frameDescriptor.usage = GFX_TEXTURE_USAGE_COPY_DST | GFX_TEXTURE_USAGE_TEXTURE_BINDING;
    GfxTextureViewDescriptor frameViewDescriptor{};
    frameViewDescriptor.sType = GFX_STRUCTURE_TYPE_TEXTURE_VIEW_DESCRIPTOR;
    frameViewDescriptor.viewType = GFX_TEXTURE_VIEW_TYPE_2D;
    frameViewDescriptor.format = frameDescriptor.format;
    frameViewDescriptor.mipLevelCount = 1;
    frameViewDescriptor.arrayLayerCount = 1;
    frameViewDescriptor.aspect = GFX_TEXTURE_ASPECT_ALL;
    if (!succeeded(gfxDeviceCreateRenderPipeline(device, &pipelineDescriptor, &display->m_pipeline), "creating the pipeline")
        || !succeeded(gfxDeviceCreateTexture(device, &frameDescriptor, &display->m_frame), "creating the frame texture")
        || !succeeded(gfxTextureCreateView(display->m_frame, &frameViewDescriptor, &display->m_frameView), "creating the frame view")) {
        return nullptr;
    }

    GfxBindGroupEntry entry{};
    entry.binding = 0;
    entry.type = GFX_BIND_GROUP_ENTRY_TYPE_TEXTURE_VIEW;
    entry.resource.textureView = display->m_frameView;
    GfxBindGroupDescriptor bindGroupDescriptor{};
    bindGroupDescriptor.sType = GFX_STRUCTURE_TYPE_BIND_GROUP_DESCRIPTOR;
    bindGroupDescriptor.label = "remote frame";
    bindGroupDescriptor.layout = layout;
    bindGroupDescriptor.entries = &entry;
    bindGroupDescriptor.entryCount = 1;
    GfxCommandEncoderDescriptor encoderDescriptor{};
    encoderDescriptor.sType = GFX_STRUCTURE_TYPE_COMMAND_ENCODER_DESCRIPTOR;
    encoderDescriptor.label = "remote window";
    GfxSemaphoreDescriptor semaphoreDescriptor{};
    semaphoreDescriptor.sType = GFX_STRUCTURE_TYPE_SEMAPHORE_DESCRIPTOR;
    semaphoreDescriptor.type = GFX_SEMAPHORE_TYPE_BINARY;
    GfxFenceDescriptor fenceDescriptor{};
    fenceDescriptor.sType = GFX_STRUCTURE_TYPE_FENCE_DESCRIPTOR;
    fenceDescriptor.signaled = true;
    if (!succeeded(gfxDeviceCreateBindGroup(device, &bindGroupDescriptor, &display->m_bindGroup), "creating the bind group")
        || !succeeded(gfxDeviceCreateCommandEncoder(device, &encoderDescriptor, &display->m_encoder), "creating the encoder")
        || !succeeded(gfxDeviceCreateSemaphore(device, &semaphoreDescriptor, &display->m_imageAvailable), "creating a semaphore")
        || !succeeded(gfxDeviceCreateFence(device, &fenceDescriptor, &display->m_fence), "creating the fence")) {
        return nullptr;
    }
    for (uint32_t i = 0; i < display->m_info.imageCount; ++i) {
        GfxSemaphore semaphore = nullptr;
        if (!succeeded(gfxDeviceCreateSemaphore(device, &semaphoreDescriptor, &semaphore), "creating a semaphore")) {
            return nullptr;
        }
        display->m_renderFinished.push_back(semaphore);
    }
    return display;
}

Display::~Display()
{
    gfxDeviceWaitIdle(m_presenter.device());
    for (GfxSemaphore semaphore : m_renderFinished) {
        gfxSemaphoreDestroy(semaphore);
    }
    if (m_fence) {
        gfxFenceDestroy(m_fence);
    }
    if (m_imageAvailable) {
        gfxSemaphoreDestroy(m_imageAvailable);
    }
    if (m_encoder) {
        gfxCommandEncoderDestroy(m_encoder);
    }
    if (m_bindGroup) {
        gfxBindGroupDestroy(m_bindGroup);
    }
    if (m_frameView) {
        gfxTextureViewDestroy(m_frameView);
    }
    if (m_frame) {
        gfxTextureDestroy(m_frame);
    }
    if (m_pipeline) {
        gfxRenderPipelineDestroy(m_pipeline);
    }
    for (GfxFramebuffer framebuffer : m_framebuffers) {
        gfxFramebufferDestroy(framebuffer);
    }
    if (m_renderPass) {
        gfxRenderPassDestroy(m_renderPass);
    }
    if (m_swapchain) {
        gfxSwapchainDestroy(m_swapchain);
    }
}

const GfxSwapchainInfo& Display::info() const
{
    return m_info;
}

GfxResult Display::show(const uint8_t* pixels, uint32_t bytesPerRow)
{
    GfxResult result = gfxFenceWait(m_fence, GFX_TIMEOUT_INFINITE);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }

    GfxWriteTextureDescriptor write{};
    write.texture = m_frame;
    write.extent = { m_frameExtent.width, m_frameExtent.height, 1 };
    write.aspect = GFX_TEXTURE_ASPECT_ALL;
    write.bytesPerRow = bytesPerRow;
    write.finalLayout = GFX_TEXTURE_LAYOUT_SHADER_READ_ONLY;
    result = gfxQueueWriteTexture(m_presenter.queue(), &write, pixels, uint64_t{ bytesPerRow } * m_frameExtent.height);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }

    uint32_t imageIndex = 0;
    result = gfxSwapchainAcquireNextImage(m_swapchain, GFX_TIMEOUT_INFINITE, m_imageAvailable, nullptr, &imageIndex);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }

    const GfxColor clear{ 0.0f, 0.0f, 0.0f, 1.0f };
    GfxRenderPassBeginDescriptor begin{};
    begin.sType = GFX_STRUCTURE_TYPE_RENDER_PASS_BEGIN_DESCRIPTOR;
    begin.renderPass = m_renderPass;
    begin.framebuffer = m_framebuffers[imageIndex];
    begin.colorClearValues = &clear;
    begin.colorClearValueCount = 1;
    const GfxViewport viewport{ 0.0f, 0.0f, static_cast<float>(m_info.extent.width), static_cast<float>(m_info.extent.height), 0.0f, 1.0f };
    const GfxScissorRect scissor{ { 0, 0 }, m_info.extent };

    gfxCommandEncoderBegin(m_encoder);
    GfxRenderPassEncoder pass = nullptr;
    result = gfxCommandEncoderBeginRenderPass(m_encoder, &begin, &pass);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    gfxRenderPassEncoderSetPipeline(pass, m_pipeline);
    gfxRenderPassEncoderSetBindGroup(pass, 0, m_bindGroup, nullptr, 0);
    gfxRenderPassEncoderSetViewport(pass, &viewport);
    gfxRenderPassEncoderSetScissorRect(pass, &scissor);
    gfxRenderPassEncoderDraw(pass, 3, 1, 0, 0);
    gfxRenderPassEncoderEnd(pass);
    gfxCommandEncoderEnd(m_encoder);

    const GfxPipelineStageFlags waitStage = GFX_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT;
    GfxSubmitDescriptor submit{};
    submit.sType = GFX_STRUCTURE_TYPE_SUBMIT_DESCRIPTOR;
    submit.commandEncoders = &m_encoder;
    submit.commandEncoderCount = 1;
    submit.waitSemaphores = &m_imageAvailable;
    submit.waitStages = &waitStage;
    submit.waitSemaphoreCount = 1;
    submit.signalSemaphores = &m_renderFinished[imageIndex];
    submit.signalSemaphoreCount = 1;
    submit.signalFence = m_fence;
    gfxFenceReset(m_fence);
    result = gfxQueueSubmit(m_presenter.queue(), &submit);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }

    GfxPresentDescriptor present{};
    present.sType = GFX_STRUCTURE_TYPE_PRESENT_DESCRIPTOR;
    present.waitSemaphores = &m_renderFinished[imageIndex];
    present.waitSemaphoreCount = 1;
    return gfxSwapchainPresent(m_swapchain, &present);
}

} // namespace gfx::backend::remote::client
