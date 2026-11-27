#include "Server.h"

#include "Codec.h"
#include "Decoder.h"
#include "FrameCodec.h"
#include "Handshake.h"

#include "common/Logger.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <thread>
#include <utility>

namespace gfx::backend::remote {

namespace {

    // Offscreen textures are never presented, so whatever the client meant for its window is left ready to copy
    GfxTextureLayout offscreen(GfxTextureLayout layout)
    {
        return layout == GFX_TEXTURE_LAYOUT_PRESENT_SRC ? GFX_TEXTURE_LAYOUT_TRANSFER_SRC : layout;
    }

    template <typename D>
    void adapt(D&)
    {
    }

    void adapt(GfxRenderPassDescriptor& descriptor)
    {
        for (uint32_t i = 0; i < descriptor.colorAttachmentCount; ++i) {
            auto& attachment = const_cast<GfxRenderPassColorAttachment&>(descriptor.colorAttachments[i]);
            attachment.target.finalLayout = offscreen(attachment.target.finalLayout);
            if (attachment.resolveTarget) {
                auto& resolve = const_cast<GfxRenderPassColorAttachmentTarget&>(*attachment.resolveTarget);
                resolve.finalLayout = offscreen(resolve.finalLayout);
            }
        }
    }

    void adapt(GfxPipelineBarrierDescriptor& descriptor)
    {
        for (uint32_t i = 0; i < descriptor.textureBarrierCount; ++i) {
            auto& barrier = const_cast<GfxTextureBarrier&>(descriptor.textureBarriers[i]);
            barrier.oldLayout = offscreen(barrier.oldLayout);
            barrier.newLayout = offscreen(barrier.newLayout);
        }
    }

    // Leaves out the extensions only a window needs, so the server runs without a display
    void dropExtension(const char**& names, uint32_t& count, const char* dropped, std::vector<const char*>& storage)
    {
        storage.clear();
        for (uint32_t i = 0; i < count; ++i) {
            if (std::strcmp(names[i], dropped) != 0) {
                storage.push_back(names[i]);
            }
        }
        names = storage.data();
        count = static_cast<uint32_t>(storage.size());
    }

    void logRemote(const char* what, GfxResult result)
    {
        common::Logger::instance().logError("remote server: {} failed: {}", what, gfxResultToString(result));
    }

    // A pass encoder's end is its destruction
    GfxResult destroyObject(GfxInstance object) { return gfxInstanceDestroy(object); }
    GfxResult destroyObject(GfxDevice object) { return gfxDeviceDestroy(object); }
    GfxResult destroyObject(GfxBuffer object) { return gfxBufferDestroy(object); }
    GfxResult destroyObject(GfxTexture object) { return gfxTextureDestroy(object); }
    GfxResult destroyObject(GfxTextureView object) { return gfxTextureViewDestroy(object); }
    GfxResult destroyObject(GfxSampler object) { return gfxSamplerDestroy(object); }
    GfxResult destroyObject(GfxShader object) { return gfxShaderDestroy(object); }
    GfxResult destroyObject(GfxBindGroupLayout object) { return gfxBindGroupLayoutDestroy(object); }
    GfxResult destroyObject(GfxBindGroup object) { return gfxBindGroupDestroy(object); }
    GfxResult destroyObject(GfxRenderPipeline object) { return gfxRenderPipelineDestroy(object); }
    GfxResult destroyObject(GfxComputePipeline object) { return gfxComputePipelineDestroy(object); }
    GfxResult destroyObject(GfxRenderPass object) { return gfxRenderPassDestroy(object); }
    GfxResult destroyObject(GfxFramebuffer object) { return gfxFramebufferDestroy(object); }
    GfxResult destroyObject(GfxCommandEncoder object) { return gfxCommandEncoderDestroy(object); }
    GfxResult destroyObject(GfxRenderPassEncoder object) { return gfxRenderPassEncoderEnd(object); }
    GfxResult destroyObject(GfxComputePassEncoder object) { return gfxComputePassEncoderEnd(object); }
    GfxResult destroyObject(GfxFence object) { return gfxFenceDestroy(object); }
    GfxResult destroyObject(GfxSemaphore object) { return gfxSemaphoreDestroy(object); }
    GfxResult destroyObject(GfxQuerySet object) { return gfxQuerySetDestroy(object); }

    std::chrono::steady_clock::time_point deadlineAfter(uint64_t timeoutNs)
    {
        const auto now = std::chrono::steady_clock::now();
        const auto left = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::time_point::max() - now);
        if (timeoutNs >= static_cast<uint64_t>(left.count())) {
            return std::chrono::steady_clock::time_point::max();
        }
        return now + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::nanoseconds(timeoutNs));
    }

} // namespace

Server::Server(std::unique_ptr<Transport> transport, GfxBackend backend)
    : m_transport(std::move(transport))
    , m_backend(backend)
{
}

