#include "CommonTest.h"

#include <cstring>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

namespace {

struct Endpoint {
    std::shared_ptr<gfx::Instance> instance;
    std::shared_ptr<gfx::Adapter> adapter;
    std::shared_ptr<gfx::Device> device;
    std::shared_ptr<gfx::Queue> queue;
};

// The source device's backend, then the destination device's
using BackendPair = std::tuple<gfx::Backend, gfx::Backend>;

class GfxCppDeviceLinkTest : public testing::TestWithParam<BackendPair> {
protected:
    void SetUp() override
    {
        try {
            source = open(std::get<0>(GetParam()));
            destination = open(std::get<1>(GetParam()));
        } catch (const std::exception& e) {
            GTEST_SKIP() << "Failed to set up: " << e.what();
        }
    }

    void TearDown() override
    {
        close(destination);
        close(source);
    }

    static Endpoint open(gfx::Backend backend)
    {
        Endpoint endpoint;
        endpoint.instance = gfx::createInstance({ .backend = backend, .enabledExtensions = { gfx::INSTANCE_EXTENSION_DEBUG } });
        endpoint.adapter = endpoint.instance->requestAdapter({});
        endpoint.device = endpoint.adapter->createDevice({});
        endpoint.queue = endpoint.device->getQueue();
        return endpoint;
    }

    // Device before instance
    static void close(Endpoint& endpoint)
    {
        endpoint.queue.reset();
        endpoint.device.reset();
        endpoint.adapter.reset();
        endpoint.instance.reset();
    }

    static std::shared_ptr<gfx::Buffer> createBuffer(const Endpoint& endpoint, uint64_t size, gfx::BufferUsage usage)
    {
        const bool mappable = (usage & gfx::BufferUsage::MapRead) != gfx::BufferUsage::None;
        return endpoint.device->createBuffer({ .size = size,
            .usage = usage,
            .memoryProperties = mappable ? gfx::MemoryProperty::HostVisible | gfx::MemoryProperty::HostCoherent : gfx::MemoryProperty::DeviceLocal });
    }

    static std::vector<uint8_t> pattern(size_t size)
    {
        std::vector<uint8_t> bytes(size);
        for (size_t i = 0; i < bytes.size(); ++i) {
            bytes[i] = static_cast<uint8_t>(i * 7 + i / 251);
        }
        return bytes;
    }

    // Submits the encoder and waits for it
    static void run(const Endpoint& endpoint, const std::shared_ptr<gfx::CommandEncoder>& encoder)
    {
        encoder->end();
        auto fence = endpoint.device->createFence();
        ASSERT_EQ(endpoint.queue->submit({ .commandEncoders = { encoder }, .signalFence = fence }), gfx::Result::Success);
        ASSERT_EQ(fence->wait(), gfx::Result::Success);
    }

