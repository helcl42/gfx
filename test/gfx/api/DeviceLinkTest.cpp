#include "CommonTest.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace {

struct Endpoint {
    GfxInstance instance{};
    GfxAdapter adapter{};
    GfxDevice device{};
    GfxQueue queue{};
};

// The source device's backend, then the destination device's
using BackendPair = std::tuple<GfxBackend, GfxBackend>;

class GfxDeviceLinkTest : public testing::TestWithParam<BackendPair> {
protected:
    void SetUp() override
    {
        const auto [sourceBackend, destinationBackend] = GetParam();
        if (!open(sourceBackend, source) || !open(destinationBackend, destination)) {
            GTEST_SKIP() << "Backend not available";
        }
    }

    void TearDown() override
    {
        close(destination);
        close(source);
        for (const GfxBackend backend : std::set{ std::get<0>(GetParam()), std::get<1>(GetParam()) }) {
            gfxUnloadBackend(backend);
        }
    }

    static bool open(GfxBackend backend, Endpoint& endpoint)
    {
        if (gfxLoadBackend(backend) != GFX_RESULT_SUCCESS) {
            return false;
        }
        const char* extensions[] = { GFX_INSTANCE_EXTENSION_DEBUG };
        GfxInstanceDescriptor instanceDesc = {};
        instanceDesc.sType = GFX_STRUCTURE_TYPE_INSTANCE_DESCRIPTOR;
        instanceDesc.backend = backend;
        instanceDesc.enabledExtensions = extensions;
        instanceDesc.enabledExtensionCount = 1;
        GfxAdapterDescriptor adapterDesc = {};
        adapterDesc.sType = GFX_STRUCTURE_TYPE_ADAPTER_DESCRIPTOR;
        GfxDeviceDescriptor deviceDesc = {};
        deviceDesc.sType = GFX_STRUCTURE_TYPE_DEVICE_DESCRIPTOR;
        return gfxCreateInstance(&instanceDesc, &endpoint.instance) == GFX_RESULT_SUCCESS
            && gfxInstanceRequestAdapter(endpoint.instance, &adapterDesc, &endpoint.adapter) == GFX_RESULT_SUCCESS
            && gfxAdapterCreateDevice(endpoint.adapter, &deviceDesc, &endpoint.device) == GFX_RESULT_SUCCESS
            && gfxDeviceGetQueue(endpoint.device, &endpoint.queue) == GFX_RESULT_SUCCESS;
    }

    static void close(Endpoint& endpoint)
    {
        if (endpoint.device) {
            gfxDeviceDestroy(endpoint.device);
        }
        if (endpoint.instance) {
            gfxInstanceDestroy(endpoint.instance);
        }
        endpoint = {};
    }

    static GfxBuffer createBuffer(const Endpoint& endpoint, uint64_t size, GfxBufferUsageFlags usage)
    {
        GfxBufferDescriptor desc = {};
        desc.sType = GFX_STRUCTURE_TYPE_BUFFER_DESCRIPTOR;
        desc.size = size;
        desc.usage = usage;
        desc.memoryProperties = (usage & GFX_BUFFER_USAGE_MAP_READ) ? GFX_FLAGS(GFX_MEMORY_PROPERTY_HOST_VISIBLE | GFX_MEMORY_PROPERTY_HOST_COHERENT) : GFX_MEMORY_PROPERTY_DEVICE_LOCAL;
        GfxBuffer buffer = nullptr;
        EXPECT_EQ(gfxDeviceCreateBuffer(endpoint.device, &desc, &buffer), GFX_RESULT_SUCCESS);
        return buffer;
    }

    static GfxTexture createTexture(const Endpoint& endpoint, GfxFormat format, uint32_t size, uint32_t layers, uint32_t levels)
    {
        GfxTextureDescriptor desc = {};
        desc.sType = GFX_STRUCTURE_TYPE_TEXTURE_DESCRIPTOR;
        desc.type = GFX_TEXTURE_TYPE_2D;
        desc.size = { size, size, 1 };
        desc.arrayLayerCount = layers;
        desc.mipLevelCount = levels;
        desc.sampleCount = GFX_SAMPLE_COUNT_1;
        desc.format = format;
        desc.usage = GFX_FLAGS(GFX_TEXTURE_USAGE_COPY_SRC | GFX_TEXTURE_USAGE_COPY_DST);
        GfxTexture texture = nullptr;
        EXPECT_EQ(gfxDeviceCreateTexture(endpoint.device, &desc, &texture), GFX_RESULT_SUCCESS);
        return texture;
    }

    // Records into a fresh encoder, submits it and waits
    template <typename Commands>
    static void run(const Endpoint& endpoint, Commands&& commands)
    {
        GfxCommandEncoderDescriptor encoderDesc = {};
        encoderDesc.sType = GFX_STRUCTURE_TYPE_COMMAND_ENCODER_DESCRIPTOR;
        GfxCommandEncoder encoder = nullptr;
        ASSERT_EQ(gfxDeviceCreateCommandEncoder(endpoint.device, &encoderDesc, &encoder), GFX_RESULT_SUCCESS);
        commands(encoder);
        ASSERT_EQ(gfxCommandEncoderEnd(encoder), GFX_RESULT_SUCCESS);
        waitForSubmit(endpoint, encoder, nullptr);
        gfxCommandEncoderDestroy(encoder);
    }

    static void waitForSubmit(const Endpoint& endpoint, GfxCommandEncoder encoder, const GfxSemaphore* wait)
    {
        GfxFenceDescriptor fenceDesc = {};
        fenceDesc.sType = GFX_STRUCTURE_TYPE_FENCE_DESCRIPTOR;
        GfxFence fence = nullptr;
        ASSERT_EQ(gfxDeviceCreateFence(endpoint.device, &fenceDesc, &fence), GFX_RESULT_SUCCESS);
        const GfxPipelineStageFlags stage = GFX_PIPELINE_STAGE_TRANSFER;
        GfxSubmitDescriptor submitDesc = {};
        submitDesc.sType = GFX_STRUCTURE_TYPE_SUBMIT_DESCRIPTOR;
        submitDesc.commandEncoders = encoder ? &encoder : nullptr;
        submitDesc.commandEncoderCount = encoder ? 1 : 0;
        submitDesc.waitSemaphores = wait;
        submitDesc.waitStages = wait ? &stage : nullptr;
        submitDesc.waitSemaphoreCount = wait ? 1 : 0;
        submitDesc.signalFence = fence;
        ASSERT_EQ(gfxQueueSubmit(endpoint.queue, &submitDesc), GFX_RESULT_SUCCESS);
        ASSERT_EQ(gfxFenceWait(fence, GFX_TIMEOUT_INFINITE), GFX_RESULT_SUCCESS);
        gfxFenceDestroy(fence);
    }

