#include "CommonTest.h"

#include <atomic>
#include <cstring>
#include <thread>
#include <vector>

// C API tests compiled with C++ for GoogleTest compatibility

// ===========================================================================
// Parameterized Tests - Run on both Vulkan and WebGPU backends
// ===========================================================================

namespace {

class GfxQueueTest : public testing::TestWithParam<GfxBackend> {
protected:
    void SetUp() override
    {
        backend = GetParam();

        if (gfxLoadBackend(backend) != GFX_RESULT_SUCCESS) {
            GTEST_SKIP() << "Backend not available";
        }

        const char* extensions[] = { GFX_INSTANCE_EXTENSION_DEBUG };
        GfxInstanceDescriptor instDesc = {};
        instDesc.sType = GFX_STRUCTURE_TYPE_INSTANCE_DESCRIPTOR;
        instDesc.pNext = nullptr;
        instDesc.backend = backend;
        instDesc.enabledExtensions = extensions;
        instDesc.enabledExtensionCount = 1;

        if (gfxCreateInstance(&instDesc, &instance) != GFX_RESULT_SUCCESS) {
            gfxUnloadBackend(backend);
            GTEST_SKIP() << "Failed to create instance";
        }

        GfxAdapterDescriptor adapterDesc = {};
        adapterDesc.sType = GFX_STRUCTURE_TYPE_ADAPTER_DESCRIPTOR;
        adapterDesc.pNext = nullptr;

        if (gfxInstanceRequestAdapter(instance, &adapterDesc, &adapter) != GFX_RESULT_SUCCESS) {
            gfxInstanceDestroy(instance);
            gfxUnloadBackend(backend);
            GTEST_SKIP() << "Failed to request adapter";
        }

        GfxDeviceDescriptor deviceDesc = {};
        deviceDesc.sType = GFX_STRUCTURE_TYPE_DEVICE_DESCRIPTOR;
        deviceDesc.pNext = nullptr;
        deviceDesc.label = "Test Device";

        if (gfxAdapterCreateDevice(adapter, &deviceDesc, &device) != GFX_RESULT_SUCCESS) {
            gfxInstanceDestroy(instance);
            gfxUnloadBackend(backend);
            GTEST_SKIP() << "Failed to create device";
        }
    }

    void TearDown() override
    {
        if (device) {
            gfxDeviceDestroy(device);
        }
        if (instance) {
            gfxInstanceDestroy(instance);
        }
        gfxUnloadBackend(backend);
    }

