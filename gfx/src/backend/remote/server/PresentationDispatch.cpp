#include "Server.h"

#include "Decoder.h"
#include "Dispatch.h"

#include "backend/remote/codec/FrameCodec.h"

#include "common/Logger.h"

#include <span>
#include <vector>

namespace gfx::backend::remote::server {

void Server::createSwapchain(protocol::Reader& reader)
{
    const auto deviceId = reader.value<uint64_t>();
    const auto device = m_objects.get<GfxDevice>(deviceId);
    const auto id = reader.value<uint64_t>();
    const auto extent = reader.value<GfxExtent2D>();
    const auto format = reader.value<GfxFormat>();
    const auto usage = reader.value<GfxTextureUsageFlags>();
    const auto encoding = reader.value<codec::FrameEncoding>();
    const auto imageCount = reader.value<uint32_t>();
    if (!reader.ok() || sizeof(uint64_t) * imageCount > reader.remaining()) {
        reader.fail();
        return;
    }

    Swapchain& swapchain = m_swapchains[id];
    swapchain.extent = extent;
    m_objects.put(id, deviceId, &swapchain, [this, id] { releaseSwapchain(id); });
    const auto fail = [&] {
        m_objects.erase(id);
        releaseSwapchain(id);
    };
    if (!check(gfxDeviceGetQueue(device, &swapchain.queue))) {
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
    for (uint32_t i = 0; i < imageCount; ++i) {
        const auto viewId = reader.value<uint64_t>();
        GfxTexture texture = nullptr;
        if (!check(gfxDeviceCreateTexture(device, &textureDescriptor, &texture))) {
            fail();
            return;
        }
        swapchain.textures.push_back(texture);
        GfxTextureView view = nullptr;
        if (!check(gfxTextureCreateView(texture, &viewDescriptor, &view))) {
            fail();
            return;
        }
        swapchain.views.push_back(view);
        swapchain.viewIds.push_back(viewId);
        m_objects.put(viewId, id, view);
    }

    swapchain.bytesPerRow = codec::frameBytesPerRow(extent.width, format);
    swapchain.encoder = codec::createFrameEncoder(encoding, { extent.width, extent.height, swapchain.bytesPerRow, format });
    if (!swapchain.encoder) {
        common::Logger::instance().logError("remote server: cannot encode the swapchain's frames as encoding {}", static_cast<int>(encoding));
        check(GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED);
        fail();
        return;
    }
    GfxBufferDescriptor bufferDescriptor{};
    bufferDescriptor.sType = GFX_STRUCTURE_TYPE_BUFFER_DESCRIPTOR;
    bufferDescriptor.label = "remote swapchain readback";
    bufferDescriptor.size = uint64_t{ swapchain.bytesPerRow } * extent.height;
    bufferDescriptor.usage = GFX_BUFFER_USAGE_MAP_READ | GFX_BUFFER_USAGE_COPY_DST;
    bufferDescriptor.memoryProperties = GFX_MEMORY_PROPERTY_HOST_VISIBLE | GFX_MEMORY_PROPERTY_HOST_COHERENT | GFX_MEMORY_PROPERTY_HOST_CACHED;
    GfxCommandEncoderDescriptor encoderDescriptor{};
    encoderDescriptor.sType = GFX_STRUCTURE_TYPE_COMMAND_ENCODER_DESCRIPTOR;
    encoderDescriptor.label = "remote swapchain readback";
    GfxFenceDescriptor fenceDescriptor{};
    fenceDescriptor.sType = GFX_STRUCTURE_TYPE_FENCE_DESCRIPTOR;
    for (Readback& readback : swapchain.readbacks) {
        if (!check(gfxDeviceCreateBuffer(device, &bufferDescriptor, &readback.buffer))
            || !check(gfxDeviceCreateCommandEncoder(device, &encoderDescriptor, &readback.encoder))
            || !check(gfxDeviceCreateFence(device, &fenceDescriptor, &readback.fence))) {
            fail();
            return;
        }
    }
}

void Server::releaseSwapchain(uint64_t id)
{
    const auto it = m_swapchains.find(id);
    if (it == m_swapchains.end()) {
        return;
    }
    Swapchain& swapchain = it->second;
    gfxQueueWaitIdle(swapchain.queue);
    for (const PendingPresent& present : swapchain.presents) {
        sendReply(present.request, GFX_RESULT_ERROR_OUT_OF_DATE, [](protocol::Writer&) {});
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

void Server::acquire(protocol::Reader& reader)
{
    const auto it = m_swapchains.find(reader.value<uint64_t>());
    GfxSemaphore semaphore = object<GfxSemaphore>(reader);
    const auto fence = object<GfxFence>(reader);
    if (it == m_swapchains.end() || (!semaphore && !fence)) {
        return;
    }
    // The image is free once the previous present has read it back, so acquiring only signals
    GfxSubmitDescriptor submit{};
    submit.sType = GFX_STRUCTURE_TYPE_SUBMIT_DESCRIPTOR;
    submit.signalSemaphores = &semaphore;
    submit.signalSemaphoreCount = semaphore ? 1u : 0u;
    submit.signalFence = fence;
    check(gfxQueueSubmit(it->second.queue, &submit));
}

void Server::present(protocol::Reader& reader)
{
    const auto it = m_swapchains.find(reader.value<uint64_t>());
    const auto imageIndex = reader.value<uint32_t>();
    const GfxSemaphore* waits = nullptr;
    uint32_t waitCount = reader.value<uint32_t>();
    Decoder decoder(reader, m_arena, m_objects);
    decoder.handles(waits, waitCount);
    if (!reader.ok() || decoder.unknown() || it == m_swapchains.end() || imageIndex >= it->second.textures.size()) {
        reply(GFX_RESULT_ERROR_INVALID_ARGUMENT);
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
    copy.bytesPerRow = swapchain.bytesPerRow;
    copy.extent = { swapchain.extent.width, swapchain.extent.height, 1 };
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
    const std::vector<GfxPipelineStageFlags> waitStages(waitCount, GFX_PIPELINE_STAGE_TRANSFER);
    GfxSubmitDescriptor submit{};
    submit.sType = GFX_STRUCTURE_TYPE_SUBMIT_DESCRIPTOR;
    submit.commandEncoders = &readback.encoder;
    submit.commandEncoderCount = 1;
    submit.waitSemaphores = waits;
    submit.waitStages = waitStages.data();
    submit.waitSemaphoreCount = waitCount;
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
        reply(result);
        return;
    }
    swapchain.presents.push_back({ m_request, slot });
    swapchain.nextReadback = (slot + 1) % protocol::PRESENTS_IN_FLIGHT;
    m_request = 0;
}

void Server::finishPresent(Swapchain& swapchain, GfxResult result)
{
    const PendingPresent present = swapchain.presents.front();
    swapchain.presents.pop_front();
    const Readback& readback = swapchain.readbacks[present.readback];
    gfxFenceReset(readback.fence);
    const uint64_t size = uint64_t{ swapchain.bytesPerRow } * swapchain.extent.height;
    void* pixels = nullptr;
    if (result == GFX_RESULT_SUCCESS) {
        result = gfxBufferMap(readback.buffer, 0, size, &pixels);
    }
    // Sent before unmapping, so an encoding that keeps the pixels as they are copies nothing
    std::span<const uint8_t> encoded;
    if (result == GFX_RESULT_SUCCESS) {
        encoded = swapchain.encoder->encode(static_cast<const uint8_t*>(pixels));
    }
    sendReply(present.request, result, [&](protocol::Writer& writer) { writer.bytes(encoded.data(), encoded.size()); });
    if (pixels) {
        gfxBufferUnmap(readback.buffer);
    }
}

bool Server::dispatchPresentation(protocol::Command command, protocol::Reader& reader)
{
    switch (command) {
    case protocol::Command::DeviceCreateSwapchain:
        createSwapchain(reader);
        return true;
    case protocol::Command::SwapchainDestroy: {
        const auto id = reader.value<uint64_t>();
        m_objects.erase(id);
        releaseSwapchain(id);
        return true;
    }
    case protocol::Command::SwapchainAcquireNextImage:
        acquire(reader);
        return true;
    case protocol::Command::SwapchainPresent:
        present(reader);
        return true;
    default:
        return false;
    }
}

} // namespace gfx::backend::remote::server