    static std::vector<uint8_t> readBuffer(GfxBuffer buffer, uint64_t size)
    {
        void* mapped = nullptr;
        EXPECT_EQ(gfxBufferMap(buffer, 0, size, &mapped), GFX_RESULT_SUCCESS);
        std::vector<uint8_t> bytes(size);
        if (mapped) {
            std::memcpy(bytes.data(), mapped, size);
            gfxBufferUnmap(buffer);
        }
        return bytes;
    }

    // An RGBA8 texture's rows in the default buffer layout, padded to 256 bytes
    struct Layout {
        struct Row {
            uint64_t offset;
            uint32_t size;
        };
        std::vector<Row> rows;
        uint64_t size{};
    };

    static Layout rgba8Layout(uint32_t size, uint32_t layers, uint32_t levels)
    {
        Layout layout;
        for (uint32_t level = 0; level < levels; ++level) {
            const uint32_t extent = std::max(size >> level, 1u);
            const uint32_t rowPitch = (extent * 4 + 255) / 256 * 256;
            for (uint32_t row = 0; row < extent * layers; ++row) {
                layout.rows.push_back({ layout.size, extent * 4 });
                layout.size += rowPitch;
            }
        }
        return layout;
    }

    static std::vector<uint8_t> pattern(uint64_t size, uint8_t seed)
    {
        std::vector<uint8_t> bytes(size);
        for (size_t i = 0; i < bytes.size(); ++i) {
            bytes[i] = static_cast<uint8_t>(i * 7 + i / 251 + seed);
        }
        return bytes;
    }

    static void expectRows(const Layout& layout, const std::vector<uint8_t>& actual, const std::vector<uint8_t>& expected)
    {
        for (const Layout::Row& row : layout.rows) {
            ASSERT_EQ(std::memcmp(actual.data() + row.offset, expected.data() + row.offset, row.size), 0) << "row at " << row.offset;
        }
    }

    // Fills all levels and layers from bytes in the default layout
    static void upload(const Endpoint& endpoint, GfxTexture texture, uint32_t size, uint32_t layers, uint32_t levels, const std::vector<uint8_t>& bytes)
    {
        GfxBuffer buffer = createBuffer(endpoint, bytes.size(), GFX_FLAGS(GFX_BUFFER_USAGE_COPY_SRC | GFX_BUFFER_USAGE_COPY_DST));
        ASSERT_EQ(gfxQueueWriteBuffer(endpoint.queue, buffer, 0, bytes.data(), bytes.size()), GFX_RESULT_SUCCESS);
        run(endpoint, [&](GfxCommandEncoder encoder) {
            GfxCopyBufferToTextureDescriptor copy = {};
            copy.source = buffer;
            copy.destination = texture;
            copy.extent = { size, size, layers };
            copy.mipLevelCount = levels;
            copy.finalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
            ASSERT_EQ(gfxCommandEncoderCopyBufferToTexture(encoder, &copy), GFX_RESULT_SUCCESS);
        });
        gfxBufferDestroy(buffer);
    }

    static std::vector<uint8_t> download(const Endpoint& endpoint, GfxTexture texture, uint32_t size, uint32_t layers, uint32_t levels, uint64_t byteCount)
    {
        GfxBuffer buffer = createBuffer(endpoint, byteCount, GFX_FLAGS(GFX_BUFFER_USAGE_MAP_READ | GFX_BUFFER_USAGE_COPY_DST));
        run(endpoint, [&](GfxCommandEncoder encoder) {
            GfxCopyTextureToBufferDescriptor copy = {};
            copy.source = texture;
            copy.mipLevelCount = levels;
            copy.destination = buffer;
            copy.extent = { size, size, layers };
            copy.finalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
            ASSERT_EQ(gfxCommandEncoderCopyTextureToBuffer(encoder, &copy), GFX_RESULT_SUCCESS);
        });
        std::vector<uint8_t> bytes = readBuffer(buffer, byteCount);
        gfxBufferDestroy(buffer);
        return bytes;
    }

    static GfxDeviceLinkTransferDescriptor transferSignaling(GfxFence fence)
    {
        GfxDeviceLinkTransferDescriptor transfer = {};
        transfer.sType = GFX_STRUCTURE_TYPE_DEVICE_LINK_TRANSFER_DESCRIPTOR;
        transfer.signalFence = fence;
        return transfer;
    }

    GfxFence createFence(const Endpoint& endpoint)
    {
        GfxFenceDescriptor fenceDesc = {};
        fenceDesc.sType = GFX_STRUCTURE_TYPE_FENCE_DESCRIPTOR;
        GfxFence fence = nullptr;
        EXPECT_EQ(gfxDeviceCreateFence(endpoint.device, &fenceDesc, &fence), GFX_RESULT_SUCCESS);
        return fence;
    }

    Endpoint source;
    Endpoint destination;
};

