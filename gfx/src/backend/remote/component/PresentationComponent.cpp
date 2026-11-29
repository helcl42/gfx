#include "PresentationComponent.h"

#include "backend/remote/client/Calls.h"
#include "backend/remote/client/Presenter.h"
#include "backend/remote/codec/FrameCodec.h"
#include "validator/Validations.h"

#include "common/Logger.h"

#include <chrono>
#include <cstdlib>
#include <memory>

namespace gfx::backend::remote::component {

namespace {

    // GFX_REMOTE_STATS logs the presents of each second
    void count(client::Swapchain& swapchain, std::chrono::steady_clock::duration blocked, uint32_t frames, uint64_t encodedBytes)
    {
        static const bool enabled = std::getenv("GFX_REMOTE_STATS") != nullptr;
        if (!enabled) {
            return;
        }
        client::PresentStatistics& statistics = swapchain.statistics;
        ++statistics.presents;
        statistics.frames += frames;
        statistics.frameBytes += uint64_t{ frames } * swapchain.frame.size();
        statistics.encodedBytes += encodedBytes;
        statistics.blocked += blocked;

        const auto now = std::chrono::steady_clock::now();
        const double seconds = std::chrono::duration<double>(now - statistics.start).count();
        if (seconds < 1.0 || statistics.frames == 0) {
            return;
        }
        const client::Traffic traffic = swapchain.connection.traffic();
        const double presents = statistics.presents;
        common::Logger::instance().logInfo("remote: {:.1f} fps, present blocks {:.1f} ms, down {:.2f} MB/s (frames encoded to {:.1f}%), up {:.2f} MB/s, {:.1f} calls per frame",
            statistics.frames / seconds,
            std::chrono::duration<double, std::milli>(statistics.blocked).count() / presents,
            (traffic.received - statistics.traffic.received) / seconds / 1e6,
            100.0 * statistics.encodedBytes / statistics.frameBytes,
            (traffic.sent - statistics.traffic.sent) / seconds / 1e6,
            (traffic.calls - statistics.traffic.calls) / presents);
        statistics = { now, traffic };
    }

