#include "Display.h"

namespace gfx::backend::remote::client::display {

namespace {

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

Display::Display(GfxDevice device, GfxQueue queue, GfxExtent2D frameExtent)
    : m_device(device)
    , m_queue(queue)
    , m_frameExtent(frameExtent)
{
}

Display::~Display()
{
    gfxDeviceWaitIdle(m_device);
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
    result = upload(pixels, bytesPerRow);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    uint32_t imageIndex = 0;
    result = gfxSwapchainAcquireNextImage(m_swapchain, GFX_TIMEOUT_INFINITE, m_imageAvailable, nullptr, &imageIndex);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    result = record(imageIndex);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    result = submit(imageIndex);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    return present(imageIndex);
}

GfxResult Display::createSwapchain(GfxSurface surface, const GfxSwapchainDescriptor& descriptor)
{
    GfxSwapchainDescriptor swapchainDescriptor{};
    swapchainDescriptor.sType = GFX_STRUCTURE_TYPE_SWAPCHAIN_DESCRIPTOR;
    swapchainDescriptor.label = "remote window";
    swapchainDescriptor.surface = surface;
    swapchainDescriptor.extent = descriptor.extent;
    swapchainDescriptor.format = descriptor.format;
    swapchainDescriptor.usage = GFX_TEXTURE_USAGE_RENDER_ATTACHMENT;
    swapchainDescriptor.presentMode = descriptor.presentMode;
    swapchainDescriptor.imageCount = descriptor.imageCount;
    const GfxResult result = gfxDeviceCreateSwapchain(m_device, &swapchainDescriptor, &m_swapchain);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    return gfxSwapchainGetInfo(m_swapchain, &m_info);
}

GfxResult Display::createRenderPass()
{
    GfxRenderPassColorAttachment colorAttachment{};
    colorAttachment.target.format = m_info.format;
    colorAttachment.target.sampleCount = GFX_SAMPLE_COUNT_1;
    colorAttachment.target.ops = { GFX_LOAD_OP_CLEAR, GFX_STORE_OP_STORE };
    colorAttachment.target.finalLayout = GFX_TEXTURE_LAYOUT_PRESENT_SRC;
    GfxRenderPassDescriptor renderPassDescriptor{};
    renderPassDescriptor.sType = GFX_STRUCTURE_TYPE_RENDER_PASS_DESCRIPTOR;
    renderPassDescriptor.label = "remote window";
    renderPassDescriptor.colorAttachments = &colorAttachment;
    renderPassDescriptor.colorAttachmentCount = 1;
    return gfxDeviceCreateRenderPass(m_device, &renderPassDescriptor, &m_renderPass);
}

GfxResult Display::createFramebuffers()
{
    for (uint32_t i = 0; i < m_info.imageCount; ++i) {
        GfxTextureView view = nullptr;
        GfxResult result = gfxSwapchainGetTextureView(m_swapchain, i, &view);
        if (result != GFX_RESULT_SUCCESS) {
            return result;
        }
        GfxFramebufferAttachment attachment{};
        attachment.view = view;
        GfxFramebufferDescriptor framebufferDescriptor{};
        framebufferDescriptor.sType = GFX_STRUCTURE_TYPE_FRAMEBUFFER_DESCRIPTOR;
        framebufferDescriptor.label = "remote window";
        framebufferDescriptor.renderPass = m_renderPass;
        framebufferDescriptor.colorAttachments = &attachment;
        framebufferDescriptor.colorAttachmentCount = 1;
        framebufferDescriptor.extent = m_info.extent;
        GfxFramebuffer framebuffer = nullptr;
        result = gfxDeviceCreateFramebuffer(m_device, &framebufferDescriptor, &framebuffer);
        if (result != GFX_RESULT_SUCCESS) {
            return result;
        }
        m_framebuffers.push_back(framebuffer);
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult Display::createPipeline(GfxShader vertexShader, GfxShader fragmentShader, GfxBindGroupLayout layout)
{
    GfxColorTargetState target{};
    target.format = m_info.format;
    target.writeMask = GFX_COLOR_WRITE_MASK_ALL;
    GfxVertexState vertex{};
    vertex.module = vertexShader;
    vertex.entryPoint = "main";
    GfxFragmentState fragment{};
    fragment.module = fragmentShader;
    fragment.entryPoint = "main";
    fragment.targets = &target;
    fragment.targetCount = 1;
    GfxPrimitiveState primitive{};
    primitive.topology = GFX_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    primitive.frontFace = GFX_FRONT_FACE_COUNTER_CLOCKWISE;
    primitive.cullMode = GFX_CULL_MODE_NONE;
    primitive.polygonMode = GFX_POLYGON_MODE_FILL;
    GfxRenderPipelineDescriptor pipelineDescriptor{};
    pipelineDescriptor.sType = GFX_STRUCTURE_TYPE_RENDER_PIPELINE_DESCRIPTOR;
    pipelineDescriptor.label = "remote window";
    pipelineDescriptor.renderPass = m_renderPass;
    pipelineDescriptor.vertex = &vertex;
    pipelineDescriptor.fragment = &fragment;
    pipelineDescriptor.primitive = &primitive;
    pipelineDescriptor.sampleCount = GFX_SAMPLE_COUNT_1;
    pipelineDescriptor.bindGroupLayouts = &layout;
    pipelineDescriptor.bindGroupLayoutCount = 1;
    return gfxDeviceCreateRenderPipeline(m_device, &pipelineDescriptor, &m_pipeline);
}

GfxResult Display::createFrame(GfxFormat serverFormat, GfxBindGroupLayout layout)
{
    GfxTextureDescriptor frameDescriptor{};
    frameDescriptor.sType = GFX_STRUCTURE_TYPE_TEXTURE_DESCRIPTOR;
    frameDescriptor.label = "remote frame";
    frameDescriptor.type = GFX_TEXTURE_TYPE_2D;
    frameDescriptor.size = { m_frameExtent.width, m_frameExtent.height, 1 };
    frameDescriptor.arrayLayerCount = 1;
    frameDescriptor.mipLevelCount = 1;
    frameDescriptor.sampleCount = GFX_SAMPLE_COUNT_1;
    frameDescriptor.format = frameFormat(serverFormat, m_info.format);
    frameDescriptor.usage = GFX_TEXTURE_USAGE_COPY_DST | GFX_TEXTURE_USAGE_TEXTURE_BINDING;
    GfxTextureViewDescriptor frameViewDescriptor{};
    frameViewDescriptor.sType = GFX_STRUCTURE_TYPE_TEXTURE_VIEW_DESCRIPTOR;
    frameViewDescriptor.viewType = GFX_TEXTURE_VIEW_TYPE_2D;
    frameViewDescriptor.format = frameDescriptor.format;
    frameViewDescriptor.mipLevelCount = 1;
    frameViewDescriptor.arrayLayerCount = 1;
    frameViewDescriptor.aspect = GFX_TEXTURE_ASPECT_ALL;
    GfxResult result = gfxDeviceCreateTexture(m_device, &frameDescriptor, &m_frame);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    result = gfxTextureCreateView(m_frame, &frameViewDescriptor, &m_frameView);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }

    GfxBindGroupEntry entry{};
    entry.binding = 0;
    entry.type = GFX_BIND_GROUP_ENTRY_TYPE_TEXTURE_VIEW;
    entry.resource.textureView = m_frameView;
    GfxBindGroupDescriptor bindGroupDescriptor{};
    bindGroupDescriptor.sType = GFX_STRUCTURE_TYPE_BIND_GROUP_DESCRIPTOR;
    bindGroupDescriptor.label = "remote frame";
    bindGroupDescriptor.layout = layout;
    bindGroupDescriptor.entries = &entry;
    bindGroupDescriptor.entryCount = 1;
    return gfxDeviceCreateBindGroup(m_device, &bindGroupDescriptor, &m_bindGroup);
}

GfxResult Display::createSubmission()
{
    GfxCommandEncoderDescriptor encoderDescriptor{};
    encoderDescriptor.sType = GFX_STRUCTURE_TYPE_COMMAND_ENCODER_DESCRIPTOR;
    encoderDescriptor.label = "remote window";
    GfxSemaphoreDescriptor semaphoreDescriptor{};
    semaphoreDescriptor.sType = GFX_STRUCTURE_TYPE_SEMAPHORE_DESCRIPTOR;
    semaphoreDescriptor.type = GFX_SEMAPHORE_TYPE_BINARY;
    GfxFenceDescriptor fenceDescriptor{};
    fenceDescriptor.sType = GFX_STRUCTURE_TYPE_FENCE_DESCRIPTOR;
    fenceDescriptor.signaled = true;
    GfxResult result = gfxDeviceCreateCommandEncoder(m_device, &encoderDescriptor, &m_encoder);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    result = gfxDeviceCreateSemaphore(m_device, &semaphoreDescriptor, &m_imageAvailable);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    result = gfxDeviceCreateFence(m_device, &fenceDescriptor, &m_fence);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    for (uint32_t i = 0; i < m_info.imageCount; ++i) {
        GfxSemaphore semaphore = nullptr;
        result = gfxDeviceCreateSemaphore(m_device, &semaphoreDescriptor, &semaphore);
        if (result != GFX_RESULT_SUCCESS) {
            return result;
        }
        m_renderFinished.push_back(semaphore);
    }
    return GFX_RESULT_SUCCESS;
}

GfxResult Display::upload(const uint8_t* pixels, uint32_t bytesPerRow)
{
    GfxWriteTextureDescriptor write{};
    write.texture = m_frame;
    write.extent = { m_frameExtent.width, m_frameExtent.height, 1 };
    write.aspect = GFX_TEXTURE_ASPECT_ALL;
    write.bytesPerRow = bytesPerRow;
    write.finalLayout = GFX_TEXTURE_LAYOUT_SHADER_READ_ONLY;
    return gfxQueueWriteTexture(m_queue, &write, pixels, uint64_t{ bytesPerRow } * m_frameExtent.height);
}

GfxResult Display::record(uint32_t imageIndex)
{
    const GfxColor clear{ 0.0f, 0.0f, 0.0f, 1.0f };
    GfxRenderPassBeginDescriptor begin{};
    begin.sType = GFX_STRUCTURE_TYPE_RENDER_PASS_BEGIN_DESCRIPTOR;
    begin.renderPass = m_renderPass;
    begin.framebuffer = m_framebuffers[imageIndex];
    begin.colorClearValues = &clear;
    begin.colorClearValueCount = 1;
    const GfxViewport viewport{ 0.0f, 0.0f, static_cast<float>(m_info.extent.width), static_cast<float>(m_info.extent.height), 0.0f, 1.0f };
    const GfxScissorRect scissor{ { 0, 0 }, m_info.extent };

    GfxResult result = gfxCommandEncoderBegin(m_encoder);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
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
    result = gfxRenderPassEncoderEnd(pass);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    return gfxCommandEncoderEnd(m_encoder);
}

GfxResult Display::submit(uint32_t imageIndex)
{
    const GfxPipelineStageFlags waitStage = GFX_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT;
    GfxSubmitDescriptor descriptor{};
    descriptor.sType = GFX_STRUCTURE_TYPE_SUBMIT_DESCRIPTOR;
    descriptor.commandEncoders = &m_encoder;
    descriptor.commandEncoderCount = 1;
    descriptor.waitSemaphores = &m_imageAvailable;
    descriptor.waitStages = &waitStage;
    descriptor.waitSemaphoreCount = 1;
    descriptor.signalSemaphores = &m_renderFinished[imageIndex];
    descriptor.signalSemaphoreCount = 1;
    descriptor.signalFence = m_fence;
    const GfxResult result = gfxFenceReset(m_fence);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    return gfxQueueSubmit(m_queue, &descriptor);
}

GfxResult Display::present(uint32_t imageIndex)
{
    GfxPresentDescriptor descriptor{};
    descriptor.sType = GFX_STRUCTURE_TYPE_PRESENT_DESCRIPTOR;
    descriptor.waitSemaphores = &m_renderFinished[imageIndex];
    descriptor.waitSemaphoreCount = 1;
    return gfxSwapchainPresent(m_swapchain, &descriptor);
}

} // namespace gfx::backend::remote::client::display