void Server::run()
{
    const Greeting greeting = greetClient(*m_transport);
    if (greeting != Greeting::Accepted) {
        if (greeting == Greeting::Refused) {
            common::Logger::instance().logError("remote server: refused a client of another protocol version or struct layout");
        }
        m_transport->close();
        return;
    }
    if (gfxLoadBackend(m_backend) != GFX_RESULT_SUCCESS) {
        logRemote("loading the backend", GFX_RESULT_ERROR_BACKEND_NOT_LOADED);
    }

    constexpr std::chrono::milliseconds POLL_INTERVAL{ 1 };
    for (;;) {
        if (pending()) {
            if (std::chrono::steady_clock::now() - m_polled >= POLL_INTERVAL) {
                pollPending();
            }
            if (pending() && !m_transport->readable(POLL_INTERVAL)) {
                continue;
            }
        }

        uint8_t header[COMMAND_HEADER_SIZE];
        if (!m_transport->receive(header, sizeof(header))) {
            break;
        }
        uint32_t size = 0;
        std::memcpy(&size, header, sizeof(size));
        std::memcpy(&m_command, header + sizeof(size), sizeof(m_command));
        std::memcpy(&m_request, header + sizeof(size) + sizeof(m_command), sizeof(m_request));
        m_failure = GFX_RESULT_SUCCESS;
        m_input.resize(size);
        if (size > 0 && !m_transport->receive(m_input.data(), size)) {
            break;
        }

        Reader reader(m_input.data(), size);
        const bool known = dispatch(m_command, reader);
        m_arena.clear();
        if (m_request != 0) {
            reply(known && reader.ok() ? m_failure : GFX_RESULT_ERROR_INVALID_ARGUMENT);
        }
        if (!known || !reader.ok()) {
            common::Logger::instance().logError("remote server: malformed command {}", static_cast<int>(m_command));
            break;
        }
    }
    m_transport->close();
    releaseLeftovers();
}

template <typename H>
H Server::object(Reader& reader) const
{
    return m_objects.get<H>(reader.value<uint64_t>());
}

template <typename D>
bool Server::decode(Reader& reader, D& descriptor, const D*& decoded)
{
    decoded = nullptr;
    if (!reader.value<bool>()) {
        return reader.ok();
    }
    Decoder decoder(reader, m_arena, m_objects);
    serialize(decoder, descriptor);
    if (!reader.ok()) {
        return false;
    }
    if (decoder.unknown()) {
        check(GFX_RESULT_ERROR_INVALID_ARGUMENT);
        return false;
    }
    adapt(descriptor);
    decoded = &descriptor;
    return true;
}

template <typename Parent, typename D, typename H>
void Server::create(Reader& reader, GfxResult (*function)(Parent, const D*, H*))
{
    const auto parentId = reader.value<uint64_t>();
    const auto id = reader.value<uint64_t>();
    D descriptor{};
    const D* decoded = nullptr;
    if (!decode(reader, descriptor, decoded)) {
        return;
    }
    H handle = nullptr;
    if (check(function(m_objects.get<Parent>(parentId), decoded, &handle))) {
        m_objects.put(id, parentId, handle, [handle] { destroyObject(handle); });
    }
}

template <typename H>
void Server::destroy(uint64_t id)
{
    const auto handle = m_objects.get<H>(id);
    m_objects.erase(id);
    check(destroyObject(handle));
}

template <typename D>
void Server::record(Reader& reader, GfxResult (*function)(GfxCommandEncoder, const D*))
{
    const auto encoder = object<GfxCommandEncoder>(reader);
    D descriptor{};
    const D* decoded = nullptr;
    if (decode(reader, descriptor, decoded)) {
        check(function(encoder, decoded));
    }
}

void Server::reply(GfxResult result)
{
    reply(result, [](Writer&) {});
}

template <typename F>
void Server::reply(GfxResult result, F&& write)
{
    sendReply(m_request, result, std::forward<F>(write));
    m_request = 0;
}

template <typename F>
void Server::sendReply(uint32_t request, GfxResult result, F&& write)
{
    m_output.clear();
    m_output.value(uint32_t{});
    m_output.value(MessageKind::Reply);
    m_output.value(request);
    m_output.value(result);
    if (result == GFX_RESULT_SUCCESS) {
        write(m_output);
    }
    m_output.patch(0, static_cast<uint32_t>(m_output.size() - MESSAGE_HEADER_SIZE));
    m_transport->send(m_output.data(), m_output.size());
}

bool Server::check(GfxResult result)
{
    if (result >= 0) {
        return true;
    }
    if (m_request != 0) {
        if (m_failure == GFX_RESULT_SUCCESS) {
            m_failure = result;
        }
        return false;
    }
    m_output.clear();
    m_output.value(uint32_t{});
    m_output.value(MessageKind::Error);
    m_output.value(m_command);
    m_output.value(result);
    m_output.patch(0, static_cast<uint32_t>(m_output.size() - MESSAGE_HEADER_SIZE));
    m_transport->send(m_output.data(), m_output.size());
    return false;
}

void Server::wait(std::function<GfxResult()> poll, uint64_t timeoutNs)
{
    const GfxResult result = poll();
    if (result != GFX_RESULT_TIMEOUT || timeoutNs == 0) {
        reply(result);
        return;
    }
    m_waits.push_back({ m_request, std::move(poll), deadlineAfter(timeoutNs) });
    m_request = 0;
}

bool Server::pending() const
{
    return !m_waits.empty() || std::any_of(m_swapchains.begin(), m_swapchains.end(), [](const auto& entry) { return !entry.second.presents.empty(); });
}