    // Takes the oldest frame on its way into the swapchain's copy of the window
    GfxResult receiveFrame(client::Swapchain& swapchain, uint64_t& encodedBytes)
    {
        const uint32_t request = swapchain.presents.front();
        swapchain.presents.pop_front();
        return swapchain.connection.collect(request, [&](protocol::Reader& reader) {
            const size_t size = reader.remaining();
            const uint8_t* encoded = reader.view(size);
            if (!swapchain.decoder->decode(encoded, size, swapchain.frame.data())) {
                reader.fail();
                return;
            }
            encodedBytes += size;
        });
    }

} // namespace

// Instance functions
GfxResult PresentationComponent::instanceCreateSurface(GfxInstance instance, const GfxSurfaceDescriptor* descriptor, GfxSurface* outSurface) const
{
    GfxResult validationResult = gfx::validator::validateInstanceCreateSurface(m_facts, instance, descriptor, outSurface);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    auto* object = client::toObject<client::Instance>(instance);
    if (!object->presenter) {
        object->presenter = client::Presenter::create(m_facts.isInstanceExtensionEnabled(instance, GFX_INSTANCE_EXTENSION_DEBUG));
        if (!object->presenter) {
            return GFX_RESULT_ERROR_BACKEND_NOT_LOADED;
        }
    }
    GfxSurface local = nullptr;
    const GfxResult result = gfxInstanceCreateSurface(object->presenter->instance(), descriptor, &local);
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    *outSurface = client::toHandle<GfxSurface>(new client::Surface(object->connection, *object->presenter, local));
    return GFX_RESULT_SUCCESS;
}

// Surface functions
GfxResult PresentationComponent::surfaceDestroy(GfxSurface surface) const
{
    GfxResult validationResult = gfx::validator::validateSurfaceDestroy(surface);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    auto* object = client::toObject<client::Surface>(surface);
    const GfxResult result = gfxSurfaceDestroy(object->local);
    delete object;
    return result;
}

GfxResult PresentationComponent::surfaceGetInfo(GfxSurface surface, GfxAdapter, GfxSurfaceInfo* outInfo) const
{
    GfxResult validationResult = gfx::validator::validateSurfaceGetInfo(surface, outInfo);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    auto* object = client::toObject<client::Surface>(surface);
    return gfxSurfaceGetInfo(object->local, object->presenter.adapter(), outInfo);
}

GfxResult PresentationComponent::surfaceEnumerateSupportedFormats(GfxSurface surface, GfxAdapter, uint32_t* formatCount, GfxFormat* formats) const
{
    GfxResult validationResult = gfx::validator::validateSurfaceEnumerateSupportedFormats(surface, formatCount);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    auto* object = client::toObject<client::Surface>(surface);
    return gfxSurfaceEnumerateSupportedFormats(object->local, object->presenter.adapter(), formatCount, formats);
}

GfxResult PresentationComponent::surfaceEnumerateSupportedPresentModes(GfxSurface surface, GfxAdapter, uint32_t* presentModeCount, GfxPresentMode* presentModes) const
{
    GfxResult validationResult = gfx::validator::validateSurfaceEnumerateSupportedPresentModes(surface, presentModeCount);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    auto* object = client::toObject<client::Surface>(surface);
    return gfxSurfaceEnumerateSupportedPresentModes(object->local, object->presenter.adapter(), presentModeCount, presentModes);
}

// Swapchain functions
GfxResult PresentationComponent::deviceCreateSwapchain(GfxDevice device, const GfxSwapchainDescriptor* descriptor, GfxSwapchain* outSwapchain) const
{
    GfxResult validationResult = gfx::validator::validateDeviceCreateSwapchain(m_facts, device, descriptor, outSwapchain);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    auto* object = client::toObject<client::Device>(device);
    auto* surface = client::toObject<client::Surface>(descriptor->surface);
    auto swapchain = std::make_unique<client::Swapchain>(object->connection);
    swapchain->display = client::Display::create(surface->presenter, surface->local, *descriptor);
    if (!swapchain->display) {
        return GFX_RESULT_ERROR_UNKNOWN;
    }

    codec::FrameEncoding encoding{};
    if (!codec::parseFrameEncoding(std::getenv("GFX_REMOTE_ENCODING"), encoding)) {
        common::Logger::instance().logError("remote: this build has no frame encoding called {}", std::getenv("GFX_REMOTE_ENCODING"));
        return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
    }
    swapchain->frameBytesPerRow = codec::frameBytesPerRow(descriptor->extent.width, descriptor->format);
    swapchain->decoder = codec::createFrameDecoder(encoding, { descriptor->extent.width, descriptor->extent.height, swapchain->frameBytesPerRow, descriptor->format });
    if (!swapchain->decoder) {
        common::Logger::instance().logError("remote: the frame encoding cannot carry the swapchain's format");
        return GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED;
    }
    swapchain->frame.resize(size_t{ swapchain->frameBytesPerRow } * descriptor->extent.height);

    const uint32_t imageCount = swapchain->display->info().imageCount;
    swapchain->info = {
        .extent = descriptor->extent,
        .format = descriptor->format,
        .imageCount = imageCount,
        .presentMode = descriptor->presentMode,
    };
    swapchain->imageIndex = imageCount - 1;
    swapchain->statistics = { std::chrono::steady_clock::now(), object->connection.traffic() };
    for (uint32_t i = 0; i < imageCount; ++i) {
        swapchain->views.push_back(std::make_unique<client::Object>(object->connection));
    }
    const GfxResult result = object->connection.post(protocol::Command::DeviceCreateSwapchain, [&](protocol::Writer& writer) {
        writer.value(object->id);
        writer.value(swapchain->id);
        writer.value(descriptor->extent);
        writer.value(descriptor->format);
        writer.value(descriptor->usage);
        writer.value(encoding);
        writer.value(imageCount);
        for (const auto& view : swapchain->views) {
            writer.value(view->id);
        }
    });
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    *outSwapchain = client::toHandle<GfxSwapchain>(swapchain.release());
    return GFX_RESULT_SUCCESS;
}

GfxResult PresentationComponent::swapchainDestroy(GfxSwapchain swapchain) const
{
    GfxResult validationResult = gfx::validator::validateSwapchainDestroy(swapchain);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    auto* object = client::toObject<client::Swapchain>(swapchain);
    for (const uint32_t request : object->presents) {
        object->connection.forget(request);
    }
    object->display.reset();
    return client::destroy(protocol::Command::SwapchainDestroy, swapchain);
}

GfxResult PresentationComponent::swapchainGetInfo(GfxSwapchain swapchain, GfxSwapchainInfo* outInfo) const
{
    GfxResult validationResult = gfx::validator::validateSwapchainGetInfo(swapchain, outInfo);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    *outInfo = client::toObject<client::Swapchain>(swapchain)->info;
    return GFX_RESULT_SUCCESS;
}

GfxResult PresentationComponent::swapchainAcquireNextImage(GfxSwapchain swapchain, uint64_t, GfxSemaphore imageAvailableSemaphore, GfxFence fence, uint32_t* outImageIndex) const
{
    GfxResult validationResult = gfx::validator::validateSwapchainAcquireNextImage(swapchain, outImageIndex);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    auto* object = client::toObject<client::Swapchain>(swapchain);
    const GfxResult result = client::send(protocol::Command::SwapchainAcquireNextImage, swapchain, client::objectId(imageAvailableSemaphore), client::objectId(fence));
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    object->imageIndex = (object->imageIndex + 1) % object->info.imageCount;
    *outImageIndex = object->imageIndex;
    return GFX_RESULT_SUCCESS;
}

GfxResult PresentationComponent::swapchainGetTextureView(GfxSwapchain swapchain, uint32_t imageIndex, GfxTextureView* outView) const
{
    GfxResult validationResult = gfx::validator::validateSwapchainGetTextureView(swapchain, outView);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    auto* object = client::toObject<client::Swapchain>(swapchain);
    if (imageIndex >= object->views.size()) {
        return GFX_RESULT_ERROR_INVALID_ARGUMENT;
    }
    *outView = client::toHandle<GfxTextureView>(object->views[imageIndex].get());
    return GFX_RESULT_SUCCESS;
}

GfxResult PresentationComponent::swapchainGetCurrentTextureView(GfxSwapchain swapchain, GfxTextureView* outView) const
{
    GfxResult validationResult = gfx::validator::validateSwapchainGetCurrentTextureView(swapchain, outView);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    return swapchainGetTextureView(swapchain, client::toObject<client::Swapchain>(swapchain)->imageIndex, outView);
}

// The frame of a present comes back while the app renders the next ones; each present shows the newest frame
// that has arrived, and waits only when PRESENTS_IN_FLIGHT are on their way. A synchronous connection waits for its own
GfxResult PresentationComponent::swapchainPresent(GfxSwapchain swapchain, const GfxPresentDescriptor* presentDescriptor) const
{
    GfxResult validationResult = gfx::validator::validateSwapchainPresent(swapchain, presentDescriptor);
    if (validationResult != GFX_RESULT_SUCCESS) {
        return validationResult;
    }

    auto* object = client::toObject<client::Swapchain>(swapchain);
    const auto start = std::chrono::steady_clock::now();
    uint32_t frames = 0;
    uint64_t encodedBytes = 0;
    GfxResult result = GFX_RESULT_SUCCESS;
    while (result == GFX_RESULT_SUCCESS && object->presents.size() >= protocol::PRESENTS_IN_FLIGHT) {
        result = receiveFrame(*object, encodedBytes);
        ++frames;
    }
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    const auto blocked = std::chrono::steady_clock::now() - start;

    object->presents.push_back(object->connection.request(protocol::Command::SwapchainPresent, [&](protocol::Writer& writer) {
        writer.value(object->id);
        writer.value(object->imageIndex);
        client::writeHandles(writer, presentDescriptor ? presentDescriptor->waitSemaphores : nullptr, presentDescriptor ? presentDescriptor->waitSemaphoreCount : 0);
    }));
    const bool waitForOwn = object->connection.synchronous();
    while (result == GFX_RESULT_SUCCESS && !object->presents.empty() && (waitForOwn || object->connection.arrived(object->presents.front()))) {
        result = receiveFrame(*object, encodedBytes);
        ++frames;
    }
    if (result != GFX_RESULT_SUCCESS) {
        return result;
    }
    count(*object, waitForOwn ? std::chrono::steady_clock::now() - start : blocked, frames, encodedBytes);
    return frames > 0 ? object->display->show(object->frame.data(), object->frameBytesPerRow) : GFX_RESULT_SUCCESS;
}

} // namespace gfx::backend::remote::component