    GfxBackend backend = GFX_BACKEND_VULKAN;
    GfxInstance instance = nullptr;
    GfxAdapter adapter = nullptr;
    GfxDevice device = nullptr;
};

// ===========================================================================
// Queue Tests
// ===========================================================================

// Test: Get default queue with NULL device
TEST_P(GfxQueueTest, GetQueueWithNullDevice)
{
    GfxQueue queue = nullptr;
    GfxResult result = gfxDeviceGetQueue(nullptr, &queue);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

// Test: Get default queue with NULL output
TEST_P(GfxQueueTest, GetQueueWithNullOutput)
{
    GfxResult result = gfxDeviceGetQueue(device, nullptr);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

// Test: Get default queue
TEST_P(GfxQueueTest, GetDefaultQueue)
{
    GfxQueue queue = nullptr;
    GfxResult result = gfxDeviceGetQueue(device, &queue);
    EXPECT_EQ(result, GFX_RESULT_SUCCESS);
    EXPECT_NE(queue, nullptr);
}

// Test: Get queue by index with NULL device
TEST_P(GfxQueueTest, GetQueueByIndexWithNullDevice)
{
    GfxQueue queue = nullptr;
    GfxResult result = gfxDeviceGetQueueByIndex(nullptr, 0, 0, &queue);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

// Test: Get queue by index with NULL output
TEST_P(GfxQueueTest, GetQueueByIndexWithNullOutput)
{
    GfxResult result = gfxDeviceGetQueueByIndex(device, 0, 0, nullptr);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

// Test: Get queue by index
TEST_P(GfxQueueTest, GetQueueByIndex)
{
    GfxQueue queue = nullptr;
    GfxResult result = gfxDeviceGetQueueByIndex(device, 0, 0, &queue);
    EXPECT_EQ(result, GFX_RESULT_SUCCESS);
    EXPECT_NE(queue, nullptr);
}

// Test: Queue submit with NULL queue
TEST_P(GfxQueueTest, SubmitWithNullQueue)
{
    GfxSubmitDescriptor submitDesc = {};
    GfxResult result = gfxQueueSubmit(nullptr, &submitDesc);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

// Test: Queue submit with NULL descriptor
TEST_P(GfxQueueTest, SubmitWithNullDescriptor)
{
    GfxQueue queue = nullptr;
    GfxResult result = gfxDeviceGetQueue(device, &queue);
    ASSERT_EQ(result, GFX_RESULT_SUCCESS);

    result = gfxQueueSubmit(queue, nullptr);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

// Test: Queue submit with empty descriptor
TEST_P(GfxQueueTest, SubmitWithEmptyDescriptor)
{
    GfxQueue queue = nullptr;
    GfxResult result = gfxDeviceGetQueue(device, &queue);
    ASSERT_EQ(result, GFX_RESULT_SUCCESS);

    GfxSubmitDescriptor submitDesc = {};
    submitDesc.commandEncoders = nullptr;
    submitDesc.commandEncoderCount = 0;

    result = gfxQueueSubmit(queue, &submitDesc);
    EXPECT_EQ(result, GFX_RESULT_SUCCESS);
}

TEST_P(GfxQueueTest, SubmitRejectsNullCommandEncoder)
{
    GfxQueue queue = nullptr;
    ASSERT_EQ(gfxDeviceGetQueue(device, &queue), GFX_RESULT_SUCCESS);

    GfxCommandEncoder encoder = nullptr;
    GfxSubmitDescriptor submitDesc = {};
    submitDesc.commandEncoders = &encoder;
    submitDesc.commandEncoderCount = 1;
    EXPECT_EQ(gfxQueueSubmit(queue, &submitDesc), GFX_RESULT_ERROR_INVALID_ARGUMENT);

    submitDesc.commandEncoders = nullptr;
    EXPECT_EQ(gfxQueueSubmit(queue, &submitDesc), GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

// A render bundle is executed inside a render pass, never submitted
TEST_P(GfxQueueTest, SubmitRejectsRenderBundleEncoder)
{
    GfxQueue queue = nullptr;
    ASSERT_EQ(gfxDeviceGetQueue(device, &queue), GFX_RESULT_SUCCESS);

    GfxRenderPassColorAttachment colorAttachment = {};
    colorAttachment.target.format = GFX_FORMAT_R8G8B8A8_UNORM;
    colorAttachment.target.sampleCount = GFX_SAMPLE_COUNT_1;
    colorAttachment.target.ops.loadOp = GFX_LOAD_OP_CLEAR;
    colorAttachment.target.ops.storeOp = GFX_STORE_OP_STORE;
    colorAttachment.target.finalLayout = GFX_TEXTURE_LAYOUT_COLOR_ATTACHMENT;
    GfxRenderPassDescriptor renderPassDesc = {};
    renderPassDesc.colorAttachments = &colorAttachment;
    renderPassDesc.colorAttachmentCount = 1;
    GfxRenderPass renderPass = nullptr;
    ASSERT_EQ(gfxDeviceCreateRenderPass(device, &renderPassDesc, &renderPass), GFX_RESULT_SUCCESS);

    GfxRenderBundleEncoderDescriptor bundleDesc = {};
    bundleDesc.sType = GFX_STRUCTURE_TYPE_RENDER_BUNDLE_ENCODER_DESCRIPTOR;
    bundleDesc.renderPass = renderPass;
    GfxCommandEncoder bundleEncoder = nullptr;
    ASSERT_EQ(gfxDeviceCreateRenderBundleCommandEncoder(device, &bundleDesc, &bundleEncoder), GFX_RESULT_SUCCESS);

    GfxSubmitDescriptor submitDesc = {};
    submitDesc.commandEncoders = &bundleEncoder;
    submitDesc.commandEncoderCount = 1;
    EXPECT_EQ(gfxQueueSubmit(queue, &submitDesc), GFX_RESULT_ERROR_INVALID_ARGUMENT);

    gfxCommandEncoderDestroy(bundleEncoder);
    gfxRenderPassDestroy(renderPass);
}

// Test: Vulkan requires a waitStages entry per wait semaphore. The validator must reject a
// submit that has wait semaphores but a NULL waitStages array (rejected before any GPU wait,
// so no deadlock). WebGPU ignores waitStages, so this requirement is Vulkan-only.
TEST_P(GfxQueueTest, SubmitWithWaitSemaphoresRequiresWaitStages)
{
    if (runningBackend(adapter) != GFX_BACKEND_VULKAN) {
        GTEST_SKIP() << "waitStages is a Vulkan-only requirement; WebGPU ignores it";
    }

    GfxQueue queue = nullptr;
    ASSERT_EQ(gfxDeviceGetQueue(device, &queue), GFX_RESULT_SUCCESS);

    GfxSemaphoreDescriptor semDesc = {};
    semDesc.sType = GFX_STRUCTURE_TYPE_SEMAPHORE_DESCRIPTOR;
    semDesc.type = GFX_SEMAPHORE_TYPE_BINARY;
    GfxSemaphore semaphore = nullptr;
    ASSERT_EQ(gfxDeviceCreateSemaphore(device, &semDesc, &semaphore), GFX_RESULT_SUCCESS);

    GfxSubmitDescriptor submitDesc = {};
    submitDesc.waitSemaphores = &semaphore;
    submitDesc.waitSemaphoreCount = 1;
    submitDesc.waitStages = nullptr; // missing -> must be rejected

    EXPECT_EQ(gfxQueueSubmit(queue, &submitDesc), GFX_RESULT_ERROR_INVALID_ARGUMENT);

    gfxSemaphoreDestroy(semaphore);
}

// Test: Concurrent queue operations from multiple threads on the SAME queue.
// The API guarantees internal synchronization for queue operations (see THREADING MODEL).
TEST_P(GfxQueueTest, ConcurrentQueueOperationsAreThreadSafe)
{
    GfxQueue queue = nullptr;
    ASSERT_EQ(gfxDeviceGetQueue(device, &queue), GFX_RESULT_SUCCESS);

    // A texture for gfxQueueWriteTexture (exercises the internal staging-submit path)
    GfxTextureDescriptor textureDesc = {};
    textureDesc.type = GFX_TEXTURE_TYPE_2D;
    textureDesc.size = { 16, 16, 1 };
    textureDesc.arrayLayerCount = 1;
    textureDesc.mipLevelCount = 1;
    textureDesc.sampleCount = GFX_SAMPLE_COUNT_1;
    textureDesc.format = GFX_FORMAT_R8G8B8A8_UNORM;
    textureDesc.usage = GFX_FLAGS(GFX_TEXTURE_USAGE_COPY_DST | GFX_TEXTURE_USAGE_TEXTURE_BINDING);

    GfxTexture texture = nullptr;
    ASSERT_EQ(gfxDeviceCreateTexture(device, &textureDesc, &texture), GFX_RESULT_SUCCESS);

    constexpr int kThreads = 4;
    constexpr int kIterations = 25;
    std::atomic<int> failures{ 0 };

    std::vector<std::thread> threads;
    threads.reserve(kThreads);
    for (int t = 0; t < kThreads; ++t) {
        threads.emplace_back([&, t]() {
            std::vector<uint8_t> pixels(16 * 16 * 4, static_cast<uint8_t>(t));
            for (int i = 0; i < kIterations; ++i) {
                if (t % 2 == 0) {
                    // Empty submit from this thread
                    GfxSubmitDescriptor submitDesc = {};
                    if (gfxQueueSubmit(queue, &submitDesc) != GFX_RESULT_SUCCESS) {
                        ++failures;
                    }
                } else {
                    // Texture write from this thread (internally submits + waits)
                    GfxWriteTextureDescriptor writeDesc = {};
                    writeDesc.texture = texture;
                    writeDesc.extent = { 16, 16, 1 };
                    writeDesc.finalLayout = GFX_TEXTURE_LAYOUT_SHADER_READ_ONLY;
                    if (gfxQueueWriteTexture(queue, &writeDesc, pixels.data(), pixels.size()) != GFX_RESULT_SUCCESS) {
                        ++failures;
                    }
                }
            }
        });
    }

    // Main thread concurrently waits for the queue to go idle a few times
    for (int i = 0; i < 5; ++i) {
        EXPECT_EQ(gfxQueueWaitIdle(queue), GFX_RESULT_SUCCESS);
    }

    for (auto& thread : threads) {
        thread.join();
    }

    EXPECT_EQ(failures.load(), 0);

    gfxQueueWaitIdle(queue);
    gfxTextureDestroy(texture);
}

TEST_P(GfxQueueTest, WriteTextureRejectsUndefinedFinalLayout)
{
    GfxQueue queue = nullptr;
    ASSERT_EQ(gfxDeviceGetQueue(device, &queue), GFX_RESULT_SUCCESS);

    GfxTextureDescriptor textureDesc = {};
    textureDesc.type = GFX_TEXTURE_TYPE_2D;
    textureDesc.size = { 4, 4, 1 };
    textureDesc.arrayLayerCount = 1;
    textureDesc.mipLevelCount = 1;
    textureDesc.sampleCount = GFX_SAMPLE_COUNT_1;
    textureDesc.format = GFX_FORMAT_R8G8B8A8_UNORM;
    textureDesc.usage = GFX_TEXTURE_USAGE_COPY_DST;
    GfxTexture texture = nullptr;
    ASSERT_EQ(gfxDeviceCreateTexture(device, &textureDesc, &texture), GFX_RESULT_SUCCESS);

    const std::vector<uint8_t> pixels(4 * 4 * 4, 0xFF);
    GfxWriteTextureDescriptor writeDesc = {};
    writeDesc.texture = texture;
    writeDesc.extent = { 4, 4, 1 };
    EXPECT_EQ(gfxQueueWriteTexture(queue, &writeDesc, pixels.data(), pixels.size()), GFX_RESULT_ERROR_INVALID_ARGUMENT);

    gfxTextureDestroy(texture);
}

// Test: A texture write stays within the texture's level and the data it is given
TEST_P(GfxQueueTest, WriteTextureRejectsRegionsPastTheTextureOrData)
{
    GfxQueue queue = nullptr;
    ASSERT_EQ(gfxDeviceGetQueue(device, &queue), GFX_RESULT_SUCCESS);

    GfxTextureDescriptor textureDesc = {};
    textureDesc.type = GFX_TEXTURE_TYPE_2D;
    textureDesc.size = { 16, 16, 1 }; // 64-byte rows
    textureDesc.arrayLayerCount = 1;
    textureDesc.mipLevelCount = 1;
    textureDesc.sampleCount = GFX_SAMPLE_COUNT_1;
    textureDesc.format = GFX_FORMAT_R8G8B8A8_UNORM;
    textureDesc.usage = GFX_TEXTURE_USAGE_COPY_DST;
    GfxTexture texture = nullptr;
    ASSERT_EQ(gfxDeviceCreateTexture(device, &textureDesc, &texture), GFX_RESULT_SUCCESS);

    const std::vector<uint8_t> pixels(128 * 16);
    const auto expectWrite = [&](GfxOrigin3D origin, uint32_t mipLevel, uint32_t bytesPerRow, uint64_t dataSize, GfxResult expected) {
        GfxWriteTextureDescriptor write = {};
        write.texture = texture;
        write.origin = origin;
        write.extent = { 16, 16, 1 };
        write.mipLevel = mipLevel;
        write.bytesPerRow = bytesPerRow;
        write.finalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_DST;
        EXPECT_EQ(gfxQueueWriteTexture(queue, &write, pixels.data(), dataSize), expected) << origin.x << " " << mipLevel << " " << bytesPerRow << " " << dataSize;
    };
    expectWrite({ 0, 0, 0 }, 0, 0, 16 * 64, GFX_RESULT_SUCCESS);
    expectWrite({ 0, 0, 0 }, 0, 0, 16 * 64 - 1, GFX_RESULT_ERROR_INVALID_ARGUMENT); // the data ends early
    expectWrite({ 1, 0, 0 }, 0, 0, 16 * 64, GFX_RESULT_ERROR_INVALID_ARGUMENT); // past the right edge
    expectWrite({ 0, 0, 0 }, 1, 0, 16 * 64, GFX_RESULT_ERROR_INVALID_ARGUMENT); // no second level
    expectWrite({ 0, 0, 0 }, 0, 32, 16 * 64, GFX_RESULT_ERROR_INVALID_ARGUMENT); // a row pitch shorter than a row
    expectWrite({ 0, 0, 0 }, 0, 128, 16 * 64, GFX_RESULT_ERROR_INVALID_ARGUMENT); // padded rows past the data
    expectWrite({ 0, 0, 0 }, 0, 128, 15 * 128 + 64, GFX_RESULT_SUCCESS); // the last row unpadded

    gfxQueueWaitIdle(queue);
    gfxTextureDestroy(texture);
}

// Test: A partial texture write keeps the texels outside the written region
TEST_P(GfxQueueTest, WriteTexturePartialPreservesContents)
{
    GfxQueue queue = nullptr;
    ASSERT_EQ(gfxDeviceGetQueue(device, &queue), GFX_RESULT_SUCCESS);

    constexpr uint32_t kSize = 64;
    constexpr uint32_t kBytesPerRow = kSize * 4; // 256, as WebGPU requires for texture-to-buffer copies

    GfxTextureDescriptor textureDesc = {};
    textureDesc.type = GFX_TEXTURE_TYPE_2D;
    textureDesc.size = { kSize, kSize, 1 };
    textureDesc.arrayLayerCount = 1;
    textureDesc.mipLevelCount = 1;
    textureDesc.sampleCount = GFX_SAMPLE_COUNT_1;
    textureDesc.format = GFX_FORMAT_R8G8B8A8_UNORM;
    textureDesc.usage = GFX_FLAGS(GFX_TEXTURE_USAGE_COPY_DST | GFX_TEXTURE_USAGE_COPY_SRC | GFX_TEXTURE_USAGE_TEXTURE_BINDING);

    GfxTexture texture = nullptr;
    ASSERT_EQ(gfxDeviceCreateTexture(device, &textureDesc, &texture), GFX_RESULT_SUCCESS);

    const std::vector<uint8_t> background(kSize * kSize * 4, 0x11);
    GfxWriteTextureDescriptor fullWrite = {};
    fullWrite.texture = texture;
    fullWrite.extent = { kSize, kSize, 1 };
    fullWrite.finalLayout = GFX_TEXTURE_LAYOUT_SHADER_READ_ONLY;
    ASSERT_EQ(gfxQueueWriteTexture(queue, &fullWrite, background.data(), background.size()), GFX_RESULT_SUCCESS);

    const std::vector<uint8_t> patch(16 * 16 * 4, 0x22);
    GfxWriteTextureDescriptor partialWrite = fullWrite;
    partialWrite.origin = { 16, 16, 0 };
    partialWrite.extent = { 16, 16, 1 };
    ASSERT_EQ(gfxQueueWriteTexture(queue, &partialWrite, patch.data(), patch.size()), GFX_RESULT_SUCCESS);

    GfxBufferDescriptor readbackDesc = {};
    readbackDesc.size = kBytesPerRow * kSize;
    readbackDesc.usage = GFX_FLAGS(GFX_BUFFER_USAGE_MAP_READ | GFX_BUFFER_USAGE_COPY_DST);
    readbackDesc.memoryProperties = GFX_FLAGS(GFX_MEMORY_PROPERTY_HOST_VISIBLE | GFX_MEMORY_PROPERTY_HOST_COHERENT);
    GfxBuffer readback = nullptr;
    ASSERT_EQ(gfxDeviceCreateBuffer(device, &readbackDesc, &readback), GFX_RESULT_SUCCESS);

    GfxCommandEncoder encoder = nullptr;
    GfxCommandEncoderDescriptor encoderDesc = {};
    ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &encoderDesc, &encoder), GFX_RESULT_SUCCESS);

    GfxCopyTextureToBufferDescriptor copyDesc = {};
    copyDesc.source = texture;
    copyDesc.destination = readback;
    copyDesc.bytesPerRow = kBytesPerRow;
    copyDesc.extent = { kSize, kSize, 1 };
    copyDesc.mipLevelCount = 1;
    copyDesc.finalLayout = GFX_TEXTURE_LAYOUT_SHADER_READ_ONLY;
    ASSERT_EQ(gfxCommandEncoderCopyTextureToBuffer(encoder, &copyDesc), GFX_RESULT_SUCCESS);
    ASSERT_EQ(gfxCommandEncoderEnd(encoder), GFX_RESULT_SUCCESS);

    GfxFenceDescriptor fenceDesc = {};
    GfxFence fence = nullptr;
    ASSERT_EQ(gfxDeviceCreateFence(device, &fenceDesc, &fence), GFX_RESULT_SUCCESS);

    GfxSubmitDescriptor submitDesc = {};
    submitDesc.commandEncoders = &encoder;
    submitDesc.commandEncoderCount = 1;
    submitDesc.signalFence = fence;
    ASSERT_EQ(gfxQueueSubmit(queue, &submitDesc), GFX_RESULT_SUCCESS);
    ASSERT_EQ(gfxFenceWait(fence, GFX_TIMEOUT_INFINITE), GFX_RESULT_SUCCESS);

    void* mapped = nullptr;
    ASSERT_EQ(gfxBufferMap(readback, 0, readbackDesc.size, &mapped), GFX_RESULT_SUCCESS);
    const auto* bytes = static_cast<const uint8_t*>(mapped);
    EXPECT_EQ(bytes[0], 0x11); // outside the patch: must survive the partial write
    EXPECT_EQ(bytes[(kSize - 1) * kBytesPerRow + (kSize - 1) * 4], 0x11);
    EXPECT_EQ(bytes[16 * kBytesPerRow + 16 * 4], 0x22); // inside the patch
    ASSERT_EQ(gfxBufferUnmap(readback), GFX_RESULT_SUCCESS);

    gfxFenceDestroy(fence);
    gfxCommandEncoderDestroy(encoder);
    gfxBufferDestroy(readback);
    gfxTextureDestroy(texture);
}

// Test: A single-row copy may be tightly packed even when the row is not 256-byte aligned
TEST_P(GfxQueueTest, CopySingleRowTightlyPacked)
{
    GfxQueue queue = nullptr;
    ASSERT_EQ(gfxDeviceGetQueue(device, &queue), GFX_RESULT_SUCCESS);

    constexpr uint32_t kWidth = 50; // 200-byte row
    constexpr uint32_t kRowBytes = kWidth * 4;

    GfxTextureDescriptor textureDesc = {};
    textureDesc.type = GFX_TEXTURE_TYPE_2D;
    textureDesc.size = { kWidth, 1, 1 };
    textureDesc.arrayLayerCount = 1;
    textureDesc.mipLevelCount = 1;
    textureDesc.sampleCount = GFX_SAMPLE_COUNT_1;
    textureDesc.format = GFX_FORMAT_R8G8B8A8_UNORM;
    textureDesc.usage = GFX_FLAGS(GFX_TEXTURE_USAGE_COPY_DST | GFX_TEXTURE_USAGE_COPY_SRC);
    GfxTexture texture = nullptr;
    ASSERT_EQ(gfxDeviceCreateTexture(device, &textureDesc, &texture), GFX_RESULT_SUCCESS);

    std::vector<uint8_t> pixels(kRowBytes);
    for (uint32_t i = 0; i < kRowBytes; ++i) {
        pixels[i] = static_cast<uint8_t>(i);
    }
    GfxWriteTextureDescriptor writeDesc = {};
    writeDesc.texture = texture;
    writeDesc.extent = { kWidth, 1, 1 };
    writeDesc.finalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
    ASSERT_EQ(gfxQueueWriteTexture(queue, &writeDesc, pixels.data(), pixels.size()), GFX_RESULT_SUCCESS);

    GfxBufferDescriptor readbackDesc = {};
    readbackDesc.size = kRowBytes;
    readbackDesc.usage = GFX_FLAGS(GFX_BUFFER_USAGE_MAP_READ | GFX_BUFFER_USAGE_COPY_DST);
    readbackDesc.memoryProperties = GFX_FLAGS(GFX_MEMORY_PROPERTY_HOST_VISIBLE | GFX_MEMORY_PROPERTY_HOST_COHERENT);
    GfxBuffer readback = nullptr;
    ASSERT_EQ(gfxDeviceCreateBuffer(device, &readbackDesc, &readback), GFX_RESULT_SUCCESS);

    GfxCommandEncoder encoder = nullptr;
    GfxCommandEncoderDescriptor encoderDesc = {};
    ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &encoderDesc, &encoder), GFX_RESULT_SUCCESS);

    GfxCopyTextureToBufferDescriptor copyDesc = {};
    copyDesc.source = texture;
    copyDesc.destination = readback;
    copyDesc.extent = { kWidth, 1, 1 };
    copyDesc.mipLevelCount = 1;
    copyDesc.finalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
    ASSERT_EQ(gfxCommandEncoderCopyTextureToBuffer(encoder, &copyDesc), GFX_RESULT_SUCCESS);
    ASSERT_EQ(gfxCommandEncoderEnd(encoder), GFX_RESULT_SUCCESS);

    GfxFenceDescriptor fenceDesc = {};
    GfxFence fence = nullptr;
    ASSERT_EQ(gfxDeviceCreateFence(device, &fenceDesc, &fence), GFX_RESULT_SUCCESS);

    GfxSubmitDescriptor submitDesc = {};
    submitDesc.commandEncoders = &encoder;
    submitDesc.commandEncoderCount = 1;
    submitDesc.signalFence = fence;
    ASSERT_EQ(gfxQueueSubmit(queue, &submitDesc), GFX_RESULT_SUCCESS);
    ASSERT_EQ(gfxFenceWait(fence, GFX_TIMEOUT_INFINITE), GFX_RESULT_SUCCESS);

    void* mapped = nullptr;
    ASSERT_EQ(gfxBufferMap(readback, 0, readbackDesc.size, &mapped), GFX_RESULT_SUCCESS);
    EXPECT_EQ(std::memcmp(mapped, pixels.data(), kRowBytes), 0);
    ASSERT_EQ(gfxBufferUnmap(readback), GFX_RESULT_SUCCESS);

    gfxFenceDestroy(fence);
    gfxCommandEncoderDestroy(encoder);
    gfxBufferDestroy(readback);
    gfxTextureDestroy(texture);
}

// Test: Queue write buffer with NULL queue
TEST_P(GfxQueueTest, WriteBufferWithNullQueue)
{
    uint32_t data = 42;
    GfxResult result = gfxQueueWriteBuffer(nullptr, nullptr, 0, &data, sizeof(data));
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

// Test: Queue write buffer with NULL buffer
TEST_P(GfxQueueTest, WriteBufferWithNullBuffer)
{
    GfxQueue queue = nullptr;
    GfxResult result = gfxDeviceGetQueue(device, &queue);
    ASSERT_EQ(result, GFX_RESULT_SUCCESS);

    uint32_t data = 42;
    result = gfxQueueWriteBuffer(queue, nullptr, 0, &data, sizeof(data));
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

// Test: Queue write buffer with NULL data
TEST_P(GfxQueueTest, WriteBufferWithNullData)
{
    GfxQueue queue = nullptr;
    GfxResult result = gfxDeviceGetQueue(device, &queue);
    ASSERT_EQ(result, GFX_RESULT_SUCCESS);

    // Create a small buffer
    GfxBufferDescriptor bufferDesc = {};
    bufferDesc.label = "Test Buffer";
    bufferDesc.size = 256;
    bufferDesc.usage = GFX_BUFFER_USAGE_COPY_DST;
    bufferDesc.memoryProperties = GFX_MEMORY_PROPERTY_DEVICE_LOCAL;

    GfxBuffer buffer = nullptr;
    result = gfxDeviceCreateBuffer(device, &bufferDesc, &buffer);
    ASSERT_EQ(result, GFX_RESULT_SUCCESS);

    result = gfxQueueWriteBuffer(queue, buffer, 0, nullptr, 256);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);

    gfxBufferDestroy(buffer);
}

// Test: Queue write buffer is rejected while the buffer is mapped
TEST_P(GfxQueueTest, WriteBufferWhileMapped)
{
    GfxQueue queue = nullptr;
    ASSERT_EQ(gfxDeviceGetQueue(device, &queue), GFX_RESULT_SUCCESS);

    GfxBufferDescriptor bufferDesc = {};
    bufferDesc.size = 256;
    bufferDesc.usage = GFX_FLAGS(GFX_BUFFER_USAGE_MAP_READ | GFX_BUFFER_USAGE_COPY_DST);
    bufferDesc.memoryProperties = GFX_FLAGS(GFX_MEMORY_PROPERTY_HOST_VISIBLE | GFX_MEMORY_PROPERTY_HOST_COHERENT);

    GfxBuffer buffer = nullptr;
    ASSERT_EQ(gfxDeviceCreateBuffer(device, &bufferDesc, &buffer), GFX_RESULT_SUCCESS);

    const uint32_t data = 42;
    void* mapped = nullptr;
    ASSERT_EQ(gfxBufferMap(buffer, 0, bufferDesc.size, &mapped), GFX_RESULT_SUCCESS);
    EXPECT_EQ(gfxQueueWriteBuffer(queue, buffer, 0, &data, sizeof(data)), GFX_RESULT_ERROR_INVALID_ARGUMENT);
    ASSERT_EQ(gfxBufferUnmap(buffer), GFX_RESULT_SUCCESS);

    EXPECT_EQ(gfxQueueWriteBuffer(queue, buffer, 0, &data, sizeof(data)), GFX_RESULT_SUCCESS);

    gfxQueueWaitIdle(queue);
    gfxBufferDestroy(buffer);
}

// Test: A buffer write stays within the buffer
TEST_P(GfxQueueTest, WriteBufferRejectsRangesPastTheBuffer)
{
    GfxQueue queue = nullptr;
    ASSERT_EQ(gfxDeviceGetQueue(device, &queue), GFX_RESULT_SUCCESS);

    GfxBufferDescriptor bufferDesc = {};
    bufferDesc.size = 256;
    bufferDesc.usage = GFX_BUFFER_USAGE_COPY_DST;
    bufferDesc.memoryProperties = GFX_MEMORY_PROPERTY_DEVICE_LOCAL;
    GfxBuffer buffer = nullptr;
    ASSERT_EQ(gfxDeviceCreateBuffer(device, &bufferDesc, &buffer), GFX_RESULT_SUCCESS);

    const std::vector<uint8_t> data(256);
    EXPECT_EQ(gfxQueueWriteBuffer(queue, buffer, 0, data.data(), data.size()), GFX_RESULT_SUCCESS);
    EXPECT_EQ(gfxQueueWriteBuffer(queue, buffer, 4, data.data(), data.size()), GFX_RESULT_ERROR_INVALID_ARGUMENT);
    EXPECT_EQ(gfxQueueWriteBuffer(queue, buffer, UINT64_MAX - 3, data.data(), 8), GFX_RESULT_ERROR_INVALID_ARGUMENT); // the end wraps around

    gfxQueueWaitIdle(queue);
    gfxBufferDestroy(buffer);
}

// Test: Queue write buffer
TEST_P(GfxQueueTest, WriteBuffer)
{
    GfxQueue queue = nullptr;
    GfxResult result = gfxDeviceGetQueue(device, &queue);
    ASSERT_EQ(result, GFX_RESULT_SUCCESS);

    // Create a buffer
    GfxBufferDescriptor bufferDesc = {};
    bufferDesc.label = "Test Buffer";
    bufferDesc.size = 256;
    bufferDesc.usage = GFX_BUFFER_USAGE_COPY_DST;
    bufferDesc.memoryProperties = GFX_MEMORY_PROPERTY_DEVICE_LOCAL;

    GfxBuffer buffer = nullptr;
    result = gfxDeviceCreateBuffer(device, &bufferDesc, &buffer);
    ASSERT_EQ(result, GFX_RESULT_SUCCESS);

    // Write data to buffer
    uint32_t data[64];
    for (int i = 0; i < 64; i++) {
        data[i] = i;
    }

    result = gfxQueueWriteBuffer(queue, buffer, 0, data, sizeof(data));
    EXPECT_EQ(result, GFX_RESULT_SUCCESS);

    gfxBufferDestroy(buffer);
}

// Test: Queue wait idle with NULL queue
TEST_P(GfxQueueTest, WaitIdleWithNullQueue)
{
    GfxResult result = gfxQueueWaitIdle(nullptr);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

// Test: Queue wait idle
TEST_P(GfxQueueTest, WaitIdle)
{
    GfxQueue queue = nullptr;
    GfxResult result = gfxDeviceGetQueue(device, &queue);
    ASSERT_EQ(result, GFX_RESULT_SUCCESS);

    result = gfxQueueWaitIdle(queue);
    EXPECT_EQ(result, GFX_RESULT_SUCCESS);
}

// Test: Queue write buffer with offset
TEST_P(GfxQueueTest, WriteBufferWithOffset)
{
    GfxQueue queue = nullptr;
    GfxResult result = gfxDeviceGetQueue(device, &queue);
    ASSERT_EQ(result, GFX_RESULT_SUCCESS);

    // Create a buffer
    GfxBufferDescriptor bufferDesc = {};
    bufferDesc.label = "Test Buffer";
    bufferDesc.size = 256;
    bufferDesc.usage = GFX_BUFFER_USAGE_COPY_DST;
    bufferDesc.memoryProperties = GFX_MEMORY_PROPERTY_DEVICE_LOCAL;

    GfxBuffer buffer = nullptr;
    result = gfxDeviceCreateBuffer(device, &bufferDesc, &buffer);
    ASSERT_EQ(result, GFX_RESULT_SUCCESS);

    // Write data at offset 64
    uint32_t data[16];
    for (int i = 0; i < 16; i++) {
        data[i] = i + 100;
    }

    result = gfxQueueWriteBuffer(queue, buffer, 64, data, sizeof(data));
    EXPECT_EQ(result, GFX_RESULT_SUCCESS);

    gfxBufferDestroy(buffer);
}

// Test: Get queue info
TEST_P(GfxQueueTest, GetQueueInfo)
{
    GfxQueue queue = nullptr;
    GfxResult result = gfxDeviceGetQueue(device, &queue);
    ASSERT_EQ(result, GFX_RESULT_SUCCESS);
    ASSERT_NE(queue, nullptr);

    GfxQueueInfo info = {};
    result = gfxQueueGetInfo(queue, &info);
    EXPECT_EQ(result, GFX_RESULT_SUCCESS);
}

// Test: Get queue info with null queue
TEST_P(GfxQueueTest, GetQueueInfoNullQueue)
{
    GfxQueueInfo info = {};
    GfxResult result = gfxQueueGetInfo(nullptr, &info);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

// Test: Get queue info with null output
TEST_P(GfxQueueTest, GetQueueInfoNullOutput)
{
    GfxQueue queue = nullptr;
    GfxResult result = gfxDeviceGetQueue(device, &queue);
    ASSERT_EQ(result, GFX_RESULT_SUCCESS);

    result = gfxQueueGetInfo(queue, nullptr);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

// Test: Get queue native handle
TEST_P(GfxQueueTest, GetNativeHandle)
{
    SKIP_NATIVE_HANDLES_ON_REMOTE();

    GfxQueue queue = nullptr;
    GfxResult result = gfxDeviceGetQueue(device, &queue);
    ASSERT_EQ(result, GFX_RESULT_SUCCESS);
    ASSERT_NE(queue, nullptr);

    void* handle = nullptr;
    result = gfxQueueGetNativeHandle(queue, &handle);
    EXPECT_EQ(result, GFX_RESULT_SUCCESS);
    EXPECT_NE(handle, nullptr);
}

// Test: Get queue native handle with null queue
TEST_P(GfxQueueTest, GetNativeHandleNullQueue)
{
    void* handle = nullptr;
    GfxResult result = gfxQueueGetNativeHandle(nullptr, &handle);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

// Test: Get queue native handle with null output
TEST_P(GfxQueueTest, GetNativeHandleNullOutput)
{
    GfxQueue queue = nullptr;
    GfxResult result = gfxDeviceGetQueue(device, &queue);
    ASSERT_EQ(result, GFX_RESULT_SUCCESS);

    result = gfxQueueGetNativeHandle(queue, nullptr);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

// ===========================================================================
// Test Instantiation
// ===========================================================================

INSTANTIATE_TEST_SUITE_P(
    AllBackends,
    GfxQueueTest,
    testing::ValuesIn(getActiveBackends()),
    convertTestParamToString);

} // namespace