TEST_P(GfxDeviceLinkTest, TextureToTextureCarriesEveryLevelAndLayer)
{
    constexpr uint32_t kSize = 32;
    constexpr uint32_t kLayers = 2;
    constexpr uint32_t kLevels = 6;
    const Layout layout = rgba8Layout(kSize, kLayers, kLevels);
    const std::vector<uint8_t> pixels = pattern(layout.size, 1);
    GfxTexture sourceTexture = createTexture(source, GFX_FORMAT_R8G8B8A8_UNORM, kSize, kLayers, kLevels);
    GfxTexture destinationTexture = createTexture(destination, GFX_FORMAT_R8G8B8A8_UNORM, kSize, kLayers, kLevels);
    upload(source, sourceTexture, kSize, kLayers, kLevels, pixels);

    GfxTextureToTextureLinkDescriptor linkDesc = {};
    linkDesc.sType = GFX_STRUCTURE_TYPE_TEXTURE_TO_TEXTURE_LINK_DESCRIPTOR;
    linkDesc.copy.source = sourceTexture;
    linkDesc.copy.sourceFinalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
    linkDesc.copy.destination = destinationTexture;
    linkDesc.copy.destinationFinalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
    linkDesc.copy.extent = { kSize, kSize, kLayers };
    linkDesc.copy.mipLevelCount = kLevels;
    linkDesc.sourceDevice = source.device;
    linkDesc.sourceQueue = source.queue;
    linkDesc.destinationDevice = destination.device;
    linkDesc.destinationQueue = destination.queue;
    GfxDeviceLink link = nullptr;
    ASSERT_EQ(gfxCreateTextureToTextureLink(&linkDesc, &link), GFX_RESULT_SUCCESS);

    GfxFence fence = createFence(destination);
    const GfxDeviceLinkTransferDescriptor transfer = transferSignaling(fence);
    ASSERT_EQ(gfxDeviceLinkTransfer(link, &transfer), GFX_RESULT_SUCCESS);
    ASSERT_EQ(gfxFenceWait(fence, GFX_TIMEOUT_INFINITE), GFX_RESULT_SUCCESS);
    expectRows(layout, download(destination, destinationTexture, kSize, kLayers, kLevels, layout.size), pixels);

    EXPECT_EQ(gfxDeviceLinkDestroy(link), GFX_RESULT_SUCCESS);
    gfxFenceDestroy(fence);
    gfxTextureDestroy(destinationTexture);
    gfxTextureDestroy(sourceTexture);
}

TEST_P(GfxDeviceLinkTest, TransferReadsAndWritesTheTexturesItNames)
{
    constexpr uint32_t kSize = 16;
    const Layout layout = rgba8Layout(kSize, 1, 1);
    const std::vector<uint8_t> pixels = pattern(layout.size, 3);
    GfxTexture linkedSource = createTexture(source, GFX_FORMAT_R8G8B8A8_UNORM, kSize, 1, 1);
    GfxTexture linkedDestination = createTexture(destination, GFX_FORMAT_R8G8B8A8_UNORM, kSize, 1, 1);
    GfxTexture namedSource = createTexture(source, GFX_FORMAT_R8G8B8A8_UNORM, kSize, 1, 1);
    GfxTexture namedDestination = createTexture(destination, GFX_FORMAT_R8G8B8A8_UNORM, kSize, 1, 1);
    GfxTexture smaller = createTexture(destination, GFX_FORMAT_R8G8B8A8_UNORM, kSize / 2, 1, 1);
    upload(source, namedSource, kSize, 1, 1, pixels);

    GfxTextureToTextureLinkDescriptor linkDesc = {};
    linkDesc.sType = GFX_STRUCTURE_TYPE_TEXTURE_TO_TEXTURE_LINK_DESCRIPTOR;
    linkDesc.copy.source = linkedSource;
    linkDesc.copy.sourceFinalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
    linkDesc.copy.destination = linkedDestination;
    linkDesc.copy.destinationFinalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
    linkDesc.copy.extent = { kSize, kSize, 1 };
    linkDesc.copy.mipLevelCount = 1;
    linkDesc.sourceDevice = source.device;
    linkDesc.sourceQueue = source.queue;
    linkDesc.destinationDevice = destination.device;
    linkDesc.destinationQueue = destination.queue;
    GfxDeviceLink link = nullptr;
    ASSERT_EQ(gfxCreateTextureToTextureLink(&linkDesc, &link), GFX_RESULT_SUCCESS);
    gfxTextureDestroy(linkedDestination); // untouched by transfers that name others
    gfxTextureDestroy(linkedSource);

    GfxDeviceLinkSourceDescriptor named = {};
    named.sType = GFX_STRUCTURE_TYPE_DEVICE_LINK_SOURCE_DESCRIPTOR;
    named.texture = namedSource;
    GfxDeviceLinkDestinationDescriptor written = {};
    written.sType = GFX_STRUCTURE_TYPE_DEVICE_LINK_DESTINATION_DESCRIPTOR;
    written.pNext = &named;
    written.texture = smaller;
    GfxFence fence = createFence(destination);
    GfxDeviceLinkTransferDescriptor transfer = transferSignaling(fence);
    transfer.pNext = &written;
    EXPECT_EQ(gfxDeviceLinkTransfer(link, &transfer), GFX_RESULT_ERROR_INVALID_ARGUMENT);
    written.texture = namedDestination;
    ASSERT_EQ(gfxDeviceLinkTransfer(link, &transfer), GFX_RESULT_SUCCESS);
    ASSERT_EQ(gfxFenceWait(fence, GFX_TIMEOUT_INFINITE), GFX_RESULT_SUCCESS);
    expectRows(layout, download(destination, namedDestination, kSize, 1, 1, layout.size), pixels);

    EXPECT_EQ(gfxDeviceLinkDestroy(link), GFX_RESULT_SUCCESS);
    gfxFenceDestroy(fence);
    gfxTextureDestroy(smaller);
    gfxTextureDestroy(namedDestination);
    gfxTextureDestroy(namedSource);
}

