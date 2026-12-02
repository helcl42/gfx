#include "Swapchains.h"

#include "../protocol/Wire.h"

#include <algorithm>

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

    if (!m_answer.check(Download::create(m_connection, m_answer, { device, swapchain.queue }, encoding, swapchain.layout, protocol::PRESENTS_IN_FLIGHT, swapchain.frames))) {
        fail();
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
    if (swapchain.frames) {
        swapchain.frames->cancel(GFX_RESULT_ERROR_OUT_OF_DATE);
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
    const Swapchain& swapchain = it->second;
    GfxCopyTextureToBufferDescriptor copy{};
    copy.source = swapchain.textures[imageIndex];
    copy.mipLevelCount = 1;
    copy.aspect = GFX_TEXTURE_ASPECT_ALL;
    copy.bytesPerRow = swapchain.layout.bytesPerRow;
    copy.extent = { swapchain.layout.width, swapchain.layout.height, 1 };
    copy.finalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
    swapchain.frames->read(copy, { waits.items, nullptr, waits.count });
}

bool Swapchains::pending() const
{
    return std::any_of(m_swapchains.begin(), m_swapchains.end(), [](const auto& entry) { return entry.second.frames->pending(); });
}

void Swapchains::poll()
{
    for (auto& [id, swapchain] : m_swapchains) {
        swapchain.frames->poll();
    }
}

} // namespace gfx::backend::remote::server