void Server::pollPending()
{
    m_polled = std::chrono::steady_clock::now();
    for (auto it = m_waits.begin(); it != m_waits.end();) {
        const GfxResult result = it->poll();
        if (result == GFX_RESULT_TIMEOUT && m_polled < it->deadline) {
            ++it;
            continue;
        }
        sendReply(it->request, result, [](Writer&) {});
        it = m_waits.erase(it);
    }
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

void Server::releaseLeftovers()
{
    m_waits.clear();
    for (const uint64_t id : m_deviceIds) {
        if (m_objects.attached(id)) {
            gfxDeviceWaitIdle(m_objects.get<GfxDevice>(id));
        }
    }
    if (const size_t released = m_objects.releaseAll()) {
        common::Logger::instance().logInfo("remote server: released {} objects the client left behind", released);
    }
}

void Server::createInstance(Reader& reader)
{
    const auto id = reader.value<uint64_t>();
    GfxInstanceDescriptor descriptor{};
    const GfxInstanceDescriptor* decoded = nullptr;
    if (!decode(reader, descriptor, decoded)) {
        reply(GFX_RESULT_ERROR_INVALID_ARGUMENT);
        return;
    }
    std::vector<const char*> extensions;
    dropExtension(descriptor.enabledExtensions, descriptor.enabledExtensionCount, GFX_INSTANCE_EXTENSION_SURFACE, extensions);
    descriptor.backend = m_backend;

    GfxInstance instance = nullptr;
    const GfxResult result = gfxCreateInstance(decoded, &instance);
    if (result == GFX_RESULT_SUCCESS) {
        m_objects.put(id, 0, instance, [instance] { destroyObject(instance); });
    }
    reply(result);
}

void Server::createDevice(Reader& reader)
{
    const auto adapterId = reader.value<uint64_t>();
    const auto id = reader.value<uint64_t>();
    GfxDeviceDescriptor descriptor{};
    const GfxDeviceDescriptor* decoded = nullptr;
    if (!decode(reader, descriptor, decoded)) {
        reply(GFX_RESULT_ERROR_INVALID_ARGUMENT);
        return;
    }
    std::vector<const char*> extensions;
    dropExtension(descriptor.enabledExtensions, descriptor.enabledExtensionCount, GFX_DEVICE_EXTENSION_SWAPCHAIN, extensions);

    GfxDevice device = nullptr;
    const GfxResult result = gfxAdapterCreateDevice(m_objects.get<GfxAdapter>(adapterId), decoded, &device);
    if (result == GFX_RESULT_SUCCESS) {
        m_objects.put(id, adapterId, device, [device] { destroyObject(device); });
        m_deviceIds.push_back(id);
    }
    reply(result, [&](Writer& writer) {
        for (uint32_t layout = 0; layout < TEXTURE_LAYOUT_COUNT; ++layout) {
            writer.value(gfxDeviceGetAccessFlagsForLayout(device, static_cast<GfxTextureLayout>(layout)));
        }
    });
}

void Server::enumerateAdapters(Reader& reader)
{
    const auto instanceId = reader.value<uint64_t>();
    const auto instance = m_objects.get<GfxInstance>(instanceId);
    const auto capacity = reader.value<uint32_t>();
    std::vector<uint64_t> ids(capacity);
    reader.bytes(ids.data(), sizeof(uint64_t) * capacity);

    uint32_t count = 0;
    GfxResult result = gfxInstanceEnumerateAdapters(instance, &count, nullptr);
    if (result == GFX_RESULT_SUCCESS && capacity > 0) {
        count = std::min(count, capacity);
        std::vector<GfxAdapter> adapters(count);
        result = gfxInstanceEnumerateAdapters(instance, &count, adapters.data());
        for (uint32_t i = 0; i < count; ++i) {
            m_objects.put(ids[i], instanceId, adapters[i]);
        }
    }
    reply(result, [&](Writer& writer) { writer.value(count); });
}

void Server::createSwapchain(Reader& reader)
{
    const auto deviceId = reader.value<uint64_t>();
    const auto device = m_objects.get<GfxDevice>(deviceId);
    const auto id = reader.value<uint64_t>();
    const auto extent = reader.value<GfxExtent2D>();
    const auto format = reader.value<GfxFormat>();
    const auto usage = reader.value<GfxTextureUsageFlags>();
    const auto encoding = reader.value<FrameEncoding>();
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

    swapchain.bytesPerRow = frameBytesPerRow(extent.width, format);
    swapchain.encoder = createFrameEncoder(encoding, { extent.width, extent.height, swapchain.bytesPerRow, format });
    if (!swapchain.encoder) {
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
        sendReply(present.request, GFX_RESULT_ERROR_OUT_OF_DATE, [](Writer&) {});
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

void Server::acquire(Reader& reader)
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

void Server::present(Reader& reader)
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
    if (swapchain.presents.size() == PRESENTS_IN_FLIGHT) {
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
    swapchain.nextReadback = (slot + 1) % PRESENTS_IN_FLIGHT;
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
    std::span<const uint8_t> encoded;
    if (result == GFX_RESULT_SUCCESS) {
        encoded = swapchain.encoder->encode(static_cast<const uint8_t*>(pixels));
        gfxBufferUnmap(readback.buffer);
    }
    sendReply(present.request, result, [&](Writer& writer) { writer.bytes(encoded.data(), encoded.size()); });
}

bool Server::dispatch(Command command, Reader& reader)
{
    switch (command) {
    case Command::CreateInstance:
        createInstance(reader);
        return true;
    case Command::InstanceDestroy:
        destroy<GfxInstance>(reader.value<uint64_t>());
        return true;
    case Command::InstanceRequestAdapter: {
        const auto instanceId = reader.value<uint64_t>();
        const auto id = reader.value<uint64_t>();
        GfxAdapterDescriptor descriptor{};
        const GfxAdapterDescriptor* decoded = nullptr;
        if (!decode(reader, descriptor, decoded)) {
            reply(GFX_RESULT_ERROR_INVALID_ARGUMENT);
            return true;
        }
        GfxAdapter adapter = nullptr;
        const GfxResult result = gfxInstanceRequestAdapter(m_objects.get<GfxInstance>(instanceId), decoded, &adapter);
        if (result == GFX_RESULT_SUCCESS) {
            m_objects.put(id, instanceId, adapter);
        }
        reply(result);
        return true;
    }
    case Command::InstanceEnumerateAdapters:
        enumerateAdapters(reader);
        return true;

    case Command::AdapterCreateDevice:
        createDevice(reader);
        return true;
    case Command::AdapterGetInfo: {
        GfxAdapterInfo info{};
        const GfxResult result = gfxAdapterGetInfo(object<GfxAdapter>(reader), &info);
        reply(result, [&](Writer& writer) {
            writer.string(info.name);
            writer.string(info.driverDescription);
            writer.value(info.vendorID);
            writer.value(info.deviceID);
            writer.value(info.adapterType);
            writer.value(info.backend);
        });
        return true;
    }
    case Command::AdapterGetLimits: {
        GfxDeviceLimits limits{};
        const GfxResult result = gfxAdapterGetLimits(object<GfxAdapter>(reader), &limits);
        reply(result, [&](Writer& writer) { writer.value(limits); });
        return true;
    }
    case Command::AdapterEnumerateQueueFamilies: {
        const auto adapter = object<GfxAdapter>(reader);
        uint32_t count = 0;
        GfxResult result = gfxAdapterEnumerateQueueFamilies(adapter, &count, nullptr);
        std::vector<GfxQueueFamilyProperties> families(count);
        if (result == GFX_RESULT_SUCCESS) {
            result = gfxAdapterEnumerateQueueFamilies(adapter, &count, families.data());
        }
        reply(result, [&](Writer& writer) {
            writer.value(count);
            writer.bytes(families.data(), sizeof(GfxQueueFamilyProperties) * count);
        });
        return true;
    }
    case Command::AdapterEnumerateExtensions: {
        const auto adapter = object<GfxAdapter>(reader);
        uint32_t count = 0;
        GfxResult result = gfxAdapterEnumerateExtensions(adapter, &count, nullptr);
        std::vector<const char*> names(count);
        if (result == GFX_RESULT_SUCCESS) {
            result = gfxAdapterEnumerateExtensions(adapter, &count, names.data());
        }
        reply(result, [&](Writer& writer) {
            writer.value(count);
            for (uint32_t i = 0; i < count; ++i) {
                writer.string(names[i]);
            }
        });
        return true;
    }

    case Command::DeviceDestroy:
        destroy<GfxDevice>(reader.value<uint64_t>());
        return true;
    case Command::DeviceGetQueue:
    case Command::DeviceGetQueueByIndex: {
        const auto deviceId = reader.value<uint64_t>();
        const auto device = m_objects.get<GfxDevice>(deviceId);
        const auto id = reader.value<uint64_t>();
        GfxQueue queue = nullptr;
        GfxResult result = GFX_RESULT_SUCCESS;
        if (command == Command::DeviceGetQueue) {
            result = gfxDeviceGetQueue(device, &queue);
        } else {
            const auto family = reader.value<uint32_t>();
            const auto index = reader.value<uint32_t>();
            result = gfxDeviceGetQueueByIndex(device, family, index, &queue);
        }
        GfxQueueInfo info{};
        if (result == GFX_RESULT_SUCCESS) {
            m_objects.put(id, deviceId, queue);
            result = gfxQueueGetInfo(queue, &info);
        }
        reply(result, [&](Writer& writer) { writer.value(info); });
        return true;
    }
    case Command::DeviceWaitIdle:
        reply(gfxDeviceWaitIdle(object<GfxDevice>(reader)));
        return true;
    case Command::DeviceGetLimits: {
        GfxDeviceLimits limits{};
        const GfxResult result = gfxDeviceGetLimits(object<GfxDevice>(reader), &limits);
        reply(result, [&](Writer& writer) { writer.value(limits); });
        return true;
    }
    case Command::DeviceSupportsShaderFormat: {
        const auto device = object<GfxDevice>(reader);
        const auto format = reader.value<GfxShaderSourceType>();
        bool supported = false;
        const GfxResult result = gfxDeviceSupportsShaderFormat(device, format, &supported);
        reply(result, [&](Writer& writer) { writer.value(supported); });
        return true;
    }
    case Command::DeviceSupportsFormat: {
        const auto device = object<GfxDevice>(reader);
        const auto format = reader.value<GfxFormat>();
        bool supported = false;
        const GfxResult result = gfxDeviceSupportsFormat(device, format, &supported);
        reply(result, [&](Writer& writer) { writer.value(supported); });
        return true;
    }

    case Command::QueueSubmit: {
        const auto queue = object<GfxQueue>(reader);
        GfxSubmitDescriptor descriptor{};
        const GfxSubmitDescriptor* decoded = nullptr;
        if (decode(reader, descriptor, decoded)) {
            check(gfxQueueSubmit(queue, decoded));
        }
        return true;
    }
    case Command::QueueWriteBuffer: {
        const auto queue = object<GfxQueue>(reader);
        const auto buffer = object<GfxBuffer>(reader);
        const auto offset = reader.value<uint64_t>();
        const auto size = reader.value<uint64_t>();
        const uint8_t* data = reader.value<bool>() ? reader.view(size) : nullptr;
        if (reader.ok()) {
            check(gfxQueueWriteBuffer(queue, buffer, offset, data, size));
        }
        return true;
    }
    case Command::QueueWriteTexture: {
        const auto queue = object<GfxQueue>(reader);
        GfxWriteTextureDescriptor descriptor{};
        const GfxWriteTextureDescriptor* decoded = nullptr;
        if (!decode(reader, descriptor, decoded)) {
            return true;
        }
        const auto size = reader.value<uint64_t>();
        const uint8_t* data = reader.value<bool>() ? reader.view(size) : nullptr;
        if (reader.ok()) {
            check(gfxQueueWriteTexture(queue, decoded, data, size));
        }
        return true;
    }
    case Command::QueueWaitIdle:
        reply(gfxQueueWaitIdle(object<GfxQueue>(reader)));
        return true;

    case Command::DeviceCreateSwapchain:
        createSwapchain(reader);
        return true;
    case Command::SwapchainDestroy: {
        const auto id = reader.value<uint64_t>();
        m_objects.erase(id);
        releaseSwapchain(id);
        return true;
    }
    case Command::SwapchainAcquireNextImage:
        acquire(reader);
        return true;
    case Command::SwapchainPresent:
        present(reader);
        return true;

    case Command::DeviceCreateBuffer:
        create(reader, gfxDeviceCreateBuffer);
        return true;
    case Command::BufferDestroy: {
        const auto id = reader.value<uint64_t>();
        m_mappings.erase(id);
        destroy<GfxBuffer>(id);
        return true;
    }
    case Command::BufferMap: {
        const auto id = reader.value<uint64_t>();
        const auto offset = reader.value<uint64_t>();
        const auto size = reader.value<uint64_t>();
        void* data = nullptr;
        const GfxResult result = gfxBufferMap(m_objects.get<GfxBuffer>(id), offset, size, &data);
        if (result == GFX_RESULT_SUCCESS) {
            m_mappings[id] = { static_cast<uint8_t*>(data), offset, size };
        }
        reply(result, [&](Writer& writer) { writer.bytes(data, size); });
        return true;
    }
    case Command::BufferUnmap: {
        const auto id = reader.value<uint64_t>();
        const auto size = reader.value<uint64_t>();
        const uint8_t* data = reader.view(size);
        const auto it = m_mappings.find(id);
        if (reader.ok() && it != m_mappings.end()) {
            std::memcpy(it->second.data, data, std::min(size, it->second.size));
            m_mappings.erase(it);
        }
        check(gfxBufferUnmap(m_objects.get<GfxBuffer>(id)));
        return true;
    }
    case Command::BufferFlushMappedRange: {
        const auto id = reader.value<uint64_t>();
        const auto offset = reader.value<uint64_t>();
        const auto size = reader.value<uint64_t>();
        const uint8_t* data = reader.view(size);
        const auto it = m_mappings.find(id);
        if (!reader.ok() || it == m_mappings.end() || offset < it->second.offset || offset - it->second.offset + size > it->second.size) {
            check(GFX_RESULT_ERROR_INVALID_ARGUMENT);
            return true;
        }
        std::memcpy(it->second.data + (offset - it->second.offset), data, size);
        check(gfxBufferFlushMappedRange(m_objects.get<GfxBuffer>(id), offset, size));
        return true;
    }
    case Command::BufferInvalidateMappedRange: {
        const auto id = reader.value<uint64_t>();
        const auto offset = reader.value<uint64_t>();
        const auto size = reader.value<uint64_t>();
        const auto it = m_mappings.find(id);
        if (it == m_mappings.end() || offset < it->second.offset || offset - it->second.offset + size > it->second.size) {
            reply(GFX_RESULT_ERROR_INVALID_ARGUMENT);
            return true;
        }
        const GfxResult result = gfxBufferInvalidateMappedRange(m_objects.get<GfxBuffer>(id), offset, size);
        reply(result, [&](Writer& writer) { writer.bytes(it->second.data + (offset - it->second.offset), size); });
        return true;
    }

    case Command::DeviceCreateTexture:
        create(reader, gfxDeviceCreateTexture);
        return true;
    case Command::TextureDestroy:
        destroy<GfxTexture>(reader.value<uint64_t>());
        return true;
    case Command::TextureGetLayout: {
        GfxTextureLayout layout = GFX_TEXTURE_LAYOUT_UNDEFINED;
        const GfxResult result = gfxTextureGetLayout(object<GfxTexture>(reader), &layout);
        reply(result, [&](Writer& writer) { writer.value(layout); });
        return true;
    }
    case Command::TextureCreateView:
        create(reader, gfxTextureCreateView);
        return true;
    case Command::TextureViewDestroy:
        destroy<GfxTextureView>(reader.value<uint64_t>());
        return true;

    case Command::DeviceCreateSampler:
        create(reader, gfxDeviceCreateSampler);
        return true;
    case Command::SamplerDestroy:
        destroy<GfxSampler>(reader.value<uint64_t>());
        return true;
    case Command::DeviceCreateShader:
        create(reader, gfxDeviceCreateShader);
        return true;
    case Command::ShaderDestroy:
        destroy<GfxShader>(reader.value<uint64_t>());
        return true;
    case Command::DeviceCreateBindGroupLayout:
        create(reader, gfxDeviceCreateBindGroupLayout);
        return true;
    case Command::BindGroupLayoutDestroy:
        destroy<GfxBindGroupLayout>(reader.value<uint64_t>());
        return true;
    case Command::DeviceCreateBindGroup:
        create(reader, gfxDeviceCreateBindGroup);
        return true;
    case Command::BindGroupDestroy:
        destroy<GfxBindGroup>(reader.value<uint64_t>());
        return true;
    case Command::DeviceCreateRenderPipeline:
        create(reader, gfxDeviceCreateRenderPipeline);
        return true;
    case Command::RenderPipelineDestroy:
        destroy<GfxRenderPipeline>(reader.value<uint64_t>());
        return true;
    case Command::DeviceCreateComputePipeline:
        create(reader, gfxDeviceCreateComputePipeline);
        return true;
    case Command::ComputePipelineDestroy:
        destroy<GfxComputePipeline>(reader.value<uint64_t>());
        return true;
    case Command::DeviceCreateRenderPass:
        create(reader, gfxDeviceCreateRenderPass);
        return true;
    case Command::RenderPassDestroy:
        destroy<GfxRenderPass>(reader.value<uint64_t>());
        return true;
    case Command::DeviceCreateFramebuffer:
        create(reader, gfxDeviceCreateFramebuffer);
        return true;
    case Command::FramebufferDestroy:
        destroy<GfxFramebuffer>(reader.value<uint64_t>());
        return true;

    case Command::DeviceCreateCommandEncoder:
        create(reader, gfxDeviceCreateCommandEncoder);
        return true;
    case Command::DeviceCreateRenderBundleCommandEncoder:
        create(reader, gfxDeviceCreateRenderBundleCommandEncoder);
        return true;
    case Command::CommandEncoderDestroy:
        destroy<GfxCommandEncoder>(reader.value<uint64_t>());
        return true;
    case Command::CommandEncoderBeginRenderPass:
        create(reader, gfxCommandEncoderBeginRenderPass);
        return true;
    case Command::CommandEncoderBeginComputePass:
        create(reader, gfxCommandEncoderBeginComputePass);
        return true;
    case Command::CommandEncoderCopyBufferToBuffer:
        record(reader, gfxCommandEncoderCopyBufferToBuffer);
        return true;
    case Command::CommandEncoderCopyBufferToTexture:
        record(reader, gfxCommandEncoderCopyBufferToTexture);
        return true;
    case Command::CommandEncoderCopyTextureToBuffer:
        record(reader, gfxCommandEncoderCopyTextureToBuffer);
        return true;
    case Command::CommandEncoderCopyTextureToTexture:
        record(reader, gfxCommandEncoderCopyTextureToTexture);
        return true;
    case Command::CommandEncoderBlitTextureToTexture:
        record(reader, gfxCommandEncoderBlitTextureToTexture);
        return true;
    case Command::CommandEncoderPipelineBarrier:
        record(reader, gfxCommandEncoderPipelineBarrier);
        return true;
    case Command::CommandEncoderGenerateMipmaps: {
        const auto encoder = object<GfxCommandEncoder>(reader);
        check(gfxCommandEncoderGenerateMipmaps(encoder, object<GfxTexture>(reader)));
        return true;
    }
    case Command::CommandEncoderGenerateMipmapsRange: {
        const auto encoder = object<GfxCommandEncoder>(reader);
        const auto texture = object<GfxTexture>(reader);
        const auto baseMipLevel = reader.value<uint32_t>();
        const auto levelCount = reader.value<uint32_t>();
        check(gfxCommandEncoderGenerateMipmapsRange(encoder, texture, baseMipLevel, levelCount));
        return true;
    }
    case Command::CommandEncoderWriteTimestamp: {
        const auto encoder = object<GfxCommandEncoder>(reader);
        const auto querySet = object<GfxQuerySet>(reader);
        check(gfxCommandEncoderWriteTimestamp(encoder, querySet, reader.value<uint32_t>()));
        return true;
    }
    case Command::CommandEncoderResetQuerySet: {
        const auto encoder = object<GfxCommandEncoder>(reader);
        const auto querySet = object<GfxQuerySet>(reader);
        const auto firstQuery = reader.value<uint32_t>();
        const auto queryCount = reader.value<uint32_t>();
        check(gfxCommandEncoderResetQuerySet(encoder, querySet, firstQuery, queryCount));
        return true;
    }
    case Command::CommandEncoderResolveQuerySet: {
        const auto encoder = object<GfxCommandEncoder>(reader);
        const auto querySet = object<GfxQuerySet>(reader);
        const auto firstQuery = reader.value<uint32_t>();
        const auto queryCount = reader.value<uint32_t>();
        const auto buffer = object<GfxBuffer>(reader);
        const auto offset = reader.value<uint64_t>();
        check(gfxCommandEncoderResolveQuerySet(encoder, querySet, firstQuery, queryCount, buffer, offset));
        return true;
    }
    case Command::CommandEncoderEnd:
        check(gfxCommandEncoderEnd(object<GfxCommandEncoder>(reader)));
        return true;
    case Command::CommandEncoderBegin:
        check(gfxCommandEncoderBegin(object<GfxCommandEncoder>(reader)));
        return true;

    case Command::RenderPassEncoderSetPipeline: {
        const auto pass = object<GfxRenderPassEncoder>(reader);
        check(gfxRenderPassEncoderSetPipeline(pass, object<GfxRenderPipeline>(reader)));
        return true;
    }
    case Command::RenderPassEncoderSetBindGroup:
    case Command::ComputePassEncoderSetBindGroup: {
        const auto id = reader.value<uint64_t>();
        const auto index = reader.value<uint32_t>();
        const auto bindGroup = object<GfxBindGroup>(reader);
        const uint32_t* offsets = nullptr;
        uint32_t offsetCount = reader.value<uint32_t>();
        Decoder(reader, m_arena, m_objects).values(offsets, offsetCount);
        if (command == Command::RenderPassEncoderSetBindGroup) {
            check(gfxRenderPassEncoderSetBindGroup(m_objects.get<GfxRenderPassEncoder>(id), index, bindGroup, offsets, offsetCount));
        } else {
            check(gfxComputePassEncoderSetBindGroup(m_objects.get<GfxComputePassEncoder>(id), index, bindGroup, offsets, offsetCount));
        }
        return true;
    }
    case Command::RenderPassEncoderSetVertexBuffer: {
        const auto pass = object<GfxRenderPassEncoder>(reader);
        const auto slot = reader.value<uint32_t>();
        const auto buffer = object<GfxBuffer>(reader);
        const auto offset = reader.value<uint64_t>();
        const auto size = reader.value<uint64_t>();
        check(gfxRenderPassEncoderSetVertexBuffer(pass, slot, buffer, offset, size));
        return true;
    }
    case Command::RenderPassEncoderSetIndexBuffer: {
        const auto pass = object<GfxRenderPassEncoder>(reader);
        const auto buffer = object<GfxBuffer>(reader);
        const auto format = reader.value<GfxIndexFormat>();
        const auto offset = reader.value<uint64_t>();
        const auto size = reader.value<uint64_t>();
        check(gfxRenderPassEncoderSetIndexBuffer(pass, buffer, format, offset, size));
        return true;
    }
    case Command::RenderPassEncoderSetViewport: {
        const auto pass = object<GfxRenderPassEncoder>(reader);
        const auto viewport = reader.value<GfxViewport>();
        check(gfxRenderPassEncoderSetViewport(pass, &viewport));
        return true;
    }
    case Command::RenderPassEncoderSetScissorRect: {
        const auto pass = object<GfxRenderPassEncoder>(reader);
        const auto scissor = reader.value<GfxScissorRect>();
        check(gfxRenderPassEncoderSetScissorRect(pass, &scissor));
        return true;
    }
    case Command::RenderPassEncoderSetBlendConstant: {
        const auto pass = object<GfxRenderPassEncoder>(reader);
        const auto color = reader.value<GfxColor>();
        check(gfxRenderPassEncoderSetBlendConstant(pass, &color));
        return true;
    }
    case Command::RenderPassEncoderSetStencilReference: {
        const auto pass = object<GfxRenderPassEncoder>(reader);
        check(gfxRenderPassEncoderSetStencilReference(pass, reader.value<uint32_t>()));
        return true;
    }
    case Command::RenderPassEncoderDraw: {
        const auto pass = object<GfxRenderPassEncoder>(reader);
        const auto vertexCount = reader.value<uint32_t>();
        const auto instanceCount = reader.value<uint32_t>();
        const auto firstVertex = reader.value<uint32_t>();
        const auto firstInstance = reader.value<uint32_t>();
        check(gfxRenderPassEncoderDraw(pass, vertexCount, instanceCount, firstVertex, firstInstance));
        return true;
    }
    case Command::RenderPassEncoderDrawIndexed: {
        const auto pass = object<GfxRenderPassEncoder>(reader);
        const auto indexCount = reader.value<uint32_t>();
        const auto instanceCount = reader.value<uint32_t>();
        const auto firstIndex = reader.value<uint32_t>();
        const auto baseVertex = reader.value<int32_t>();
        const auto firstInstance = reader.value<uint32_t>();
        check(gfxRenderPassEncoderDrawIndexed(pass, indexCount, instanceCount, firstIndex, baseVertex, firstInstance));
        return true;
    }
    case Command::RenderPassEncoderDrawIndirect:
    case Command::RenderPassEncoderDrawIndexedIndirect: {
        const auto pass = object<GfxRenderPassEncoder>(reader);
        const auto buffer = object<GfxBuffer>(reader);
        const auto offset = reader.value<uint64_t>();
        if (command == Command::RenderPassEncoderDrawIndirect) {
            check(gfxRenderPassEncoderDrawIndirect(pass, buffer, offset));
        } else {
            check(gfxRenderPassEncoderDrawIndexedIndirect(pass, buffer, offset));
        }
        return true;
    }
    case Command::RenderPassEncoderBeginOcclusionQuery: {
        const auto pass = object<GfxRenderPassEncoder>(reader);
        const auto querySet = object<GfxQuerySet>(reader);
        check(gfxRenderPassEncoderBeginOcclusionQuery(pass, querySet, reader.value<uint32_t>()));
        return true;
    }
    case Command::RenderPassEncoderEndOcclusionQuery:
        check(gfxRenderPassEncoderEndOcclusionQuery(object<GfxRenderPassEncoder>(reader)));
        return true;
    case Command::RenderPassEncoderEnd:
        destroy<GfxRenderPassEncoder>(reader.value<uint64_t>());
        return true;
    case Command::RenderPassEncoderExecuteBundles: {
        const auto pass = object<GfxRenderPassEncoder>(reader);
        const GfxCommandEncoder* bundles = nullptr;
        uint32_t bundleCount = reader.value<uint32_t>();
        Decoder decoder(reader, m_arena, m_objects);
        decoder.handles(bundles, bundleCount);
        if (decoder.unknown()) {
            check(GFX_RESULT_ERROR_INVALID_ARGUMENT);
        } else if (reader.ok()) {
            check(gfxRenderPassEncoderExecuteBundles(pass, bundles, bundleCount));
        }
        return true;
    }

    case Command::ComputePassEncoderSetPipeline: {
        const auto pass = object<GfxComputePassEncoder>(reader);
        check(gfxComputePassEncoderSetPipeline(pass, object<GfxComputePipeline>(reader)));
        return true;
    }
    case Command::ComputePassEncoderDispatch: {
        const auto pass = object<GfxComputePassEncoder>(reader);
        const auto x = reader.value<uint32_t>();
        const auto y = reader.value<uint32_t>();
        const auto z = reader.value<uint32_t>();
        check(gfxComputePassEncoderDispatch(pass, x, y, z));
        return true;
    }
    case Command::ComputePassEncoderDispatchIndirect: {
        const auto pass = object<GfxComputePassEncoder>(reader);
        const auto buffer = object<GfxBuffer>(reader);
        check(gfxComputePassEncoderDispatchIndirect(pass, buffer, reader.value<uint64_t>()));
        return true;
    }
    case Command::ComputePassEncoderEnd:
        destroy<GfxComputePassEncoder>(reader.value<uint64_t>());
        return true;

    case Command::DeviceCreateFence:
        create(reader, gfxDeviceCreateFence);
        return true;
    case Command::FenceDestroy:
        destroy<GfxFence>(reader.value<uint64_t>());
        return true;
    case Command::FenceGetStatus: {
        bool signaled = false;
        const GfxResult result = gfxFenceGetStatus(object<GfxFence>(reader), &signaled);
        reply(result, [&](Writer& writer) { writer.value(signaled); });
        return true;
    }
    case Command::FenceWait: {
        const auto fence = object<GfxFence>(reader);
        const auto timeout = reader.value<uint64_t>();
        wait([fence] { return gfxFenceWait(fence, 0); }, timeout);
        return true;
    }
    case Command::FenceReset:
        check(gfxFenceReset(object<GfxFence>(reader)));
        return true;

    case Command::DeviceCreateSemaphore:
        create(reader, gfxDeviceCreateSemaphore);
        return true;
    case Command::SemaphoreDestroy:
        destroy<GfxSemaphore>(reader.value<uint64_t>());
        return true;
    case Command::SemaphoreSignal: {
        const auto semaphore = object<GfxSemaphore>(reader);
        check(gfxSemaphoreSignal(semaphore, reader.value<uint64_t>()));
        return true;
    }
    case Command::SemaphoreWait: {
        const auto semaphore = object<GfxSemaphore>(reader);
        const auto value = reader.value<uint64_t>();
        const auto timeout = reader.value<uint64_t>();
        wait([semaphore, value] { return gfxSemaphoreWait(semaphore, value, 0); }, timeout);
        return true;
    }
    case Command::SemaphoreGetValue: {
        uint64_t value = 0;
        const GfxResult result = gfxSemaphoreGetValue(object<GfxSemaphore>(reader), &value);
        reply(result, [&](Writer& writer) { writer.value(value); });
        return true;
    }

    case Command::DeviceCreateQuerySet:
        create(reader, gfxDeviceCreateQuerySet);
        return true;
    case Command::QuerySetDestroy:
        destroy<GfxQuerySet>(reader.value<uint64_t>());
        return true;
    }
    return false;
}

GfxResult serve(GfxBackend backend, const std::string& address)
{
    auto listener = openListener(address);
    if (!listener) {
        common::Logger::instance().logError("remote server: cannot listen on {}", address);
        return GFX_RESULT_ERROR_UNKNOWN;
    }
    common::Logger::instance().logInfo("remote server: listening on {}", address);
    while (auto transport = listener->accept()) {
        common::Logger::instance().logInfo("remote server: a client connected");
        std::thread([transport = std::move(transport), backend]() mutable {
            Server(std::move(transport), backend).run();
            common::Logger::instance().logInfo("remote server: a client disconnected");
        }).detach();
    }
    common::Logger::instance().logError("remote server: accepting failed");
    return GFX_RESULT_ERROR_UNKNOWN;
}

} // namespace gfx::backend::remote