TEST_P(GfxDeviceLinkTest, TransferReadsAndWritesTheBuffersItNames)
{
    constexpr uint64_t kSize = 256;
    const std::vector<uint8_t> bytes = pattern(kSize, 5);
    GfxBuffer linkedSource = createBuffer(source, kSize, GFX_FLAGS(GFX_BUFFER_USAGE_COPY_SRC | GFX_BUFFER_USAGE_COPY_DST));
    GfxBuffer linkedDestination = createBuffer(destination, kSize, GFX_FLAGS(GFX_BUFFER_USAGE_MAP_READ | GFX_BUFFER_USAGE_COPY_DST));
    GfxBuffer namedSource = createBuffer(source, kSize, GFX_FLAGS(GFX_BUFFER_USAGE_COPY_SRC | GFX_BUFFER_USAGE_COPY_DST));
    GfxBuffer namedDestination = createBuffer(destination, kSize, GFX_FLAGS(GFX_BUFFER_USAGE_MAP_READ | GFX_BUFFER_USAGE_COPY_DST));
    GfxBuffer smaller = createBuffer(destination, kSize / 2, GFX_FLAGS(GFX_BUFFER_USAGE_MAP_READ | GFX_BUFFER_USAGE_COPY_DST));
    ASSERT_EQ(gfxQueueWriteBuffer(source.queue, namedSource, 0, bytes.data(), kSize), GFX_RESULT_SUCCESS);

    GfxBufferToBufferLinkDescriptor linkDesc = {};
    linkDesc.sType = GFX_STRUCTURE_TYPE_BUFFER_TO_BUFFER_LINK_DESCRIPTOR;
    linkDesc.copy = { linkedSource, 0, linkedDestination, 0, kSize };
    linkDesc.sourceDevice = source.device;
    linkDesc.sourceQueue = source.queue;
    linkDesc.destinationDevice = destination.device;
    linkDesc.destinationQueue = destination.queue;
    GfxDeviceLink link = nullptr;
    ASSERT_EQ(gfxCreateBufferToBufferLink(&linkDesc, &link), GFX_RESULT_SUCCESS);

    GfxDeviceLinkSourceDescriptor named = {};
    named.sType = GFX_STRUCTURE_TYPE_DEVICE_LINK_SOURCE_DESCRIPTOR;
    named.buffer = namedSource;
    GfxDeviceLinkDestinationDescriptor written = {};
    written.sType = GFX_STRUCTURE_TYPE_DEVICE_LINK_DESTINATION_DESCRIPTOR;
    written.pNext = &named;
    written.buffer = smaller; // the range does not fit
    GfxFence fence = createFence(destination);
    GfxDeviceLinkTransferDescriptor transfer = transferSignaling(fence);
    transfer.pNext = &written;
    EXPECT_EQ(gfxDeviceLinkTransfer(link, &transfer), GFX_RESULT_ERROR_INVALID_ARGUMENT);
    written.buffer = nullptr;
    written.texture = createTexture(destination, GFX_FORMAT_R8G8B8A8_UNORM, 8, 1, 1); // a buffer link writes no texture
    EXPECT_EQ(gfxDeviceLinkTransfer(link, &transfer), GFX_RESULT_ERROR_INVALID_ARGUMENT);
    gfxTextureDestroy(written.texture);
    written.texture = nullptr;
    written.buffer = namedDestination;
    ASSERT_EQ(gfxDeviceLinkTransfer(link, &transfer), GFX_RESULT_SUCCESS);
    ASSERT_EQ(gfxFenceWait(fence, GFX_TIMEOUT_INFINITE), GFX_RESULT_SUCCESS);
    EXPECT_EQ(readBuffer(namedDestination, kSize), bytes);

    EXPECT_EQ(gfxDeviceLinkDestroy(link), GFX_RESULT_SUCCESS);
    gfxFenceDestroy(fence);
    gfxBufferDestroy(smaller);
    gfxBufferDestroy(namedDestination);
    gfxBufferDestroy(namedSource);
    gfxBufferDestroy(linkedDestination);
    gfxBufferDestroy(linkedSource);
}

TEST_P(GfxDeviceLinkTest, BufferToTextureAndTextureToBufferKeepTheBufferLayout)
{
    constexpr uint32_t kSize = 16;
    constexpr uint32_t kLevels = 5;
    const Layout layout = rgba8Layout(kSize, 1, kLevels);
    const std::vector<uint8_t> pixels = pattern(layout.size, 2);

    GfxBuffer sourceBuffer = createBuffer(source, layout.size, GFX_FLAGS(GFX_BUFFER_USAGE_COPY_SRC | GFX_BUFFER_USAGE_COPY_DST));
    ASSERT_EQ(gfxQueueWriteBuffer(source.queue, sourceBuffer, 0, pixels.data(), pixels.size()), GFX_RESULT_SUCCESS);
    GfxTexture destinationTexture = createTexture(destination, GFX_FORMAT_R8G8B8A8_UNORM, kSize, 1, kLevels);
    GfxBufferToTextureLinkDescriptor toTexture = {};
    toTexture.sType = GFX_STRUCTURE_TYPE_BUFFER_TO_TEXTURE_LINK_DESCRIPTOR;
    toTexture.copy.source = sourceBuffer;
    toTexture.copy.destination = destinationTexture;
    toTexture.copy.extent = { kSize, kSize, 1 };
    toTexture.copy.mipLevelCount = kLevels;
    toTexture.copy.finalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
    toTexture.sourceDevice = source.device;
    toTexture.sourceQueue = source.queue;
    toTexture.destinationDevice = destination.device;
    toTexture.destinationQueue = destination.queue;
    GfxDeviceLink link = nullptr;
    ASSERT_EQ(gfxCreateBufferToTextureLink(&toTexture, &link), GFX_RESULT_SUCCESS);
    GfxFence fence = createFence(destination);
    GfxDeviceLinkTransferDescriptor transfer = transferSignaling(fence);
    ASSERT_EQ(gfxDeviceLinkTransfer(link, &transfer), GFX_RESULT_SUCCESS);
    ASSERT_EQ(gfxFenceWait(fence, GFX_TIMEOUT_INFINITE), GFX_RESULT_SUCCESS);
    expectRows(layout, download(destination, destinationTexture, kSize, 1, kLevels, layout.size), pixels);
    EXPECT_EQ(gfxDeviceLinkDestroy(link), GFX_RESULT_SUCCESS);
    gfxFenceDestroy(fence);

    // And back into a buffer of the source device
    GfxBuffer readback = createBuffer(source, layout.size, GFX_FLAGS(GFX_BUFFER_USAGE_MAP_READ | GFX_BUFFER_USAGE_COPY_DST));
    GfxTextureToBufferLinkDescriptor toBuffer = {};
    toBuffer.sType = GFX_STRUCTURE_TYPE_TEXTURE_TO_BUFFER_LINK_DESCRIPTOR;
    toBuffer.copy.source = destinationTexture;
    toBuffer.copy.mipLevelCount = kLevels;
    toBuffer.copy.destination = readback;
    toBuffer.copy.extent = { kSize, kSize, 1 };
    toBuffer.copy.finalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
    toBuffer.sourceDevice = destination.device;
    toBuffer.sourceQueue = destination.queue;
    toBuffer.destinationDevice = source.device;
    toBuffer.destinationQueue = source.queue;
    ASSERT_EQ(gfxCreateTextureToBufferLink(&toBuffer, &link), GFX_RESULT_SUCCESS);
    fence = createFence(source);
    transfer = transferSignaling(fence);
    ASSERT_EQ(gfxDeviceLinkTransfer(link, &transfer), GFX_RESULT_SUCCESS);
    ASSERT_EQ(gfxFenceWait(fence, GFX_TIMEOUT_INFINITE), GFX_RESULT_SUCCESS);
    expectRows(layout, readBuffer(readback, layout.size), pixels);
    EXPECT_EQ(gfxDeviceLinkDestroy(link), GFX_RESULT_SUCCESS);

    gfxFenceDestroy(fence);
    gfxBufferDestroy(readback);
    gfxTextureDestroy(destinationTexture);
    gfxBufferDestroy(sourceBuffer);
}