    Endpoint source;
    Endpoint destination;
};

TEST_P(GfxCppDeviceLinkTest, BufferToBufferMovesTheBytes)
{
    constexpr uint64_t kSize = 1024;
    auto sourceBuffer = createBuffer(source, kSize, gfx::BufferUsage::CopySrc | gfx::BufferUsage::CopyDst);
    auto destinationBuffer = createBuffer(destination, kSize, gfx::BufferUsage::MapRead | gfx::BufferUsage::CopyDst);
    const std::vector<uint8_t> bytes = pattern(kSize);
    source.queue->writeBuffer(sourceBuffer, 0, bytes);

    auto link = gfx::createBufferToBufferLink({ .copy = { .source = sourceBuffer, .destination = destinationBuffer },
        .sourceDevice = source.device,
        .sourceQueue = source.queue,
        .destinationDevice = destination.device,
        .destinationQueue = destination.queue });
    auto fence = destination.device->createFence();
    ASSERT_EQ(link->transfer({ .signalFence = fence }), gfx::Result::Success);
    ASSERT_EQ(fence->wait(), gfx::Result::Success);

    const auto* moved = static_cast<const uint8_t*>(destinationBuffer->map(0, kSize));
    ASSERT_NE(moved, nullptr);
    EXPECT_EQ(std::memcmp(moved, bytes.data(), kSize), 0);
    destinationBuffer->unmap();
}

TEST_P(GfxCppDeviceLinkTest, TextureToTextureCarriesMipLevels)
{
    // 16x16 RGBA8 with three levels: 16, 8 and 4 rows, each padded to 256 bytes
    constexpr uint32_t kSize = 16;
    constexpr uint32_t kLevels = 3;
    constexpr uint64_t kBytes = 256 * (16 + 8 + 4);
    const gfx::TextureDescriptor textureDesc{ .size = { kSize, kSize, 1 },
        .mipLevelCount = kLevels,
        .format = gfx::Format::R8G8B8A8Unorm,
        .usage = gfx::TextureUsage::CopySrc | gfx::TextureUsage::CopyDst };
    auto sourceTexture = source.device->createTexture(textureDesc);
    auto destinationTexture = destination.device->createTexture(textureDesc);

    const std::vector<uint8_t> pixels = pattern(kBytes);
    auto upload = createBuffer(source, kBytes, gfx::BufferUsage::CopySrc | gfx::BufferUsage::CopyDst);
    source.queue->writeBuffer(upload, 0, pixels);
    auto encoder = source.device->createCommandEncoder();
    encoder->copyBufferToTexture({ .source = upload,
        .destination = sourceTexture,
        .extent = { kSize, kSize, 1 },
        .mipLevelCount = kLevels,
        .finalLayout = gfx::TextureLayout::TransferSrc });
    run(source, encoder);

    auto link = gfx::createTextureToTextureLink({ .copy = { .source = sourceTexture,
                                                      .sourceFinalLayout = gfx::TextureLayout::TransferSrc,
                                                      .destination = destinationTexture,
                                                      .destinationFinalLayout = gfx::TextureLayout::TransferSrc,
                                                      .extent = { kSize, kSize, 1 },
                                                      .mipLevelCount = kLevels },
        .sourceDevice = source.device,
        .sourceQueue = source.queue,
        .destinationDevice = destination.device,
        .destinationQueue = destination.queue });
    auto fence = destination.device->createFence();
    ASSERT_EQ(link->transfer({ .signalFence = fence }), gfx::Result::Success);
    ASSERT_EQ(fence->wait(), gfx::Result::Success);

    auto readback = createBuffer(destination, kBytes, gfx::BufferUsage::MapRead | gfx::BufferUsage::CopyDst);
    encoder = destination.device->createCommandEncoder();
    encoder->copyTextureToBuffer({ .source = destinationTexture,
        .mipLevelCount = kLevels,
        .destination = readback,
        .extent = { kSize, kSize, 1 },
        .finalLayout = gfx::TextureLayout::TransferSrc });
    run(destination, encoder);

    const auto* moved = static_cast<const uint8_t*>(readback->map(0, kBytes));
    ASSERT_NE(moved, nullptr);
    uint64_t offset = 0;
    for (uint32_t level = 0; level < kLevels; ++level) {
        const uint32_t extent = kSize >> level;
        for (uint32_t row = 0; row < extent; ++row, offset += 256) {
            ASSERT_EQ(std::memcmp(moved + offset, pixels.data() + offset, extent * 4), 0) << "level " << level << " row " << row;
        }
    }
    readback->unmap();
}

TEST_P(GfxCppDeviceLinkTest, TransferTakesATextureOfTheLinksShape)
{
    const gfx::TextureDescriptor textureDesc{ .size = { 8, 8, 1 },
        .format = gfx::Format::R8G8B8A8Unorm,
        .usage = gfx::TextureUsage::CopySrc | gfx::TextureUsage::CopyDst };
    auto sourceTexture = source.device->createTexture(textureDesc);
    auto linkedTexture = destination.device->createTexture(textureDesc);
    auto namedTexture = destination.device->createTexture(textureDesc);
    auto smallerTexture = destination.device->createTexture({ .size = { 4, 4, 1 },
        .format = gfx::Format::R8G8B8A8Unorm,
        .usage = gfx::TextureUsage::CopySrc | gfx::TextureUsage::CopyDst });

    auto link = gfx::createTextureToTextureLink({ .copy = { .source = sourceTexture,
                                                      .sourceFinalLayout = gfx::TextureLayout::TransferSrc,
                                                      .destination = linkedTexture,
                                                      .destinationFinalLayout = gfx::TextureLayout::TransferSrc,
                                                      .extent = { 8, 8, 1 },
                                                      .mipLevelCount = 1 },
        .sourceDevice = source.device,
        .sourceQueue = source.queue,
        .destinationDevice = destination.device,
        .destinationQueue = destination.queue });
    gfx::DeviceLinkDestinationDescriptor written;
    written.texture = smallerTexture;
    EXPECT_EQ(link->transfer({ .next = &written }), gfx::Result::ErrorInvalidArgument);
    written.texture = namedTexture;
    auto fence = destination.device->createFence();
    ASSERT_EQ(link->transfer({ .next = &written, .signalFence = fence }), gfx::Result::Success);
    EXPECT_EQ(fence->wait(), gfx::Result::Success);
}

TEST_P(GfxCppDeviceLinkTest, LinkWithoutQueuesThrows)
{
    auto sourceBuffer = createBuffer(source, 256, gfx::BufferUsage::CopySrc);
    auto destinationBuffer = createBuffer(destination, 256, gfx::BufferUsage::CopyDst);
    EXPECT_THROW(gfx::createBufferToBufferLink({ .copy = { .source = sourceBuffer, .destination = destinationBuffer },
                     .sourceDevice = source.device,
                     .destinationDevice = destination.device }),
        std::runtime_error);
}

std::string backendPairName(const testing::TestParamInfo<BackendPair>& info)
{
    const auto name = [](gfx::Backend backend) { return convertTestParamToString(testing::TestParamInfo<gfx::Backend>(backend, 0)); };
    return std::string(name(std::get<0>(info.param))) + "To" + name(std::get<1>(info.param));
}

INSTANTIATE_TEST_SUITE_P(
    AllBackendPairs,
    GfxCppDeviceLinkTest,
    testing::Combine(testing::ValuesIn(getActiveBackends()), testing::ValuesIn(getActiveBackends())),
    backendPairName);

} // namespace
