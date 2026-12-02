#include "Swapchains.h"

#include "common/Logger.h"

#include <algorithm>
#include <vector>

namespace gfx::backend::remote::server {

Swapchains::Swapchains(ObjectTable& objects, Connection& connection, Answer& answer)
    : m_objects(objects)
    , m_connection(connection)
    , m_answer(answer)
{
}

void Swapchains::create(uint64_t deviceId, uint64_t id, GfxExtent2D extent, GfxFormat format, GfxTextureUsageFlags usage, codec::Encoding encoding, protocol::List<uint64_t> viewIds)
{
    if (!viewIds.items) {
        m_answer.check(GFX_RESULT_ERROR_INVALID_ARGUMENT);
        return;
    }
    const auto device = m_objects.get<GfxDevice>(deviceId);
    Swapchain& swapchain = m_swapchains[id];
    swapchain.layout = codec::swapchainLayout(extent, format);
    m_objects.put(id, deviceId, &swapchain, [this, id] { release(id); });
    const auto fail = [&] {
        m_objects.erase(id);
        release(id);
    };
    if (!m_answer.check(gfxDeviceGetQueue(device, &swapchain.queue))) {
        fail();
        return;
    }

    GfxTextureDescriptor textureDescriptor{};
    textureDescriptor.sType = GFX_STRUCTURE_TYPE_TEXTURE_DESCRIPTOR;
    textureDescriptor.label = "remote swapchain image";
    textureDescriptor.type = GFX_TEXTURE_TYPE_2D;
    textureDescriptor.size = { extent.width, extent.height, 1 };
    textureDescriptor.arrayLayerCount = 1;
    textureDescriptor.mipLevelCount = 1;
    textureDescriptor.sampleCount = GFX_SAMPLE_COUNT_1;
    textureDescriptor.format = format;
    textureDescriptor.usage = usage | GFX_TEXTURE_USAGE_COPY_SRC;
    GfxTextureViewDescriptor viewDescriptor{};
    viewDescriptor.sType = GFX_STRUCTURE_TYPE_TEXTURE_VIEW_DESCRIPTOR;
    viewDescriptor.viewType = GFX_TEXTURE_VIEW_TYPE_2D;
    viewDescriptor.format = format;
    viewDescriptor.mipLevelCount = 1;
    viewDescriptor.arrayLayerCount = 1;
    viewDescriptor.aspect = GFX_TEXTURE_ASPECT_ALL;
    for (uint32_t i = 0; i < viewIds.count; ++i) {
        GfxTexture texture = nullptr;
        if (!m_answer.check(gfxDeviceCreateTexture(device, &textureDescriptor, &texture))) {
            fail();
            return;
        }
        swapchain.textures.push_back(texture);
        GfxTextureView view = nullptr;
        if (!m_answer.check(gfxTextureCreateView(texture, &viewDescriptor, &view))) {
            fail();
            return;
        }
        swapchain.views.push_back(view);
        swapchain.viewIds.push_back(viewIds.items[i]);
        m_objects.put(viewIds.items[i], id, view);
    }

    swapchain.encoder = codec::createEncoder(encoding, swapchain.layout);
    if (!swapchain.encoder) {
        common::Logger::instance().logError("remote server: cannot encode the swapchain's frames as encoding {}", static_cast<int>(encoding));
        m_answer.check(GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED);
        fail();
        return;
    }
    GfxBufferDescriptor bufferDescriptor{};
    bufferDescriptor.sType = GFX_STRUCTURE_TYPE_BUFFER_DESCRIPTOR;
    bufferDescriptor.label = "remote swapchain readback";
    bufferDescriptor.size = swapchain.layout.size;
    bufferDescriptor.usage = GFX_BUFFER_USAGE_MAP_READ | GFX_BUFFER_USAGE_COPY_DST;
    bufferDescriptor.memoryProperties = GFX_MEMORY_PROPERTY_HOST_VISIBLE | GFX_MEMORY_PROPERTY_HOST_COHERENT | GFX_MEMORY_PROPERTY_HOST_CACHED;
    GfxCommandEncoderDescriptor encoderDescriptor{};
    encoderDescriptor.sType = GFX_STRUCTURE_TYPE_COMMAND_ENCODER_DESCRIPTOR;
    encoderDescriptor.label = "remote swapchain readback";
    GfxFenceDescriptor fenceDescriptor{};
    fenceDescriptor.sType = GFX_STRUCTURE_TYPE_FENCE_DESCRIPTOR;
    for (Readback& readback : swapchain.readbacks) {
        if (!m_answer.check(gfxDeviceCreateBuffer(device, &bufferDescriptor, &readback.buffer))) {
            fail();
            return;
        }
        if (!m_answer.check(gfxDeviceCreateCommandEncoder(device, &encoderDescriptor, &readback.encoder))) {
            fail();
            return;
        }
        if (!m_answer.check(gfxDeviceCreateFence(device, &fenceDescriptor, &readback.fence))) {
            fail();
            return;
        }
    }
}

void Swapchains::release(uint64_t id)
{
    const auto it = m_swapchains.find(id);
    if (it == m_swapchains.end()) {
        return;
    }
    Swapchain& swapchain = it->second;
    gfxQueueWaitIdle(swapchain.queue);
    for (const PendingPresent& present : swapchain.presents) {
        m_connection.sendReply(present.request, GFX_RESULT_ERROR_OUT_OF_DATE, [](protocol::Writer&) {});
    }
    for (const GfxTextureView view : swapchain.views) {
        gfxTextureViewDestroy(view);
    }
    for (const uint64_t viewId : swapchain.viewIds) {
        m_objects.erase(viewId);
    }
    for (const GfxTexture texture : swapchain.textures) {
        gfxTextureDestroy(texture);
    }
    for (const Readback& readback : swapchain.readbacks) {
        gfxBufferDestroy(readback.buffer);
        gfxCommandEncoderDestroy(readback.encoder);
        gfxFenceDestroy(readback.fence);
    }
    m_swapchains.erase(it);
}

void Swapchains::destroy(uint64_t id)
{
    m_objects.erase(id);
    release(id);
}

void Swapchains::acquire(uint64_t id, GfxSemaphore semaphore, GfxFence fence)
{
    const auto it = m_swapchains.find(id);
    if (it == m_swapchains.end() || (!semaphore && !fence)) {
        return;
    }
    // The image is free once the previous present has read it back, so acquiring only signals
    GfxSubmitDescriptor submit{};
    submit.sType = GFX_STRUCTURE_TYPE_SUBMIT_DESCRIPTOR;
    submit.signalSemaphores = &semaphore;
    submit.signalSemaphoreCount = semaphore ? 1u : 0u;
    submit.signalFence = fence;
    m_answer.check(gfxQueueSubmit(it->second.queue, &submit));
}

void Swapchains::present(uint64_t id, uint32_t imageIndex, protocol::List<GfxSemaphore> waits)
{
    const auto it = m_swapchains.find(id);
    if (it == m_swapchains.end() || imageIndex >= it->second.textures.size()) {
        m_answer.reply(GFX_RESULT_ERROR_INVALID_ARGUMENT);
        return;
    }

    Swapchain& swapchain = it->second;
    if (swapchain.presents.size() == protocol::PRESENTS_IN_FLIGHT) {
        // Only a client that keeps more presents on their way than it should gets here
        finishPresent(swapchain, gfxFenceWait(swapchain.readbacks[swapchain.presents.front().readback].fence, GFX_TIMEOUT_INFINITE));
    }
    const uint32_t slot = swapchain.nextReadback;
    const Readback& readback = swapchain.readbacks[slot];
    GfxCopyTextureToBufferDescriptor copy{};
    copy.source = swapchain.textures[imageIndex];
    copy.mipLevelCount = 1;
    copy.aspect = GFX_TEXTURE_ASPECT_ALL;
    copy.destination = readback.buffer;
    copy.bytesPerRow = swapchain.layout.bytesPerRow;
    copy.extent = { swapchain.layout.width, swapchain.layout.height, 1 };
    copy.finalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
    GfxBufferBarrier toHost{};
    toHost.buffer = readback.buffer;
    toHost.srcStageMask = GFX_PIPELINE_STAGE_TRANSFER;
    toHost.dstStageMask = GFX_PIPELINE_STAGE_HOST;
    toHost.srcAccessMask = GFX_ACCESS_TRANSFER_WRITE;
    toHost.dstAccessMask = GFX_ACCESS_HOST_READ;
    toHost.size = GFX_WHOLE_SIZE;
    toHost.srcQueueFamilyIndex = GFX_QUEUE_FAMILY_IGNORED;
    toHost.dstQueueFamilyIndex = GFX_QUEUE_FAMILY_IGNORED;
    GfxPipelineBarrierDescriptor barrier{};
    barrier.sType = GFX_STRUCTURE_TYPE_PIPELINE_BARRIER_DESCRIPTOR;
    barrier.bufferBarriers = &toHost;
    barrier.bufferBarrierCount = 1;
    const std::vector<GfxPipelineStageFlags> waitStages(waits.count, GFX_PIPELINE_STAGE_TRANSFER);
    GfxSubmitDescriptor submit{};
    submit.sType = GFX_STRUCTURE_TYPE_SUBMIT_DESCRIPTOR;
    submit.commandEncoders = &readback.encoder;
    submit.commandEncoderCount = 1;
    submit.waitSemaphores = waits.items;
    submit.waitStages = waitStages.data();
    submit.waitSemaphoreCount = waits.count;
    submit.signalFence = readback.fence;

    GfxResult result = gfxCommandEncoderBegin(readback.encoder);
    if (result == GFX_RESULT_SUCCESS) {
        result = gfxCommandEncoderCopyTextureToBuffer(readback.encoder, &copy);
    }
    if (result == GFX_RESULT_SUCCESS) {
        result = gfxCommandEncoderPipelineBarrier(readback.encoder, &barrier);
    }
    if (result == GFX_RESULT_SUCCESS) {
        result = gfxCommandEncoderEnd(readback.encoder);
    }
    if (result == GFX_RESULT_SUCCESS) {
        result = gfxQueueSubmit(swapchain.queue, &submit);
    }
    if (result != GFX_RESULT_SUCCESS) {
        m_answer.reply(result);
        return;
    }
    swapchain.presents.push_back({ m_answer.defer(), slot });
    swapchain.nextReadback = (slot + 1) % protocol::PRESENTS_IN_FLIGHT;
}

bool Swapchains::pending() const
{
    return std::any_of(m_swapchains.begin(), m_swapchains.end(), [](const auto& entry) { return !entry.second.presents.empty(); });
}

void Swapchains::poll()
{
    for (auto& [id, swapchain] : m_swapchains) {
        while (!swapchain.presents.empty()) {
            const GfxResult result = gfxFenceWait(swapchain.readbacks[swapchain.presents.front().readback].fence, 0);
            if (result == GFX_RESULT_TIMEOUT) {
                break;
            }
            finishPresent(swapchain, result);
        }
    }
}

void Swapchains::finishPresent(Swapchain& swapchain, GfxResult result)
{
    const PendingPresent present = swapchain.presents.front();
    swapchain.presents.pop_front();
    const Readback& readback = swapchain.readbacks[present.readback];
    gfxFenceReset(readback.fence);
    void* pixels = nullptr;
    if (result == GFX_RESULT_SUCCESS) {
        result = gfxBufferMap(readback.buffer, 0, swapchain.layout.size, &pixels);
    }
    m_connection.sendEncoded(present.request, result, *swapchain.encoder, static_cast<const uint8_t*>(pixels));
    if (pixels) {
        gfxBufferUnmap(readback.buffer);
    }
}

} // namespace gfx::backend::remote::server