// More transfers than in flight, each with new contents
TEST_P(GfxDeviceLinkTest, BufferToBufferMovesEachTransfersContents)
{
    constexpr uint64_t kSize = 1024;
    constexpr uint64_t kOffset = 256;
    GfxBuffer sourceBuffer = createBuffer(source, kOffset + kSize, GFX_FLAGS(GFX_BUFFER_USAGE_COPY_SRC | GFX_BUFFER_USAGE_COPY_DST));
    GfxBuffer destinationBuffer = createBuffer(destination, kOffset + kSize, GFX_FLAGS(GFX_BUFFER_USAGE_MAP_READ | GFX_BUFFER_USAGE_COPY_DST));

    GfxBufferToBufferLinkDescriptor linkDesc = {};
    linkDesc.sType = GFX_STRUCTURE_TYPE_BUFFER_TO_BUFFER_LINK_DESCRIPTOR;
    linkDesc.copy = { sourceBuffer, kOffset, destinationBuffer, kOffset, GFX_WHOLE_SIZE };
    linkDesc.sourceDevice = source.device;
    linkDesc.sourceQueue = source.queue;
    linkDesc.destinationDevice = destination.device;
    linkDesc.destinationQueue = destination.queue;
    linkDesc.transfersInFlight = 2;
    GfxDeviceLink link = nullptr;
    ASSERT_EQ(gfxCreateBufferToBufferLink(&linkDesc, &link), GFX_RESULT_SUCCESS);

    GfxFence fence = createFence(destination);
    for (uint8_t transferIndex = 0; transferIndex < 3; ++transferIndex) {
        const std::vector<uint8_t> bytes = pattern(kSize, transferIndex);
        ASSERT_EQ(gfxQueueWriteBuffer(source.queue, sourceBuffer, kOffset, bytes.data(), kSize), GFX_RESULT_SUCCESS);
        const GfxDeviceLinkTransferDescriptor transfer = transferSignaling(fence);
        ASSERT_EQ(gfxDeviceLinkTransfer(link, &transfer), GFX_RESULT_SUCCESS);
        ASSERT_EQ(gfxFenceWait(fence, GFX_TIMEOUT_INFINITE), GFX_RESULT_SUCCESS);
        ASSERT_EQ(gfxFenceReset(fence), GFX_RESULT_SUCCESS);
        const std::vector<uint8_t> moved = readBuffer(destinationBuffer, kOffset + kSize);
        ASSERT_EQ(std::memcmp(moved.data() + kOffset, bytes.data(), kSize), 0) << "transfer " << int{ transferIndex };
    }

    EXPECT_EQ(gfxDeviceLinkDestroy(link), GFX_RESULT_SUCCESS);
    gfxFenceDestroy(fence);
    gfxBufferDestroy(destinationBuffer);
    gfxBufferDestroy(sourceBuffer);
}

// Each encoding over several transfers; ones this build lacks are skipped
TEST_P(GfxDeviceLinkTest, EveryEncodingCarriesEachTransfer)
{
    constexpr uint64_t kSize = 4096;
    GfxBuffer sourceBuffer = createBuffer(source, kSize, GFX_FLAGS(GFX_BUFFER_USAGE_COPY_SRC | GFX_BUFFER_USAGE_COPY_DST));
    GfxBuffer destinationBuffer = createBuffer(destination, kSize, GFX_FLAGS(GFX_BUFFER_USAGE_MAP_READ | GFX_BUFFER_USAGE_COPY_DST));
    GfxFence fence = createFence(destination);
    for (const GfxBufferEncoding encoding : { GFX_BUFFER_ENCODING_DEFAULT, GFX_BUFFER_ENCODING_RAW, GFX_BUFFER_ENCODING_DELTA_LZ4 }) {
        GfxBufferToBufferLinkDescriptor linkDesc = {};
        linkDesc.sType = GFX_STRUCTURE_TYPE_BUFFER_TO_BUFFER_LINK_DESCRIPTOR;
        linkDesc.copy = { sourceBuffer, 0, destinationBuffer, 0, kSize };
        linkDesc.sourceDevice = source.device;
        linkDesc.sourceQueue = source.queue;
        linkDesc.destinationDevice = destination.device;
        linkDesc.destinationQueue = destination.queue;
        linkDesc.encoding = encoding;
        GfxDeviceLink link = nullptr;
        const GfxResult created = gfxCreateBufferToBufferLink(&linkDesc, &link);
        if (created == GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED) {
            continue;
        }
        ASSERT_EQ(created, GFX_RESULT_SUCCESS) << encoding;

        // Small changes between transfers, as delta encoding expects
        std::vector<uint8_t> bytes = pattern(kSize, 4);
        for (uint32_t transferIndex = 0; transferIndex < 3; ++transferIndex) {
            bytes[transferIndex * 1000] ^= 0xFF;
            ASSERT_EQ(gfxQueueWriteBuffer(source.queue, sourceBuffer, 0, bytes.data(), kSize), GFX_RESULT_SUCCESS);
            const GfxDeviceLinkTransferDescriptor transfer = transferSignaling(fence);
            ASSERT_EQ(gfxDeviceLinkTransfer(link, &transfer), GFX_RESULT_SUCCESS);
            ASSERT_EQ(gfxFenceWait(fence, GFX_TIMEOUT_INFINITE), GFX_RESULT_SUCCESS);
            ASSERT_EQ(gfxFenceReset(fence), GFX_RESULT_SUCCESS);
            EXPECT_EQ(readBuffer(destinationBuffer, kSize), bytes) << "encoding " << encoding << ", transfer " << transferIndex;
        }
        EXPECT_EQ(gfxDeviceLinkDestroy(link), GFX_RESULT_SUCCESS);
    }
    gfxFenceDestroy(fence);
    gfxBufferDestroy(destinationBuffer);
    gfxBufferDestroy(sourceBuffer);
}

// Lossy only where the link encodes, so the image arrives close; at 100 texels a row, the last row is unpadded
TEST_P(GfxDeviceLinkTest, JpegCarriesAnImageClose)
{
    constexpr uint32_t kSize = 100;
    const Layout layout = rgba8Layout(kSize, 1, 1);
    std::vector<uint8_t> pixels(layout.size);
    for (uint32_t y = 0; y < kSize; ++y) {
        for (uint32_t x = 0; x < kSize; ++x) {
            uint8_t* pixel = &pixels[layout.rows[y].offset + x * 4];
            pixel[0] = static_cast<uint8_t>(x * 2);
            pixel[1] = static_cast<uint8_t>(y * 2);
            pixel[2] = 128;
            pixel[3] = 255;
        }
    }
    GfxTexture sourceTexture = createTexture(source, GFX_FORMAT_R8G8B8A8_UNORM, kSize, 1, 1);
    GfxTexture destinationTexture = createTexture(destination, GFX_FORMAT_R8G8B8A8_UNORM, kSize, 1, 1);
    upload(source, sourceTexture, kSize, 1, 1, pixels);

    GfxTextureToTextureLinkDescriptor linkDesc = {};
    linkDesc.sType = GFX_STRUCTURE_TYPE_TEXTURE_TO_TEXTURE_LINK_DESCRIPTOR;
    linkDesc.copy.source = sourceTexture;
    linkDesc.copy.sourceFinalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
    linkDesc.copy.destination = destinationTexture;
    linkDesc.copy.destinationFinalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
    linkDesc.copy.extent = { kSize, kSize, 1 };
    linkDesc.copy.mipLevelCount = 1;
    linkDesc.sourceDevice = source.device;
    linkDesc.sourceQueue = source.queue;
    linkDesc.destinationDevice = destination.device;
    linkDesc.destinationQueue = destination.queue;
    linkDesc.encoding = GFX_IMAGE_ENCODING_JPEG;
    GfxDeviceLink link = nullptr;
    const GfxResult created = gfxCreateTextureToTextureLink(&linkDesc, &link);
    if (created == GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED) {
        gfxTextureDestroy(destinationTexture);
        gfxTextureDestroy(sourceTexture);
        GTEST_SKIP() << "Built without BUILD_REMOTE_JPEG";
    }
    ASSERT_EQ(created, GFX_RESULT_SUCCESS);

    GfxFence fence = createFence(destination);
    const GfxDeviceLinkTransferDescriptor transfer = transferSignaling(fence);
    ASSERT_EQ(gfxDeviceLinkTransfer(link, &transfer), GFX_RESULT_SUCCESS);
    ASSERT_EQ(gfxFenceWait(fence, GFX_TIMEOUT_INFINITE), GFX_RESULT_SUCCESS);
    const std::vector<uint8_t> moved = download(destination, destinationTexture, kSize, 1, 1, layout.size);
    int largestError = 0;
    for (const Layout::Row& row : layout.rows) {
        for (uint32_t i = 0; i < row.size; ++i) {
            largestError = std::max(largestError, std::abs(moved[row.offset + i] - pixels[row.offset + i]));
        }
    }
    EXPECT_LE(largestError, 8);

    EXPECT_EQ(gfxDeviceLinkDestroy(link), GFX_RESULT_SUCCESS);
    gfxFenceDestroy(fence);
    gfxTextureDestroy(destinationTexture);
    gfxTextureDestroy(sourceTexture);
}

TEST_P(GfxDeviceLinkTest, JpegRefusesAFormatItCannotCarry)
{
    const auto [sourceBackend, destinationBackend] = GetParam();
    if ((sourceBackend == GFX_BACKEND_REMOTE) == (destinationBackend == GFX_BACKEND_REMOTE)) {
        GTEST_SKIP() << "Only remote <-> local links encode";
    }
    GfxTexture sourceTexture = createTexture(source, GFX_FORMAT_R16G16B16A16_FLOAT, 4, 1, 1);
    GfxTexture destinationTexture = createTexture(destination, GFX_FORMAT_R16G16B16A16_FLOAT, 4, 1, 1);
    GfxTextureToTextureLinkDescriptor linkDesc = {};
    linkDesc.sType = GFX_STRUCTURE_TYPE_TEXTURE_TO_TEXTURE_LINK_DESCRIPTOR;
    linkDesc.copy.source = sourceTexture;
    linkDesc.copy.sourceFinalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
    linkDesc.copy.destination = destinationTexture;
    linkDesc.copy.destinationFinalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
    linkDesc.copy.extent = { 4, 4, 1 };
    linkDesc.copy.mipLevelCount = 1;
    linkDesc.sourceDevice = source.device;
    linkDesc.sourceQueue = source.queue;
    linkDesc.destinationDevice = destination.device;
    linkDesc.destinationQueue = destination.queue;
    linkDesc.encoding = GFX_IMAGE_ENCODING_JPEG;
    GfxDeviceLink link = nullptr;
    EXPECT_EQ(gfxCreateTextureToTextureLink(&linkDesc, &link), GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED);
    gfxTextureDestroy(destinationTexture);
    gfxTextureDestroy(sourceTexture);
}

// Waits on source semaphores, signals destination ones
TEST_P(GfxDeviceLinkTest, TransferWaitsAndSignalsSemaphores)
{
    constexpr uint64_t kSize = 256;
    GfxBuffer sourceBuffer = createBuffer(source, kSize, GFX_FLAGS(GFX_BUFFER_USAGE_COPY_SRC | GFX_BUFFER_USAGE_COPY_DST));
    GfxBuffer destinationBuffer = createBuffer(destination, kSize, GFX_FLAGS(GFX_BUFFER_USAGE_MAP_READ | GFX_BUFFER_USAGE_COPY_DST));
    const std::vector<uint8_t> bytes = pattern(kSize, 3);
    ASSERT_EQ(gfxQueueWriteBuffer(source.queue, sourceBuffer, 0, bytes.data(), kSize), GFX_RESULT_SUCCESS);

    GfxSemaphoreDescriptor semaphoreDesc = {};
    semaphoreDesc.sType = GFX_STRUCTURE_TYPE_SEMAPHORE_DESCRIPTOR;
    semaphoreDesc.type = GFX_SEMAPHORE_TYPE_BINARY;
    GfxSemaphore ready = nullptr;
    GfxSemaphore written = nullptr;
    ASSERT_EQ(gfxDeviceCreateSemaphore(source.device, &semaphoreDesc, &ready), GFX_RESULT_SUCCESS);
    ASSERT_EQ(gfxDeviceCreateSemaphore(destination.device, &semaphoreDesc, &written), GFX_RESULT_SUCCESS);
    GfxSubmitDescriptor signalReady = {};
    signalReady.sType = GFX_STRUCTURE_TYPE_SUBMIT_DESCRIPTOR;
    signalReady.signalSemaphores = &ready;
    signalReady.signalSemaphoreCount = 1;
    ASSERT_EQ(gfxQueueSubmit(source.queue, &signalReady), GFX_RESULT_SUCCESS);

    GfxBufferToBufferLinkDescriptor linkDesc = {};
    linkDesc.sType = GFX_STRUCTURE_TYPE_BUFFER_TO_BUFFER_LINK_DESCRIPTOR;
    linkDesc.copy = { sourceBuffer, 0, destinationBuffer, 0, kSize };
    linkDesc.sourceDevice = source.device;
    linkDesc.sourceQueue = source.queue;
    linkDesc.destinationDevice = destination.device;
    linkDesc.destinationQueue = destination.queue;
    GfxDeviceLink link = nullptr;
    ASSERT_EQ(gfxCreateBufferToBufferLink(&linkDesc, &link), GFX_RESULT_SUCCESS);
    GfxDeviceLinkTransferDescriptor transfer = {};
    transfer.sType = GFX_STRUCTURE_TYPE_DEVICE_LINK_TRANSFER_DESCRIPTOR;
    transfer.waitSemaphores = &ready;
    transfer.waitSemaphoreCount = 1;
    transfer.signalSemaphores = &written;
    transfer.signalSemaphoreCount = 1;
    ASSERT_EQ(gfxDeviceLinkTransfer(link, &transfer), GFX_RESULT_SUCCESS);
    waitForSubmit(destination, nullptr, &written);
    const std::vector<uint8_t> moved = readBuffer(destinationBuffer, kSize);
    EXPECT_EQ(std::memcmp(moved.data(), bytes.data(), kSize), 0);

    EXPECT_EQ(gfxDeviceLinkDestroy(link), GFX_RESULT_SUCCESS);
    gfxSemaphoreDestroy(written);
    gfxSemaphoreDestroy(ready);
    gfxBufferDestroy(destinationBuffer);
    gfxBufferDestroy(sourceBuffer);
}

// Only depth and stencil formats buffer copies carry both ways can be linked
TEST_P(GfxDeviceLinkTest, TextureToTextureTakesFormatsBuffersCarryBothWays)
{
    struct Case {
        GfxFormat format;
        GfxResult expected;
    };
    const Case cases[] = {
        { GFX_FORMAT_DEPTH16_UNORM, GFX_RESULT_SUCCESS },
        { GFX_FORMAT_STENCIL8, GFX_RESULT_SUCCESS },
        { GFX_FORMAT_DEPTH32_FLOAT, GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED },
        { GFX_FORMAT_DEPTH24_PLUS_STENCIL8, GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED },
        { GFX_FORMAT_DEPTH32_FLOAT_STENCIL8, GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED },
    };
    for (const Case& c : cases) {
        bool sourceSupports = false;
        bool destinationSupports = false;
        ASSERT_EQ(gfxDeviceSupportsFormat(source.device, c.format, &sourceSupports), GFX_RESULT_SUCCESS);
        ASSERT_EQ(gfxDeviceSupportsFormat(destination.device, c.format, &destinationSupports), GFX_RESULT_SUCCESS);
        if (!sourceSupports || !destinationSupports) {
            continue;
        }
        GfxTexture sourceTexture = createTexture(source, c.format, 4, 1, 1);
        GfxTexture destinationTexture = createTexture(destination, c.format, 4, 1, 1);
        GfxTextureToTextureLinkDescriptor linkDesc = {};
        linkDesc.sType = GFX_STRUCTURE_TYPE_TEXTURE_TO_TEXTURE_LINK_DESCRIPTOR;
        linkDesc.copy.source = sourceTexture;
        linkDesc.copy.sourceFinalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
        linkDesc.copy.destination = destinationTexture;
        linkDesc.copy.destinationFinalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_DST;
        linkDesc.copy.extent = { 4, 4, 1 };
        linkDesc.copy.mipLevelCount = 1;
        linkDesc.sourceDevice = source.device;
        linkDesc.sourceQueue = source.queue;
        linkDesc.destinationDevice = destination.device;
        linkDesc.destinationQueue = destination.queue;
        GfxDeviceLink link = nullptr;
        EXPECT_EQ(gfxCreateTextureToTextureLink(&linkDesc, &link), c.expected) << c.format;
        if (link) {
            EXPECT_EQ(gfxDeviceLinkTransfer(link, nullptr), GFX_RESULT_SUCCESS) << c.format;
            EXPECT_EQ(gfxDeviceLinkDestroy(link), GFX_RESULT_SUCCESS);
        }
        gfxTextureDestroy(destinationTexture);
        gfxTextureDestroy(sourceTexture);
    }
}

TEST_P(GfxDeviceLinkTest, RejectsInvalidLinks)
{
    GfxBuffer sourceBuffer = createBuffer(source, 256, GFX_FLAGS(GFX_BUFFER_USAGE_COPY_SRC | GFX_BUFFER_USAGE_COPY_DST));
    GfxBuffer destinationBuffer = createBuffer(destination, 256, GFX_FLAGS(GFX_BUFFER_USAGE_COPY_SRC | GFX_BUFFER_USAGE_COPY_DST));
    GfxTexture rgba = createTexture(source, GFX_FORMAT_R8G8B8A8_UNORM, 4, 1, 1);
    GfxTexture r8 = createTexture(destination, GFX_FORMAT_R8_UNORM, 4, 1, 1);

    GfxBufferToBufferLinkDescriptor bufferLink = {};
    bufferLink.sType = GFX_STRUCTURE_TYPE_BUFFER_TO_BUFFER_LINK_DESCRIPTOR;
    bufferLink.copy = { sourceBuffer, 0, destinationBuffer, 0, 256 };
    bufferLink.sourceDevice = source.device;
    bufferLink.sourceQueue = source.queue;
    bufferLink.destinationDevice = destination.device;
    bufferLink.destinationQueue = destination.queue;
    GfxDeviceLink link = nullptr;
    EXPECT_EQ(gfxCreateBufferToBufferLink(nullptr, &link), GFX_RESULT_ERROR_INVALID_ARGUMENT);
    EXPECT_EQ(gfxCreateBufferToBufferLink(&bufferLink, nullptr), GFX_RESULT_ERROR_INVALID_ARGUMENT);
    const auto expectInvalid = [&](auto&& change) {
        GfxBufferToBufferLinkDescriptor invalid = bufferLink;
        change(invalid);
        EXPECT_EQ(gfxCreateBufferToBufferLink(&invalid, &link), GFX_RESULT_ERROR_INVALID_ARGUMENT);
    };
    expectInvalid([](auto& desc) { desc.sourceDevice = nullptr; });
    expectInvalid([](auto& desc) { desc.sourceQueue = nullptr; });
    expectInvalid([](auto& desc) { desc.destinationDevice = nullptr; });
    expectInvalid([](auto& desc) { desc.destinationQueue = nullptr; });
    expectInvalid([](auto& desc) { desc.encoding = static_cast<GfxBufferEncoding>(99); });
    expectInvalid([](auto& desc) { desc.copy.size = 6; }); // Not whole 4-byte words

    GfxTextureToTextureLinkDescriptor textureLink = {};
    textureLink.sType = GFX_STRUCTURE_TYPE_TEXTURE_TO_TEXTURE_LINK_DESCRIPTOR;
    textureLink.copy.source = rgba;
    textureLink.copy.sourceFinalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
    textureLink.copy.destination = r8;
    textureLink.copy.destinationFinalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_DST;
    textureLink.copy.extent = { 4, 4, 1 };
    textureLink.copy.mipLevelCount = 1;
    textureLink.sourceDevice = source.device;
    textureLink.sourceQueue = source.queue;
    textureLink.destinationDevice = destination.device;
    textureLink.destinationQueue = destination.queue;
    EXPECT_EQ(gfxCreateTextureToTextureLink(&textureLink, &link), GFX_RESULT_ERROR_INVALID_ARGUMENT);
    textureLink.copy.destination = createTexture(destination, GFX_FORMAT_R8G8B8A8_UNORM, 4, 1, 1);
    textureLink.copy.extent = { 4, 4, 0 }; // No layers
    EXPECT_EQ(gfxCreateTextureToTextureLink(&textureLink, &link), GFX_RESULT_ERROR_INVALID_ARGUMENT);
    gfxTextureDestroy(textureLink.copy.destination);

    ASSERT_EQ(gfxCreateBufferToBufferLink(&bufferLink, &link), GFX_RESULT_SUCCESS);
    GfxDeviceLinkTransferDescriptor transfer = {};
    transfer.sType = GFX_STRUCTURE_TYPE_SUBMIT_DESCRIPTOR;
    EXPECT_EQ(gfxDeviceLinkTransfer(link, &transfer), GFX_RESULT_ERROR_INVALID_ARGUMENT);
    EXPECT_EQ(gfxDeviceLinkTransfer(nullptr, nullptr), GFX_RESULT_ERROR_INVALID_ARGUMENT);
    EXPECT_EQ(gfxDeviceLinkDestroy(nullptr), GFX_RESULT_ERROR_INVALID_ARGUMENT);
    EXPECT_EQ(gfxDeviceLinkDestroy(link), GFX_RESULT_SUCCESS);

    gfxTextureDestroy(r8);
    gfxTextureDestroy(rgba);
    gfxBufferDestroy(destinationBuffer);
    gfxBufferDestroy(sourceBuffer);
}

std::string backendPairName(const testing::TestParamInfo<BackendPair>& info)
{
    const auto name = [](GfxBackend backend) { return convertTestParamToString(testing::TestParamInfo<GfxBackend>(backend, 0)); };
    return std::string(name(std::get<0>(info.param))) + "To" + name(std::get<1>(info.param));
}

INSTANTIATE_TEST_SUITE_P(
    AllBackendPairs,
    GfxDeviceLinkTest,
    testing::Combine(testing::ValuesIn(getActiveBackends()), testing::ValuesIn(getActiveBackends())),
    backendPairName);

} // namespace
