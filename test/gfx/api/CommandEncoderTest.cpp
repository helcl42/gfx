#include "CommonTest.h"

#include <algorithm>
#include <cstring>
#include <vector>

// C API tests compiled with C++ for GoogleTest compatibility

// ===========================================================================
// Parameterized Tests - Run on both Vulkan and WebGPU backends
// ===========================================================================

namespace {

class GfxCommandEncoderTest : public testing::TestWithParam<GfxBackend> {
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

// NULL parameter validation tests
TEST_P(GfxCommandEncoderTest, CreateCommandEncoderWithNullDevice)
{
    GfxCommandEncoder encoder = nullptr;
    GfxCommandEncoderDescriptor desc = {};
    desc.label = "test_encoder";

    GfxResult result = gfxDeviceCreateCommandEncoder(nullptr, &desc, &encoder);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

TEST_P(GfxCommandEncoderTest, CreateCommandEncoderWithNullDescriptor)
{
    GfxCommandEncoder encoder = nullptr;

    GfxResult result = gfxDeviceCreateCommandEncoder(device, nullptr, &encoder);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

TEST_P(GfxCommandEncoderTest, CreateCommandEncoderWithNullOutput)
{
    GfxCommandEncoderDescriptor desc = {};
    desc.label = "test_encoder";

    GfxResult result = gfxDeviceCreateCommandEncoder(device, &desc, nullptr);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

// Basic functionality tests
TEST_P(GfxCommandEncoderTest, CreateCommandEncoder)
{
    GfxCommandEncoder encoder = nullptr;
    GfxCommandEncoderDescriptor desc = {};
    desc.label = "test_encoder";

    GfxResult result = gfxDeviceCreateCommandEncoder(device, &desc, &encoder);
    EXPECT_EQ(result, GFX_RESULT_SUCCESS);
    EXPECT_NE(encoder, nullptr);

    gfxCommandEncoderDestroy(encoder);
}

TEST_P(GfxCommandEncoderTest, CreateCommandEncoderWithoutLabel)
{
    GfxCommandEncoder encoder = nullptr;
    GfxCommandEncoderDescriptor desc = {};
    desc.label = nullptr;

    GfxResult result = gfxDeviceCreateCommandEncoder(device, &desc, &encoder);
    EXPECT_EQ(result, GFX_RESULT_SUCCESS);
    EXPECT_NE(encoder, nullptr);

    gfxCommandEncoderDestroy(encoder);
}

TEST_P(GfxCommandEncoderTest, CreateCommandEncoderForQueue)
{
    GfxQueue queue = nullptr;
    ASSERT_EQ(gfxDeviceGetQueue(device, &queue), GFX_RESULT_SUCCESS);

    GfxCommandEncoderDescriptor desc = {};
    desc.queue = queue;
    GfxCommandEncoder encoder = nullptr;
    ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &desc, &encoder), GFX_RESULT_SUCCESS);
    ASSERT_EQ(gfxCommandEncoderEnd(encoder), GFX_RESULT_SUCCESS);

    GfxSubmitDescriptor submitDesc = {};
    submitDesc.commandEncoders = &encoder;
    submitDesc.commandEncoderCount = 1;
    EXPECT_EQ(gfxQueueSubmit(queue, &submitDesc), GFX_RESULT_SUCCESS);

    gfxQueueWaitIdle(queue);
    gfxCommandEncoderDestroy(encoder);
}

TEST_P(GfxCommandEncoderTest, CreateCommandEncoderRejectsQueueOfAnotherDevice)
{
    // WebGPU cannot create two devices from one adapter
    const char* extensions[] = { GFX_INSTANCE_EXTENSION_DEBUG };
    GfxInstanceDescriptor instDesc = {};
    instDesc.sType = GFX_STRUCTURE_TYPE_INSTANCE_DESCRIPTOR;
    instDesc.backend = backend;
    instDesc.enabledExtensions = extensions;
    instDesc.enabledExtensionCount = 1;
    GfxInstance otherInstance = nullptr;
    ASSERT_EQ(gfxCreateInstance(&instDesc, &otherInstance), GFX_RESULT_SUCCESS);
    GfxAdapterDescriptor adapterDesc = {};
    adapterDesc.sType = GFX_STRUCTURE_TYPE_ADAPTER_DESCRIPTOR;
    GfxAdapter otherAdapter = nullptr;
    ASSERT_EQ(gfxInstanceRequestAdapter(otherInstance, &adapterDesc, &otherAdapter), GFX_RESULT_SUCCESS);
    GfxDeviceDescriptor deviceDesc = {};
    deviceDesc.sType = GFX_STRUCTURE_TYPE_DEVICE_DESCRIPTOR;
    GfxDevice otherDevice = nullptr;
    ASSERT_EQ(gfxAdapterCreateDevice(otherAdapter, &deviceDesc, &otherDevice), GFX_RESULT_SUCCESS);
    GfxQueue otherQueue = nullptr;
    ASSERT_EQ(gfxDeviceGetQueue(otherDevice, &otherQueue), GFX_RESULT_SUCCESS);

    GfxCommandEncoderDescriptor desc = {};
    desc.queue = otherQueue;
    GfxCommandEncoder encoder = nullptr;
    EXPECT_EQ(gfxDeviceCreateCommandEncoder(device, &desc, &encoder), GFX_RESULT_ERROR_INVALID_ARGUMENT);

    gfxDeviceDestroy(otherDevice);
    gfxInstanceDestroy(otherInstance);
}

TEST_P(GfxCommandEncoderTest, DestroyNullCommandEncoder)
{
    GfxResult result = gfxCommandEncoderDestroy(nullptr);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

TEST_P(GfxCommandEncoderTest, DestroyCommandEncoder)
{
    GfxCommandEncoder encoder = nullptr;
    GfxCommandEncoderDescriptor desc = {};
    desc.label = "test_encoder";

    ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &desc, &encoder), GFX_RESULT_SUCCESS);

    GfxResult result = gfxCommandEncoderDestroy(encoder);
    EXPECT_EQ(result, GFX_RESULT_SUCCESS);
}

// Copy operations tests
TEST_P(GfxCommandEncoderTest, CopyBufferToBufferWithNullEncoder)
{
    GfxCopyBufferToBufferDescriptor copyDesc = {};

    GfxResult result = gfxCommandEncoderCopyBufferToBuffer(nullptr, &copyDesc);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

TEST_P(GfxCommandEncoderTest, CopyBufferToBufferWithNullDescriptor)
{
    GfxCommandEncoder encoder = nullptr;
    GfxCommandEncoderDescriptor desc = {};
    desc.label = "test_encoder";
    ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &desc, &encoder), GFX_RESULT_SUCCESS);

    GfxResult result = gfxCommandEncoderCopyBufferToBuffer(encoder, nullptr);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);

    gfxCommandEncoderDestroy(encoder);
}

TEST_P(GfxCommandEncoderTest, CopyBufferToBuffer)
{
    // Create buffers
    GfxBufferDescriptor srcBufferDesc = {};
    srcBufferDesc.label = "source_buffer";
    srcBufferDesc.size = 256;
    srcBufferDesc.usage = GFX_BUFFER_USAGE_COPY_SRC;
    srcBufferDesc.memoryProperties = GFX_MEMORY_PROPERTY_DEVICE_LOCAL;
    GfxBuffer srcBuffer = nullptr;
    ASSERT_EQ(gfxDeviceCreateBuffer(device, &srcBufferDesc, &srcBuffer), GFX_RESULT_SUCCESS);

    GfxBufferDescriptor dstBufferDesc = {};
    dstBufferDesc.label = "destination_buffer";
    dstBufferDesc.size = 256;
    dstBufferDesc.usage = GFX_BUFFER_USAGE_COPY_DST;
    dstBufferDesc.memoryProperties = GFX_MEMORY_PROPERTY_DEVICE_LOCAL;
    GfxBuffer dstBuffer = nullptr;
    ASSERT_EQ(gfxDeviceCreateBuffer(device, &dstBufferDesc, &dstBuffer), GFX_RESULT_SUCCESS);

    // Create command encoder
    GfxCommandEncoder encoder = nullptr;
    GfxCommandEncoderDescriptor encoderDesc = {};
    encoderDesc.label = "copy_encoder";
    ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &encoderDesc, &encoder), GFX_RESULT_SUCCESS);

    // Set up copy operation
    GfxCopyBufferToBufferDescriptor copyDesc = {};
    copyDesc.source = srcBuffer;
    copyDesc.sourceOffset = 0;
    copyDesc.destination = dstBuffer;
    copyDesc.destinationOffset = 0;
    copyDesc.size = 256;

    // Test that copy operation succeeds
    GfxResult result = gfxCommandEncoderCopyBufferToBuffer(encoder, &copyDesc);
    EXPECT_EQ(result, GFX_RESULT_SUCCESS);

    gfxCommandEncoderDestroy(encoder);
    gfxBufferDestroy(srcBuffer);
    gfxBufferDestroy(dstBuffer);
}

// GFX_WHOLE_SIZE must copy the rest of the source from sourceOffset (not a zero-length copy).
TEST_P(GfxCommandEncoderTest, CopyBufferToBufferWholeSizeCopiesRest)
{
    GfxQueue queue = nullptr;
    ASSERT_EQ(gfxDeviceGetQueue(device, &queue), GFX_RESULT_SUCCESS);

    constexpr uint64_t kSize = 256;
    constexpr uint64_t kOffset = 64; // copy [kOffset, kSize) via GFX_WHOLE_SIZE -> kSize - kOffset bytes

    GfxBufferDescriptor srcDesc = {};
    srcDesc.size = kSize;
    srcDesc.usage = GFX_FLAGS(GFX_BUFFER_USAGE_MAP_WRITE | GFX_BUFFER_USAGE_COPY_SRC);
    srcDesc.memoryProperties = GFX_FLAGS(GFX_MEMORY_PROPERTY_HOST_VISIBLE | GFX_MEMORY_PROPERTY_HOST_COHERENT);
    GfxBuffer src = nullptr;
    ASSERT_EQ(gfxDeviceCreateBuffer(device, &srcDesc, &src), GFX_RESULT_SUCCESS);

    GfxBufferDescriptor dstDesc = {};
    dstDesc.size = kSize;
    dstDesc.usage = GFX_FLAGS(GFX_BUFFER_USAGE_MAP_READ | GFX_BUFFER_USAGE_COPY_DST);
    dstDesc.memoryProperties = GFX_FLAGS(GFX_MEMORY_PROPERTY_HOST_VISIBLE | GFX_MEMORY_PROPERTY_HOST_COHERENT);
    GfxBuffer dst = nullptr;
    ASSERT_EQ(gfxDeviceCreateBuffer(device, &dstDesc, &dst), GFX_RESULT_SUCCESS);

    // Seed the source with a known per-byte pattern.
    void* srcPtr = nullptr;
    ASSERT_EQ(gfxBufferMap(src, 0, kSize, &srcPtr), GFX_RESULT_SUCCESS);
    auto* srcBytes = static_cast<uint8_t*>(srcPtr);
    for (uint64_t i = 0; i < kSize; ++i) {
        srcBytes[i] = static_cast<uint8_t>((i * 7 + 3) & 0xFF);
    }
    ASSERT_EQ(gfxBufferUnmap(src), GFX_RESULT_SUCCESS);

    GfxCommandEncoder encoder = nullptr;
    GfxCommandEncoderDescriptor encoderDesc = {};
    ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &encoderDesc, &encoder), GFX_RESULT_SUCCESS);

    GfxCopyBufferToBufferDescriptor copyDesc = {};
    copyDesc.source = src;
    copyDesc.sourceOffset = kOffset;
    copyDesc.destination = dst;
    copyDesc.destinationOffset = 0;
    copyDesc.size = GFX_WHOLE_SIZE; // resolves to kSize - kOffset
    ASSERT_EQ(gfxCommandEncoderCopyBufferToBuffer(encoder, &copyDesc), GFX_RESULT_SUCCESS);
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

    // The whole tail of the source must have landed at the start of the destination.
    void* dstPtr = nullptr;
    ASSERT_EQ(gfxBufferMap(dst, 0, kSize, &dstPtr), GFX_RESULT_SUCCESS);
    auto* dstBytes = static_cast<uint8_t*>(dstPtr);
    for (uint64_t i = 0; i < kSize - kOffset; ++i) {
        EXPECT_EQ(dstBytes[i], static_cast<uint8_t>(((i + kOffset) * 7 + 3) & 0xFF)) << "mismatch at byte " << i;
    }
    ASSERT_EQ(gfxBufferUnmap(dst), GFX_RESULT_SUCCESS);

    gfxFenceDestroy(fence);
    gfxCommandEncoderDestroy(encoder);
    gfxBufferDestroy(src);
    gfxBufferDestroy(dst);
}

// Lifecycle contract: a fresh encoder records without Begin; after submit + fence wait
// Begin resets it for reuse
TEST_P(GfxCommandEncoderTest, EncoderLifecycleRecordSubmitReuse)
{
    GfxQueue queue = nullptr;
    ASSERT_EQ(gfxDeviceGetQueue(device, &queue), GFX_RESULT_SUCCESS);

    GfxBufferDescriptor srcBufferDesc = {};
    srcBufferDesc.size = 256;
    srcBufferDesc.usage = GFX_BUFFER_USAGE_COPY_SRC;
    srcBufferDesc.memoryProperties = GFX_MEMORY_PROPERTY_DEVICE_LOCAL;
    GfxBuffer srcBuffer = nullptr;
    ASSERT_EQ(gfxDeviceCreateBuffer(device, &srcBufferDesc, &srcBuffer), GFX_RESULT_SUCCESS);

    GfxBufferDescriptor dstBufferDesc = {};
    dstBufferDesc.size = 256;
    dstBufferDesc.usage = GFX_BUFFER_USAGE_COPY_DST;
    dstBufferDesc.memoryProperties = GFX_MEMORY_PROPERTY_DEVICE_LOCAL;
    GfxBuffer dstBuffer = nullptr;
    ASSERT_EQ(gfxDeviceCreateBuffer(device, &dstBufferDesc, &dstBuffer), GFX_RESULT_SUCCESS);

    GfxCommandEncoder encoder = nullptr;
    GfxCommandEncoderDescriptor encoderDesc = {};
    encoderDesc.label = "lifecycle_encoder";
    ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &encoderDesc, &encoder), GFX_RESULT_SUCCESS);

    GfxFenceDescriptor fenceDesc = {};
    GfxFence fence = nullptr;
    ASSERT_EQ(gfxDeviceCreateFence(device, &fenceDesc, &fence), GFX_RESULT_SUCCESS);

    GfxCopyBufferToBufferDescriptor copyDesc = {};
    copyDesc.source = srcBuffer;
    copyDesc.destination = dstBuffer;
    copyDesc.size = 256;

    for (int i = 0; i < 3; ++i) {
        if (i > 0) {
            // Reuse: reset the encoder once the previous submission completed
            ASSERT_EQ(gfxCommandEncoderBegin(encoder), GFX_RESULT_SUCCESS);
        }
        // A fresh (or re-begun) encoder records without any further setup
        ASSERT_EQ(gfxCommandEncoderCopyBufferToBuffer(encoder, &copyDesc), GFX_RESULT_SUCCESS);
        ASSERT_EQ(gfxCommandEncoderEnd(encoder), GFX_RESULT_SUCCESS);

        GfxSubmitDescriptor submitDesc = {};
        submitDesc.commandEncoders = &encoder;
        submitDesc.commandEncoderCount = 1;
        submitDesc.signalFence = fence;
        ASSERT_EQ(gfxQueueSubmit(queue, &submitDesc), GFX_RESULT_SUCCESS);

        ASSERT_EQ(gfxFenceWait(fence, GFX_TIMEOUT_INFINITE), GFX_RESULT_SUCCESS);
        ASSERT_EQ(gfxFenceReset(fence), GFX_RESULT_SUCCESS);
    }

    gfxFenceDestroy(fence);
    gfxCommandEncoderDestroy(encoder);
    gfxBufferDestroy(srcBuffer);
    gfxBufferDestroy(dstBuffer);
}

// A buffer copy stays within both buffers; GFX_WHOLE_SIZE takes the rest of the source
TEST_P(GfxCommandEncoderTest, CopyBufferToBufferRejectsRangesPastEitherBuffer)
{
    GfxBufferDescriptor bufferDesc = {};
    bufferDesc.size = 256;
    bufferDesc.usage = GFX_FLAGS(GFX_BUFFER_USAGE_COPY_SRC | GFX_BUFFER_USAGE_COPY_DST);
    bufferDesc.memoryProperties = GFX_MEMORY_PROPERTY_DEVICE_LOCAL;
    GfxBuffer source = nullptr;
    ASSERT_EQ(gfxDeviceCreateBuffer(device, &bufferDesc, &source), GFX_RESULT_SUCCESS);
    bufferDesc.size = 128;
    GfxBuffer destination = nullptr;
    ASSERT_EQ(gfxDeviceCreateBuffer(device, &bufferDesc, &destination), GFX_RESULT_SUCCESS);

    // One encoder per copy: copies recorded together would race on the destination
    const auto expectCopy = [&](uint64_t sourceOffset, uint64_t destinationOffset, uint64_t size, GfxResult expected) {
        GfxCommandEncoderDescriptor encoderDesc = {};
        GfxCommandEncoder encoder = nullptr;
        ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &encoderDesc, &encoder), GFX_RESULT_SUCCESS);
        const GfxCopyBufferToBufferDescriptor copy = { source, sourceOffset, destination, destinationOffset, size };
        EXPECT_EQ(gfxCommandEncoderCopyBufferToBuffer(encoder, &copy), expected) << sourceOffset << " " << destinationOffset << " " << size;
        gfxCommandEncoderDestroy(encoder);
    };
    expectCopy(128, 0, 128, GFX_RESULT_SUCCESS);
    expectCopy(132, 0, 128, GFX_RESULT_ERROR_INVALID_ARGUMENT); // past the source
    expectCopy(0, 4, 128, GFX_RESULT_ERROR_INVALID_ARGUMENT); // past the destination
    expectCopy(UINT64_MAX - 3, 0, 8, GFX_RESULT_ERROR_INVALID_ARGUMENT); // the end wraps around
    expectCopy(128, 0, GFX_WHOLE_SIZE, GFX_RESULT_SUCCESS);
    expectCopy(0, 0, GFX_WHOLE_SIZE, GFX_RESULT_ERROR_INVALID_ARGUMENT); // 256 bytes into 128
    expectCopy(256, 0, GFX_WHOLE_SIZE, GFX_RESULT_ERROR_INVALID_ARGUMENT); // nothing left

    gfxBufferDestroy(destination);
    gfxBufferDestroy(source);
}

TEST_P(GfxCommandEncoderTest, CopyBufferToTextureWithNullEncoder)
{
    GfxCopyBufferToTextureDescriptor copyDesc = {};

    GfxResult result = gfxCommandEncoderCopyBufferToTexture(nullptr, &copyDesc);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

TEST_P(GfxCommandEncoderTest, CopyBufferToTextureWithNullDescriptor)
{
    GfxCommandEncoder encoder = nullptr;
    GfxCommandEncoderDescriptor desc = {};
    desc.label = "test_encoder";
    ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &desc, &encoder), GFX_RESULT_SUCCESS);

    GfxResult result = gfxCommandEncoderCopyBufferToTexture(encoder, nullptr);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);

    gfxCommandEncoderDestroy(encoder);
}

TEST_P(GfxCommandEncoderTest, CopyTextureToBufferWithNullEncoder)
{
    GfxCopyTextureToBufferDescriptor copyDesc = {};

    GfxResult result = gfxCommandEncoderCopyTextureToBuffer(nullptr, &copyDesc);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

TEST_P(GfxCommandEncoderTest, CopyTextureToBufferWithNullDescriptor)
{
    GfxCommandEncoder encoder = nullptr;
    GfxCommandEncoderDescriptor desc = {};
    desc.label = "test_encoder";
    ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &desc, &encoder), GFX_RESULT_SUCCESS);

    GfxResult result = gfxCommandEncoderCopyTextureToBuffer(encoder, nullptr);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);

    gfxCommandEncoderDestroy(encoder);
}

// The row pitch of buffer<->texture copies is a multiple of 256 bytes; 0 rounds the packed row up to one
TEST_P(GfxCommandEncoderTest, BufferTextureCopiesTakeAlignedRowPitch)
{
    GfxTextureDescriptor textureDesc = {};
    textureDesc.type = GFX_TEXTURE_TYPE_2D;
    textureDesc.size = { 100, 100, 1 }; // 400-byte rows
    textureDesc.arrayLayerCount = 1;
    textureDesc.mipLevelCount = 1;
    textureDesc.sampleCount = GFX_SAMPLE_COUNT_1;
    textureDesc.format = GFX_FORMAT_R8G8B8A8_UNORM;
    textureDesc.usage = GFX_FLAGS(GFX_TEXTURE_USAGE_COPY_DST | GFX_TEXTURE_USAGE_COPY_SRC);
    GfxTexture texture = nullptr;
    ASSERT_EQ(gfxDeviceCreateTexture(device, &textureDesc, &texture), GFX_RESULT_SUCCESS);

    GfxBufferDescriptor bufferDesc = {};
    bufferDesc.size = 512 * 100;
    bufferDesc.usage = GFX_FLAGS(GFX_BUFFER_USAGE_COPY_SRC | GFX_BUFFER_USAGE_COPY_DST);
    bufferDesc.memoryProperties = GFX_MEMORY_PROPERTY_DEVICE_LOCAL;
    GfxBuffer buffer = nullptr;
    ASSERT_EQ(gfxDeviceCreateBuffer(device, &bufferDesc, &buffer), GFX_RESULT_SUCCESS);

    GfxCopyBufferToTextureDescriptor upload = {};
    upload.source = buffer;
    upload.destination = texture;
    upload.extent = { 100, 100, 1 };
    upload.mipLevelCount = 1;
    upload.finalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;

    GfxCopyTextureToBufferDescriptor readback = {};
    readback.source = texture;
    readback.destination = buffer;
    readback.extent = { 100, 100, 1 };
    readback.mipLevelCount = 1;
    readback.finalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;

    // One encoder per pair: pairs recorded together would race on the shared buffer
    const auto expectCopies = [&](uint32_t bytesPerRow, GfxResult expected) {
        GfxCommandEncoderDescriptor encoderDesc = {};
        GfxCommandEncoder encoder = nullptr;
        ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &encoderDesc, &encoder), GFX_RESULT_SUCCESS);
        upload.bytesPerRow = readback.bytesPerRow = bytesPerRow;
        EXPECT_EQ(gfxCommandEncoderCopyBufferToTexture(encoder, &upload), expected) << bytesPerRow;
        EXPECT_EQ(gfxCommandEncoderCopyTextureToBuffer(encoder, &readback), expected) << bytesPerRow;
        gfxCommandEncoderDestroy(encoder);
    };
    expectCopies(400, GFX_RESULT_ERROR_INVALID_ARGUMENT);
    expectCopies(0, GFX_RESULT_SUCCESS);
    expectCopies(512, GFX_RESULT_SUCCESS);

    gfxBufferDestroy(buffer);
    gfxTextureDestroy(texture);
}

// All levels of a layered texture go buffer -> texture -> texture -> buffer, each level's rows padded to 256 bytes
TEST_P(GfxCommandEncoderTest, CopiesCoverMipLevels)
{
    GfxQueue queue = nullptr;
    ASSERT_EQ(gfxDeviceGetQueue(device, &queue), GFX_RESULT_SUCCESS);

    constexpr uint32_t kSize = 32;
    constexpr uint32_t kLevels = 6;
    constexpr uint32_t kLayers = 2;
    constexpr uint32_t kRowPitch = 256; // every level's packed row (at most 128 bytes) rounds up to 256
    GfxTextureDescriptor textureDesc = {};
    textureDesc.type = GFX_TEXTURE_TYPE_2D;
    textureDesc.size = { kSize, kSize, 1 };
    textureDesc.arrayLayerCount = kLayers;
    textureDesc.mipLevelCount = kLevels;
    textureDesc.sampleCount = GFX_SAMPLE_COUNT_1;
    textureDesc.format = GFX_FORMAT_R8G8B8A8_UNORM;
    textureDesc.usage = GFX_FLAGS(GFX_TEXTURE_USAGE_COPY_SRC | GFX_TEXTURE_USAGE_COPY_DST);
    GfxTexture source = nullptr;
    GfxTexture destination = nullptr;
    ASSERT_EQ(gfxDeviceCreateTexture(device, &textureDesc, &source), GFX_RESULT_SUCCESS);
    ASSERT_EQ(gfxDeviceCreateTexture(device, &textureDesc, &destination), GFX_RESULT_SUCCESS);

    struct Row {
        uint64_t offset;
        uint32_t size;
    };
    std::vector<Row> rows;
    uint64_t size = 0;
    for (uint32_t level = 0; level < kLevels; ++level) {
        const uint32_t extent = kSize >> level;
        for (uint32_t image = 0; image < kLayers * extent; ++image) {
            rows.push_back({ size, extent * 4 });
            size += kRowPitch;
        }
    }
    std::vector<uint8_t> pixels(size);
    for (size_t i = 0; i < pixels.size(); ++i) {
        pixels[i] = static_cast<uint8_t>(i * 7 + i / kRowPitch);
    }

    GfxBufferDescriptor bufferDesc = {};
    bufferDesc.size = size;
    bufferDesc.usage = GFX_FLAGS(GFX_BUFFER_USAGE_COPY_SRC | GFX_BUFFER_USAGE_COPY_DST);
    bufferDesc.memoryProperties = GFX_MEMORY_PROPERTY_DEVICE_LOCAL;
    GfxBuffer upload = nullptr;
    ASSERT_EQ(gfxDeviceCreateBuffer(device, &bufferDesc, &upload), GFX_RESULT_SUCCESS);
    ASSERT_EQ(gfxQueueWriteBuffer(queue, upload, 0, pixels.data(), size), GFX_RESULT_SUCCESS);

    GfxBufferDescriptor readbackDesc = {};
    readbackDesc.size = size;
    readbackDesc.usage = GFX_FLAGS(GFX_BUFFER_USAGE_MAP_READ | GFX_BUFFER_USAGE_COPY_DST);
    readbackDesc.memoryProperties = GFX_FLAGS(GFX_MEMORY_PROPERTY_HOST_VISIBLE | GFX_MEMORY_PROPERTY_HOST_COHERENT);
    GfxBuffer readback = nullptr;
    ASSERT_EQ(gfxDeviceCreateBuffer(device, &readbackDesc, &readback), GFX_RESULT_SUCCESS);

    GfxCommandEncoderDescriptor encoderDesc = {};
    GfxCommandEncoder encoder = nullptr;
    ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &encoderDesc, &encoder), GFX_RESULT_SUCCESS);

    GfxCopyBufferToTextureDescriptor toTexture = {};
    toTexture.source = upload;
    toTexture.destination = source;
    toTexture.extent = { kSize, kSize, kLayers };
    toTexture.mipLevelCount = kLevels;
    toTexture.finalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
    ASSERT_EQ(gfxCommandEncoderCopyBufferToTexture(encoder, &toTexture), GFX_RESULT_SUCCESS);

    GfxCopyTextureToTextureDescriptor textureToTexture = {};
    textureToTexture.source = source;
    textureToTexture.sourceFinalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
    textureToTexture.destination = destination;
    textureToTexture.destinationFinalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
    textureToTexture.extent = { kSize, kSize, kLayers };
    textureToTexture.mipLevelCount = kLevels;
    ASSERT_EQ(gfxCommandEncoderCopyTextureToTexture(encoder, &textureToTexture), GFX_RESULT_SUCCESS);

    GfxCopyTextureToBufferDescriptor toBuffer = {};
    toBuffer.source = destination;
    toBuffer.destination = readback;
    toBuffer.extent = { kSize, kSize, kLayers };
    toBuffer.mipLevelCount = kLevels;
    toBuffer.finalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
    ASSERT_EQ(gfxCommandEncoderCopyTextureToBuffer(encoder, &toBuffer), GFX_RESULT_SUCCESS);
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
    ASSERT_EQ(gfxBufferMap(readback, 0, size, &mapped), GFX_RESULT_SUCCESS);
    const auto* bytes = static_cast<const uint8_t*>(mapped);
    for (const Row& row : rows) {
        ASSERT_EQ(std::memcmp(bytes + row.offset, pixels.data() + row.offset, row.size), 0) << "row at " << row.offset;
    }
    ASSERT_EQ(gfxBufferUnmap(readback), GFX_RESULT_SUCCESS);

    gfxFenceDestroy(fence);
    gfxCommandEncoderDestroy(encoder);
    gfxBufferDestroy(readback);
    gfxBufferDestroy(upload);
    gfxTextureDestroy(destination);
    gfxTextureDestroy(source);
}

// Whole levels of a compressed texture go buffer -> texture -> buffer, down to levels smaller than a block
TEST_P(GfxCommandEncoderTest, CopiesCoverCompressedMipLevels)
{
    bool supported = false;
    ASSERT_EQ(gfxDeviceSupportsFormat(device, GFX_FORMAT_BC1_RGBA_UNORM, &supported), GFX_RESULT_SUCCESS);
    if (!supported) {
        GTEST_SKIP() << "BC texture compression not supported by this device";
    }

    GfxQueue queue = nullptr;
    ASSERT_EQ(gfxDeviceGetQueue(device, &queue), GFX_RESULT_SUCCESS);

    constexpr uint32_t kSize = 16;
    constexpr uint32_t kLevels = 5; // 16, 8, 4, 2 and 1 texels: the last two are one block each
    constexpr uint32_t kBlockBytes = 8;
    constexpr uint32_t kRowPitch = 256;
    GfxTextureDescriptor textureDesc = {};
    textureDesc.type = GFX_TEXTURE_TYPE_2D;
    textureDesc.size = { kSize, kSize, 1 };
    textureDesc.arrayLayerCount = 1;
    textureDesc.mipLevelCount = kLevels;
    textureDesc.sampleCount = GFX_SAMPLE_COUNT_1;
    textureDesc.format = GFX_FORMAT_BC1_RGBA_UNORM;
    textureDesc.usage = GFX_FLAGS(GFX_TEXTURE_USAGE_COPY_SRC | GFX_TEXTURE_USAGE_COPY_DST);
    GfxTexture texture = nullptr;
    ASSERT_EQ(gfxDeviceCreateTexture(device, &textureDesc, &texture), GFX_RESULT_SUCCESS);

    struct Row {
        uint64_t offset;
        uint32_t size;
    };
    std::vector<Row> rows;
    uint64_t size = 0;
    for (uint32_t level = 0; level < kLevels; ++level) {
        const uint32_t blocks = std::max(kSize >> level, 4u) / 4;
        for (uint32_t row = 0; row < blocks; ++row) {
            rows.push_back({ size, blocks * kBlockBytes });
            size += kRowPitch;
        }
    }
    std::vector<uint8_t> blocks(size);
    for (size_t i = 0; i < blocks.size(); ++i) {
        blocks[i] = static_cast<uint8_t>(i * 13 + i / kRowPitch);
    }

    GfxBufferDescriptor bufferDesc = {};
    bufferDesc.size = size;
    bufferDesc.usage = GFX_FLAGS(GFX_BUFFER_USAGE_COPY_SRC | GFX_BUFFER_USAGE_COPY_DST);
    bufferDesc.memoryProperties = GFX_MEMORY_PROPERTY_DEVICE_LOCAL;
    GfxBuffer upload = nullptr;
    ASSERT_EQ(gfxDeviceCreateBuffer(device, &bufferDesc, &upload), GFX_RESULT_SUCCESS);
    ASSERT_EQ(gfxQueueWriteBuffer(queue, upload, 0, blocks.data(), size), GFX_RESULT_SUCCESS);

    GfxBufferDescriptor readbackDesc = {};
    readbackDesc.size = size;
    readbackDesc.usage = GFX_FLAGS(GFX_BUFFER_USAGE_MAP_READ | GFX_BUFFER_USAGE_COPY_DST);
    readbackDesc.memoryProperties = GFX_FLAGS(GFX_MEMORY_PROPERTY_HOST_VISIBLE | GFX_MEMORY_PROPERTY_HOST_COHERENT);
    GfxBuffer readback = nullptr;
    ASSERT_EQ(gfxDeviceCreateBuffer(device, &readbackDesc, &readback), GFX_RESULT_SUCCESS);

    GfxCommandEncoderDescriptor encoderDesc = {};
    GfxCommandEncoder encoder = nullptr;
    ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &encoderDesc, &encoder), GFX_RESULT_SUCCESS);

    GfxCopyBufferToTextureDescriptor toTexture = {};
    toTexture.source = upload;
    toTexture.destination = texture;
    toTexture.extent = { kSize, kSize, 1 };
    toTexture.mipLevelCount = kLevels;
    toTexture.finalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
    ASSERT_EQ(gfxCommandEncoderCopyBufferToTexture(encoder, &toTexture), GFX_RESULT_SUCCESS);

    GfxCopyTextureToBufferDescriptor toBuffer = {};
    toBuffer.source = texture;
    toBuffer.destination = readback;
    toBuffer.extent = { kSize, kSize, 1 };
    toBuffer.mipLevelCount = kLevels;
    toBuffer.finalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
    ASSERT_EQ(gfxCommandEncoderCopyTextureToBuffer(encoder, &toBuffer), GFX_RESULT_SUCCESS);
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
    ASSERT_EQ(gfxBufferMap(readback, 0, size, &mapped), GFX_RESULT_SUCCESS);
    const auto* bytes = static_cast<const uint8_t*>(mapped);
    for (const Row& row : rows) {
        ASSERT_EQ(std::memcmp(bytes + row.offset, blocks.data() + row.offset, row.size), 0) << "row at " << row.offset;
    }
    ASSERT_EQ(gfxBufferUnmap(readback), GFX_RESULT_SUCCESS);

    gfxFenceDestroy(fence);
    gfxCommandEncoderDestroy(encoder);
    gfxBufferDestroy(readback);
    gfxBufferDestroy(upload);
    gfxTextureDestroy(texture);
}

// A copy names at least one existing level; several levels are copied whole, in the default buffer layout
TEST_P(GfxCommandEncoderTest, CopiesRejectInvalidMipLevels)
{
    GfxTextureDescriptor textureDesc = {};
    textureDesc.type = GFX_TEXTURE_TYPE_2D;
    textureDesc.size = { 64, 64, 1 };
    textureDesc.arrayLayerCount = 1;
    textureDesc.mipLevelCount = 3;
    textureDesc.sampleCount = GFX_SAMPLE_COUNT_1;
    textureDesc.format = GFX_FORMAT_R8G8B8A8_UNORM;
    textureDesc.usage = GFX_FLAGS(GFX_TEXTURE_USAGE_COPY_SRC | GFX_TEXTURE_USAGE_COPY_DST);
    GfxTexture source = nullptr;
    GfxTexture destination = nullptr;
    ASSERT_EQ(gfxDeviceCreateTexture(device, &textureDesc, &source), GFX_RESULT_SUCCESS);
    textureDesc.mipLevelCount = 2;
    ASSERT_EQ(gfxDeviceCreateTexture(device, &textureDesc, &destination), GFX_RESULT_SUCCESS);

    GfxBufferDescriptor bufferDesc = {};
    bufferDesc.size = 256 * (64 + 32 + 16);
    bufferDesc.usage = GFX_FLAGS(GFX_BUFFER_USAGE_COPY_SRC | GFX_BUFFER_USAGE_COPY_DST);
    bufferDesc.memoryProperties = GFX_MEMORY_PROPERTY_DEVICE_LOCAL;
    GfxBuffer buffer = nullptr;
    ASSERT_EQ(gfxDeviceCreateBuffer(device, &bufferDesc, &buffer), GFX_RESULT_SUCCESS);

    GfxCommandEncoderDescriptor encoderDesc = {};

    GfxCopyBufferToTextureDescriptor toTexture = {};
    toTexture.source = buffer;
    toTexture.destination = source;
    toTexture.extent = { 64, 64, 1 };
    toTexture.finalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
    GfxCopyTextureToBufferDescriptor toBuffer = {};
    toBuffer.source = source;
    toBuffer.destination = buffer;
    toBuffer.extent = { 64, 64, 1 };
    toBuffer.finalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
    // One encoder per pair: pairs recorded together would race on the shared buffer
    const auto expectBufferCopies = [&](uint32_t mipLevel, uint32_t mipLevelCount, uint32_t bytesPerRow, uint32_t rowsPerImage, GfxResult expected) {
        GfxCommandEncoder encoder = nullptr;
        ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &encoderDesc, &encoder), GFX_RESULT_SUCCESS);
        toTexture.mipLevel = toBuffer.mipLevel = mipLevel;
        toTexture.mipLevelCount = toBuffer.mipLevelCount = mipLevelCount;
        toTexture.bytesPerRow = toBuffer.bytesPerRow = bytesPerRow;
        toTexture.rowsPerImage = toBuffer.rowsPerImage = rowsPerImage;
        toTexture.extent = toBuffer.extent = { 64u >> mipLevel, 64u >> mipLevel, 1 };
        EXPECT_EQ(gfxCommandEncoderCopyBufferToTexture(encoder, &toTexture), expected) << mipLevel << "+" << mipLevelCount;
        EXPECT_EQ(gfxCommandEncoderCopyTextureToBuffer(encoder, &toBuffer), expected) << mipLevel << "+" << mipLevelCount;
        gfxCommandEncoderDestroy(encoder);
    };
    expectBufferCopies(0, 0, 0, 0, GFX_RESULT_ERROR_INVALID_ARGUMENT);
    expectBufferCopies(0, 4, 0, 0, GFX_RESULT_ERROR_INVALID_ARGUMENT);
    expectBufferCopies(2, 2, 0, 0, GFX_RESULT_ERROR_INVALID_ARGUMENT);
    expectBufferCopies(3, 1, 0, 0, GFX_RESULT_ERROR_INVALID_ARGUMENT);
    expectBufferCopies(0, 2, 256, 0, GFX_RESULT_ERROR_INVALID_ARGUMENT);
    expectBufferCopies(0, 2, 0, 64, GFX_RESULT_ERROR_INVALID_ARGUMENT);
    expectBufferCopies(0, 3, 0, 0, GFX_RESULT_SUCCESS);
    expectBufferCopies(1, 2, 0, 0, GFX_RESULT_SUCCESS);
    expectBufferCopies(2, 1, 256, 16, GFX_RESULT_SUCCESS);

    GfxCommandEncoder encoder = nullptr;
    ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &encoderDesc, &encoder), GFX_RESULT_SUCCESS);
    toTexture.mipLevel = 0;
    toTexture.mipLevelCount = 2;
    toTexture.bytesPerRow = 0;
    toTexture.rowsPerImage = 0;
    toTexture.origin = { 32, 0, 0 }; // half of level 0
    toTexture.extent = { 32, 64, 1 };
    EXPECT_EQ(gfxCommandEncoderCopyBufferToTexture(encoder, &toTexture), GFX_RESULT_ERROR_INVALID_ARGUMENT);
    toTexture.mipLevelCount = 1;
    EXPECT_EQ(gfxCommandEncoderCopyBufferToTexture(encoder, &toTexture), GFX_RESULT_SUCCESS);
    toTexture.mipLevel = UINT32_MAX; // mipLevel + mipLevelCount wraps around
    toTexture.mipLevelCount = 2;
    EXPECT_EQ(gfxCommandEncoderCopyBufferToTexture(encoder, &toTexture), GFX_RESULT_ERROR_INVALID_ARGUMENT);
    gfxCommandEncoderDestroy(encoder);

    ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &encoderDesc, &encoder), GFX_RESULT_SUCCESS);
    GfxCopyTextureToTextureDescriptor textureToTexture = {};
    textureToTexture.source = source;
    textureToTexture.sourceFinalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
    textureToTexture.destination = destination;
    textureToTexture.destinationFinalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_DST;
    textureToTexture.extent = { 64, 64, 1 };
    EXPECT_EQ(gfxCommandEncoderCopyTextureToTexture(encoder, &textureToTexture), GFX_RESULT_ERROR_INVALID_ARGUMENT);
    textureToTexture.mipLevelCount = 3; // the destination has two levels
    EXPECT_EQ(gfxCommandEncoderCopyTextureToTexture(encoder, &textureToTexture), GFX_RESULT_ERROR_INVALID_ARGUMENT);
    textureToTexture.mipLevelCount = 2;
    textureToTexture.extent = { 32, 64, 1 }; // part of level 0
    EXPECT_EQ(gfxCommandEncoderCopyTextureToTexture(encoder, &textureToTexture), GFX_RESULT_ERROR_INVALID_ARGUMENT);
    textureToTexture.extent = { 64, 64, 1 };
    EXPECT_EQ(gfxCommandEncoderCopyTextureToTexture(encoder, &textureToTexture), GFX_RESULT_SUCCESS);
    textureToTexture.sourceMipLevel = 2; // the source has no fourth level
    textureToTexture.extent = { 16, 16, 1 };
    EXPECT_EQ(gfxCommandEncoderCopyTextureToTexture(encoder, &textureToTexture), GFX_RESULT_ERROR_INVALID_ARGUMENT);

    gfxCommandEncoderDestroy(encoder);
    gfxBufferDestroy(buffer);
    gfxTextureDestroy(destination);
    gfxTextureDestroy(source);
}

// A buffer<->texture copy stays within its level, layers and buffer; a given row pitch holds a row, an image height an image
TEST_P(GfxCommandEncoderTest, BufferTextureCopiesRejectRangesPastEitherEnd)
{
    GfxTextureDescriptor textureDesc = {};
    textureDesc.type = GFX_TEXTURE_TYPE_2D;
    textureDesc.size = { 128, 64, 1 }; // 512-byte rows
    textureDesc.arrayLayerCount = 5;
    textureDesc.mipLevelCount = 2;
    textureDesc.sampleCount = GFX_SAMPLE_COUNT_1;
    textureDesc.format = GFX_FORMAT_R8G8B8A8_UNORM;
    textureDesc.usage = GFX_FLAGS(GFX_TEXTURE_USAGE_COPY_SRC | GFX_TEXTURE_USAGE_COPY_DST);
    GfxTexture texture = nullptr;
    ASSERT_EQ(gfxDeviceCreateTexture(device, &textureDesc, &texture), GFX_RESULT_SUCCESS);

    GfxBufferDescriptor bufferDesc = {};
    bufferDesc.size = 512 * 64 * 2; // two layers
    bufferDesc.usage = GFX_FLAGS(GFX_BUFFER_USAGE_COPY_SRC | GFX_BUFFER_USAGE_COPY_DST);
    bufferDesc.memoryProperties = GFX_MEMORY_PROPERTY_DEVICE_LOCAL;
    GfxBuffer buffer = nullptr;
    ASSERT_EQ(gfxDeviceCreateBuffer(device, &bufferDesc, &buffer), GFX_RESULT_SUCCESS);

    struct Case {
        const char* name;
        GfxOrigin3D origin;
        GfxExtent3D extent;
        uint32_t mipLevel;
        uint32_t arrayLayer;
        uint64_t bufferOffset;
        uint32_t bytesPerRow;
        uint32_t rowsPerImage;
        GfxResult expected;
    };
    const Case cases[] = {
        { "two layers", { 0, 0, 0 }, { 128, 64, 2 }, 0, 0, 0, 0, 0, GFX_RESULT_SUCCESS },
        { "the last layer, at the buffer's end", { 0, 0, 0 }, { 128, 64, 1 }, 0, 4, 512 * 64, 0, 0, GFX_RESULT_SUCCESS },
        { "level 1's bottom-right quarter", { 32, 16, 0 }, { 32, 16, 1 }, 1, 0, 0, 0, 0, GFX_RESULT_SUCCESS },
        { "past the right edge", { 1, 0, 0 }, { 128, 64, 1 }, 0, 0, 0, 0, 0, GFX_RESULT_ERROR_INVALID_ARGUMENT },
        { "past level 1's bottom edge", { 0, 16, 0 }, { 64, 17, 1 }, 1, 0, 0, 0, 0, GFX_RESULT_ERROR_INVALID_ARGUMENT },
        { "past the last layer", { 0, 0, 0 }, { 128, 64, 2 }, 0, 4, 0, 0, 0, GFX_RESULT_ERROR_INVALID_ARGUMENT },
        { "past the buffer's end", { 0, 0, 0 }, { 128, 64, 2 }, 0, 0, 512, 0, 0, GFX_RESULT_ERROR_INVALID_ARGUMENT },
        { "a row pitch shorter than a row", { 0, 0, 0 }, { 128, 64, 1 }, 0, 0, 0, 256, 0, GFX_RESULT_ERROR_INVALID_ARGUMENT },
        { "an image height shorter than an image", { 0, 0, 0 }, { 128, 64, 2 }, 0, 0, 0, 0, 32, GFX_RESULT_ERROR_INVALID_ARGUMENT },
        { "an image stride that wraps around", { 0, 0, 0 }, { 128, 1, 5 }, 0, 0, 0, 1u << 31, 1u << 31, GFX_RESULT_ERROR_INVALID_ARGUMENT },
    };
    for (const Case& c : cases) {
        // One encoder per pair: pairs recorded together would race on the shared buffer
        GfxCommandEncoderDescriptor encoderDesc = {};
        GfxCommandEncoder encoder = nullptr;
        ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &encoderDesc, &encoder), GFX_RESULT_SUCCESS);

        GfxCopyBufferToTextureDescriptor upload = {};
        upload.source = buffer;
        upload.sourceOffset = c.bufferOffset;
        upload.bytesPerRow = c.bytesPerRow;
        upload.rowsPerImage = c.rowsPerImage;
        upload.destination = texture;
        upload.origin = c.origin;
        upload.extent = c.extent;
        upload.mipLevel = c.mipLevel;
        upload.mipLevelCount = 1;
        upload.arrayLayer = c.arrayLayer;
        upload.finalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
        EXPECT_EQ(gfxCommandEncoderCopyBufferToTexture(encoder, &upload), c.expected) << c.name;

        GfxCopyTextureToBufferDescriptor readback = {};
        readback.source = texture;
        readback.origin = c.origin;
        readback.mipLevel = c.mipLevel;
        readback.mipLevelCount = 1;
        readback.arrayLayer = c.arrayLayer;
        readback.destination = buffer;
        readback.destinationOffset = c.bufferOffset;
        readback.bytesPerRow = c.bytesPerRow;
        readback.rowsPerImage = c.rowsPerImage;
        readback.extent = c.extent;
        readback.finalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
        EXPECT_EQ(gfxCommandEncoderCopyTextureToBuffer(encoder, &readback), c.expected) << c.name;

        gfxCommandEncoderDestroy(encoder);
    }

    gfxBufferDestroy(buffer);
    gfxTextureDestroy(texture);
}

// Depth goes through a buffer only where WebGPU allows it, on every backend; stencil always does
TEST_P(GfxCommandEncoderTest, BufferCopiesTakePortableDepthAspects)
{
    GfxQueue queue = nullptr;
    ASSERT_EQ(gfxDeviceGetQueue(device, &queue), GFX_RESULT_SUCCESS);

    GfxBufferDescriptor bufferDesc = {};
    bufferDesc.size = 256 * 4;
    bufferDesc.usage = GFX_FLAGS(GFX_BUFFER_USAGE_COPY_SRC | GFX_BUFFER_USAGE_COPY_DST);
    bufferDesc.memoryProperties = GFX_MEMORY_PROPERTY_DEVICE_LOCAL;
    GfxBuffer buffer = nullptr;
    ASSERT_EQ(gfxDeviceCreateBuffer(device, &bufferDesc, &buffer), GFX_RESULT_SUCCESS);
    const std::vector<uint8_t> data(bufferDesc.size);

    struct Case {
        GfxFormat format;
        GfxTextureAspect aspect;
        bool toBuffer;
        bool fromBuffer;
    };
    const Case cases[] = {
        { GFX_FORMAT_DEPTH16_UNORM, GFX_TEXTURE_ASPECT_ALL, true, true },
        { GFX_FORMAT_DEPTH32_FLOAT, GFX_TEXTURE_ASPECT_ALL, true, false },
        { GFX_FORMAT_DEPTH24_PLUS_STENCIL8, GFX_TEXTURE_ASPECT_DEPTH_ONLY, false, false },
        { GFX_FORMAT_DEPTH24_PLUS_STENCIL8, GFX_TEXTURE_ASPECT_STENCIL_ONLY, true, true },
        { GFX_FORMAT_DEPTH32_FLOAT_STENCIL8, GFX_TEXTURE_ASPECT_DEPTH_ONLY, true, false },
        { GFX_FORMAT_DEPTH32_FLOAT_STENCIL8, GFX_TEXTURE_ASPECT_STENCIL_ONLY, true, true },
    };
    for (const Case& c : cases) {
        bool supported = false;
        ASSERT_EQ(gfxDeviceSupportsFormat(device, c.format, &supported), GFX_RESULT_SUCCESS);
        if (!supported) {
            continue;
        }

        GfxTextureDescriptor textureDesc = {};
        textureDesc.type = GFX_TEXTURE_TYPE_2D;
        textureDesc.size = { 4, 4, 1 };
        textureDesc.arrayLayerCount = 1;
        textureDesc.mipLevelCount = 1;
        textureDesc.sampleCount = GFX_SAMPLE_COUNT_1;
        textureDesc.format = c.format;
        textureDesc.usage = GFX_FLAGS(GFX_TEXTURE_USAGE_COPY_SRC | GFX_TEXTURE_USAGE_COPY_DST);
        GfxTexture texture = nullptr;
        ASSERT_EQ(gfxDeviceCreateTexture(device, &textureDesc, &texture), GFX_RESULT_SUCCESS);

        const GfxResult fromBuffer = c.fromBuffer ? GFX_RESULT_SUCCESS : GFX_RESULT_ERROR_INVALID_ARGUMENT;
        const GfxResult toBuffer = c.toBuffer ? GFX_RESULT_SUCCESS : GFX_RESULT_ERROR_INVALID_ARGUMENT;

        // Before recording: Vulkan tracks layouts at record time, and these copies never run
        GfxWriteTextureDescriptor write = {};
        write.texture = texture;
        write.extent = { 4, 4, 1 };
        write.aspect = c.aspect;
        write.finalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
        EXPECT_EQ(gfxQueueWriteTexture(queue, &write, data.data(), data.size()), fromBuffer) << c.format << " " << c.aspect;

        GfxCommandEncoderDescriptor encoderDesc = {};
        GfxCommandEncoder encoder = nullptr;
        ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &encoderDesc, &encoder), GFX_RESULT_SUCCESS);

        GfxCopyBufferToTextureDescriptor toTexture = {};
        toTexture.source = buffer;
        toTexture.destination = texture;
        toTexture.extent = { 4, 4, 1 };
        toTexture.mipLevelCount = 1;
        toTexture.aspect = c.aspect;
        toTexture.finalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
        EXPECT_EQ(gfxCommandEncoderCopyBufferToTexture(encoder, &toTexture), fromBuffer) << c.format << " " << c.aspect;

        GfxCopyTextureToBufferDescriptor readback = {};
        readback.source = texture;
        readback.mipLevelCount = 1;
        readback.aspect = c.aspect;
        readback.destination = buffer;
        readback.extent = { 4, 4, 1 };
        readback.finalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
        EXPECT_EQ(gfxCommandEncoderCopyTextureToBuffer(encoder, &readback), toBuffer) << c.format << " " << c.aspect;

        gfxCommandEncoderDestroy(encoder);
        gfxTextureDestroy(texture);
    }

    gfxBufferDestroy(buffer);
}

// A texture cannot be left in the UNDEFINED layout after a copy or blit
TEST_P(GfxCommandEncoderTest, CopiesRejectUndefinedFinalLayout)
{
    GfxTextureDescriptor textureDesc = {};
    textureDesc.type = GFX_TEXTURE_TYPE_2D;
    textureDesc.size = { 64, 64, 1 };
    textureDesc.arrayLayerCount = 1;
    textureDesc.mipLevelCount = 1;
    textureDesc.sampleCount = GFX_SAMPLE_COUNT_1;
    textureDesc.format = GFX_FORMAT_R8G8B8A8_UNORM;
    textureDesc.usage = GFX_FLAGS(GFX_TEXTURE_USAGE_COPY_SRC | GFX_TEXTURE_USAGE_COPY_DST);
    GfxTexture source = nullptr;
    GfxTexture destination = nullptr;
    ASSERT_EQ(gfxDeviceCreateTexture(device, &textureDesc, &source), GFX_RESULT_SUCCESS);
    ASSERT_EQ(gfxDeviceCreateTexture(device, &textureDesc, &destination), GFX_RESULT_SUCCESS);

    GfxBufferDescriptor bufferDesc = {};
    bufferDesc.size = 64 * 64 * 4;
    bufferDesc.usage = GFX_FLAGS(GFX_BUFFER_USAGE_COPY_SRC | GFX_BUFFER_USAGE_COPY_DST);
    bufferDesc.memoryProperties = GFX_MEMORY_PROPERTY_DEVICE_LOCAL;
    GfxBuffer buffer = nullptr;
    ASSERT_EQ(gfxDeviceCreateBuffer(device, &bufferDesc, &buffer), GFX_RESULT_SUCCESS);

    GfxCommandEncoderDescriptor encoderDesc = {};
    GfxCommandEncoder encoder = nullptr;
    ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &encoderDesc, &encoder), GFX_RESULT_SUCCESS);

    GfxCopyBufferToTextureDescriptor toTexture = {};
    toTexture.source = buffer;
    toTexture.destination = destination;
    toTexture.bytesPerRow = 64 * 4;
    toTexture.extent = { 64, 64, 1 };
    toTexture.mipLevelCount = 1;
    EXPECT_EQ(gfxCommandEncoderCopyBufferToTexture(encoder, &toTexture), GFX_RESULT_ERROR_INVALID_ARGUMENT);
    toTexture.finalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_DST;
    EXPECT_EQ(gfxCommandEncoderCopyBufferToTexture(encoder, &toTexture), GFX_RESULT_SUCCESS);

    GfxCopyTextureToBufferDescriptor toBuffer = {};
    toBuffer.source = source;
    toBuffer.destination = buffer;
    toBuffer.bytesPerRow = 64 * 4;
    toBuffer.extent = { 64, 64, 1 };
    toBuffer.mipLevelCount = 1;
    EXPECT_EQ(gfxCommandEncoderCopyTextureToBuffer(encoder, &toBuffer), GFX_RESULT_ERROR_INVALID_ARGUMENT);

    GfxCopyTextureToTextureDescriptor textureToTexture = {};
    textureToTexture.source = source;
    textureToTexture.sourceFinalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
    textureToTexture.destination = destination;
    textureToTexture.extent = { 64, 64, 1 };
    textureToTexture.mipLevelCount = 1;
    EXPECT_EQ(gfxCommandEncoderCopyTextureToTexture(encoder, &textureToTexture), GFX_RESULT_ERROR_INVALID_ARGUMENT);

    GfxBlitTextureToTextureDescriptor blit = {};
    blit.source = source;
    blit.sourceExtent = { 64, 64, 1 };
    blit.destination = destination;
    blit.destinationExtent = { 64, 64, 1 };
    blit.destinationFinalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_DST;
    EXPECT_EQ(gfxCommandEncoderBlitTextureToTexture(encoder, &blit), GFX_RESULT_ERROR_INVALID_ARGUMENT);

    gfxCommandEncoderDestroy(encoder);
    gfxBufferDestroy(buffer);
    gfxTextureDestroy(destination);
    gfxTextureDestroy(source);
}

// Blits and mipmaps use transfer commands on Vulkan but render on WebGPU, so they need the usage of both
TEST_P(GfxCommandEncoderTest, BlitAndMipmapsRequireUsageOfBothBackends)
{
    GfxTextureDescriptor textureDesc = {};
    textureDesc.type = GFX_TEXTURE_TYPE_2D;
    textureDesc.size = { 64, 64, 1 };
    textureDesc.arrayLayerCount = 1;
    textureDesc.mipLevelCount = 2;
    textureDesc.sampleCount = GFX_SAMPLE_COUNT_1;
    textureDesc.format = GFX_FORMAT_R8G8B8A8_UNORM;
    textureDesc.usage = GFX_FLAGS(GFX_TEXTURE_USAGE_COPY_SRC | GFX_TEXTURE_USAGE_COPY_DST);
    GfxTexture copyOnly = nullptr;
    ASSERT_EQ(gfxDeviceCreateTexture(device, &textureDesc, &copyOnly), GFX_RESULT_SUCCESS);
    textureDesc.usage = GFX_FLAGS(GFX_TEXTURE_USAGE_COPY_SRC | GFX_TEXTURE_USAGE_COPY_DST | GFX_TEXTURE_USAGE_TEXTURE_BINDING | GFX_TEXTURE_USAGE_RENDER_ATTACHMENT);
    GfxTexture source = nullptr;
    GfxTexture destination = nullptr;
    ASSERT_EQ(gfxDeviceCreateTexture(device, &textureDesc, &source), GFX_RESULT_SUCCESS);
    ASSERT_EQ(gfxDeviceCreateTexture(device, &textureDesc, &destination), GFX_RESULT_SUCCESS);

    GfxCommandEncoderDescriptor encoderDesc = {};
    GfxCommandEncoder encoder = nullptr;
    ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &encoderDesc, &encoder), GFX_RESULT_SUCCESS);

    GfxBlitTextureToTextureDescriptor blit = {};
    blit.source = copyOnly;
    blit.sourceExtent = { 64, 64, 1 };
    blit.sourceFinalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
    blit.destination = destination;
    blit.destinationExtent = { 32, 32, 1 };
    blit.destinationFinalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_DST;
    EXPECT_EQ(gfxCommandEncoderBlitTextureToTexture(encoder, &blit), GFX_RESULT_ERROR_INVALID_ARGUMENT);
    blit.source = source;
    blit.destination = copyOnly;
    EXPECT_EQ(gfxCommandEncoderBlitTextureToTexture(encoder, &blit), GFX_RESULT_ERROR_INVALID_ARGUMENT);
    blit.destination = destination;
    EXPECT_EQ(gfxCommandEncoderBlitTextureToTexture(encoder, &blit), GFX_RESULT_SUCCESS);

    EXPECT_EQ(gfxCommandEncoderGenerateMipmaps(encoder, copyOnly), GFX_RESULT_ERROR_INVALID_ARGUMENT);
    EXPECT_EQ(gfxCommandEncoderGenerateMipmaps(encoder, source), GFX_RESULT_SUCCESS);

    gfxCommandEncoderDestroy(encoder);
    gfxTextureDestroy(destination);
    gfxTextureDestroy(source);
    gfxTextureDestroy(copyOnly);
}

// A 3D mip level averages its source in depth too, slice by slice
TEST_P(GfxCommandEncoderTest, GenerateMipmaps3DFiltersDepth)
{
#if defined(__APPLE__)
    if (runningBackend(adapter) == GFX_BACKEND_VULKAN) {
        GTEST_SKIP() << "MoltenVK scales 3D blit sources by the destination mip level's extent";
    }
#endif

    GfxQueue queue = nullptr;
    ASSERT_EQ(gfxDeviceGetQueue(device, &queue), GFX_RESULT_SUCCESS);

    constexpr uint32_t kSize = 4;
    GfxTextureDescriptor textureDesc = {};
    textureDesc.type = GFX_TEXTURE_TYPE_3D;
    textureDesc.size = { kSize, kSize, kSize };
    textureDesc.arrayLayerCount = 1;
    textureDesc.mipLevelCount = 2;
    textureDesc.sampleCount = GFX_SAMPLE_COUNT_1;
    textureDesc.format = GFX_FORMAT_R8_UNORM; // Any renderable format works, not only RGBA8
    textureDesc.usage = GFX_FLAGS(GFX_TEXTURE_USAGE_COPY_SRC | GFX_TEXTURE_USAGE_COPY_DST | GFX_TEXTURE_USAGE_TEXTURE_BINDING | GFX_TEXTURE_USAGE_RENDER_ATTACHMENT);
    GfxTexture texture = nullptr;
    ASSERT_EQ(gfxDeviceCreateTexture(device, &textureDesc, &texture), GFX_RESULT_SUCCESS);

    // Slices 0-1 are 0 and slices 2-3 are 200, so mip 1 must read 0 in slice 0 and 200 in slice 1
    constexpr size_t kSliceBytes = kSize * kSize;
    std::vector<uint8_t> pixels(kSliceBytes * kSize, 0);
    std::memset(pixels.data() + 2 * kSliceBytes, 200, 2 * kSliceBytes);
    GfxWriteTextureDescriptor writeDesc = {};
    writeDesc.texture = texture;
    writeDesc.extent = { kSize, kSize, kSize };
    writeDesc.bytesPerRow = kSize;
    writeDesc.rowsPerImage = kSize;
    writeDesc.finalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_DST;
    ASSERT_EQ(gfxQueueWriteTexture(queue, &writeDesc, pixels.data(), pixels.size()), GFX_RESULT_SUCCESS);

    constexpr uint32_t kBytesPerRow = 256; // WebGPU's row pitch for texture-to-buffer copies
    GfxBufferDescriptor readbackDesc = {};
    readbackDesc.size = kBytesPerRow * 2 * 2;
    readbackDesc.usage = GFX_FLAGS(GFX_BUFFER_USAGE_MAP_READ | GFX_BUFFER_USAGE_COPY_DST);
    readbackDesc.memoryProperties = GFX_FLAGS(GFX_MEMORY_PROPERTY_HOST_VISIBLE | GFX_MEMORY_PROPERTY_HOST_COHERENT);
    GfxBuffer readback = nullptr;
    ASSERT_EQ(gfxDeviceCreateBuffer(device, &readbackDesc, &readback), GFX_RESULT_SUCCESS);

    GfxCommandEncoderDescriptor encoderDesc = {};
    GfxCommandEncoder encoder = nullptr;
    ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &encoderDesc, &encoder), GFX_RESULT_SUCCESS);
    ASSERT_EQ(gfxCommandEncoderGenerateMipmaps(encoder, texture), GFX_RESULT_SUCCESS);

    GfxCopyTextureToBufferDescriptor copyDesc = {};
    copyDesc.source = texture;
    copyDesc.mipLevel = 1;
    copyDesc.mipLevelCount = 1;
    copyDesc.destination = readback;
    copyDesc.bytesPerRow = kBytesPerRow;
    copyDesc.rowsPerImage = 2;
    copyDesc.extent = { 2, 2, 2 };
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
    const auto* bytes = static_cast<const uint8_t*>(mapped);
    EXPECT_EQ(bytes[0], 0);
    EXPECT_EQ(bytes[kBytesPerRow * 2], 200);
    ASSERT_EQ(gfxBufferUnmap(readback), GFX_RESULT_SUCCESS);

    gfxFenceDestroy(fence);
    gfxCommandEncoderDestroy(encoder);
    gfxBufferDestroy(readback);
    gfxTextureDestroy(texture);
}

TEST_P(GfxCommandEncoderTest, CopyTextureToTextureWithNullEncoder)
{
    GfxCopyTextureToTextureDescriptor copyDesc = {};

    GfxResult result = gfxCommandEncoderCopyTextureToTexture(nullptr, &copyDesc);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

TEST_P(GfxCommandEncoderTest, CopyTextureToTextureWithNullDescriptor)
{
    GfxCommandEncoder encoder = nullptr;
    GfxCommandEncoderDescriptor desc = {};
    desc.label = "test_encoder";
    ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &desc, &encoder), GFX_RESULT_SUCCESS);

    GfxResult result = gfxCommandEncoderCopyTextureToTexture(encoder, nullptr);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);

    gfxCommandEncoderDestroy(encoder);
}

// A texture copy stays within both textures' levels and layers, or a 3D texture's slices
TEST_P(GfxCommandEncoderTest, CopyTextureToTextureRejectsRegionsPastEitherTexture)
{
    GfxTextureDescriptor textureDesc = {};
    textureDesc.type = GFX_TEXTURE_TYPE_2D;
    textureDesc.size = { 64, 64, 1 };
    textureDesc.arrayLayerCount = 2;
    textureDesc.mipLevelCount = 1;
    textureDesc.sampleCount = GFX_SAMPLE_COUNT_1;
    textureDesc.format = GFX_FORMAT_R8G8B8A8_UNORM;
    textureDesc.usage = GFX_FLAGS(GFX_TEXTURE_USAGE_COPY_SRC | GFX_TEXTURE_USAGE_COPY_DST);
    GfxTexture layers = nullptr;
    ASSERT_EQ(gfxDeviceCreateTexture(device, &textureDesc, &layers), GFX_RESULT_SUCCESS);
    textureDesc.size = { 32, 32, 1 };
    textureDesc.arrayLayerCount = 1;
    GfxTexture small = nullptr;
    ASSERT_EQ(gfxDeviceCreateTexture(device, &textureDesc, &small), GFX_RESULT_SUCCESS);
    textureDesc.type = GFX_TEXTURE_TYPE_3D;
    textureDesc.size = { 8, 8, 8 };
    GfxTexture volume = nullptr;
    GfxTexture otherVolume = nullptr;
    ASSERT_EQ(gfxDeviceCreateTexture(device, &textureDesc, &volume), GFX_RESULT_SUCCESS);
    ASSERT_EQ(gfxDeviceCreateTexture(device, &textureDesc, &otherVolume), GFX_RESULT_SUCCESS);

    struct Case {
        const char* name;
        GfxTexture source;
        GfxOrigin3D sourceOrigin;
        uint32_t sourceArrayLayer;
        GfxTexture destination;
        GfxOrigin3D destinationOrigin;
        uint32_t destinationArrayLayer;
        GfxExtent3D extent;
        GfxResult expected;
    };
    const Case cases[] = {
        { "the second layer's corner", layers, { 32, 32, 0 }, 1, small, { 0, 0, 0 }, 0, { 32, 32, 1 }, GFX_RESULT_SUCCESS },
        { "past the source's right edge", layers, { 33, 32, 0 }, 1, small, { 0, 0, 0 }, 0, { 32, 32, 1 }, GFX_RESULT_ERROR_INVALID_ARGUMENT },
        { "past the destination's bottom edge", layers, { 0, 0, 0 }, 0, small, { 0, 1, 0 }, 0, { 32, 32, 1 }, GFX_RESULT_ERROR_INVALID_ARGUMENT },
        { "past the source's last layer", layers, { 0, 0, 0 }, 2, small, { 0, 0, 0 }, 0, { 32, 32, 1 }, GFX_RESULT_ERROR_INVALID_ARGUMENT },
        { "past the destination's only layer", layers, { 0, 0, 0 }, 0, small, { 0, 0, 0 }, 1, { 32, 32, 1 }, GFX_RESULT_ERROR_INVALID_ARGUMENT },
        { "a volume's back half", volume, { 0, 0, 4 }, 0, otherVolume, { 0, 0, 0 }, 0, { 8, 8, 4 }, GFX_RESULT_SUCCESS },
        { "past a volume's last slice", volume, { 0, 0, 5 }, 0, otherVolume, { 0, 0, 0 }, 0, { 8, 8, 4 }, GFX_RESULT_ERROR_INVALID_ARGUMENT },
    };
    for (const Case& c : cases) {
        GfxCommandEncoderDescriptor encoderDesc = {};
        GfxCommandEncoder encoder = nullptr;
        ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &encoderDesc, &encoder), GFX_RESULT_SUCCESS);
        GfxCopyTextureToTextureDescriptor copy = {};
        copy.source = c.source;
        copy.sourceOrigin = c.sourceOrigin;
        copy.sourceArrayLayer = c.sourceArrayLayer;
        copy.sourceFinalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_SRC;
        copy.destination = c.destination;
        copy.destinationOrigin = c.destinationOrigin;
        copy.destinationArrayLayer = c.destinationArrayLayer;
        copy.destinationFinalLayout = GFX_TEXTURE_LAYOUT_TRANSFER_DST;
        copy.extent = c.extent;
        copy.mipLevelCount = 1;
        EXPECT_EQ(gfxCommandEncoderCopyTextureToTexture(encoder, &copy), c.expected) << c.name;
        gfxCommandEncoderDestroy(encoder);
    }

    gfxTextureDestroy(otherVolume);
    gfxTextureDestroy(volume);
    gfxTextureDestroy(small);
    gfxTextureDestroy(layers);
}

TEST_P(GfxCommandEncoderTest, BlitTextureToTextureWithNullEncoder)
{
    GfxBlitTextureToTextureDescriptor blitDesc = {};

    GfxResult result = gfxCommandEncoderBlitTextureToTexture(nullptr, &blitDesc);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

TEST_P(GfxCommandEncoderTest, BlitTextureToTextureWithNullDescriptor)
{
    GfxCommandEncoder encoder = nullptr;
    GfxCommandEncoderDescriptor desc = {};
    desc.label = "test_encoder";
    ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &desc, &encoder), GFX_RESULT_SUCCESS);

    GfxResult result = gfxCommandEncoderBlitTextureToTexture(encoder, nullptr);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);

    gfxCommandEncoderDestroy(encoder);
}

// Pass encoder tests
TEST_P(GfxCommandEncoderTest, BeginRenderPassWithNullEncoder)
{
    GfxRenderPassBeginDescriptor beginDesc = {};
    GfxRenderPassEncoder passEncoder = nullptr;

    GfxResult result = gfxCommandEncoderBeginRenderPass(nullptr, &beginDesc, &passEncoder);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

TEST_P(GfxCommandEncoderTest, BeginRenderPassWithNullDescriptor)
{
    GfxCommandEncoder encoder = nullptr;
    GfxCommandEncoderDescriptor desc = {};
    desc.label = "test_encoder";
    ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &desc, &encoder), GFX_RESULT_SUCCESS);

    GfxRenderPassEncoder passEncoder = nullptr;
    GfxResult result = gfxCommandEncoderBeginRenderPass(encoder, nullptr, &passEncoder);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);

    gfxCommandEncoderDestroy(encoder);
}

TEST_P(GfxCommandEncoderTest, BeginRenderPassWithNullOutput)
{
    GfxCommandEncoder encoder = nullptr;
    GfxCommandEncoderDescriptor desc = {};
    desc.label = "test_encoder";
    ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &desc, &encoder), GFX_RESULT_SUCCESS);

    GfxRenderPassBeginDescriptor beginDesc = {};
    GfxResult result = gfxCommandEncoderBeginRenderPass(encoder, &beginDesc, nullptr);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);

    gfxCommandEncoderDestroy(encoder);
}

TEST_P(GfxCommandEncoderTest, BeginComputePassWithNullEncoder)
{
    GfxComputePassBeginDescriptor beginDesc = {};
    GfxComputePassEncoder passEncoder = nullptr;

    GfxResult result = gfxCommandEncoderBeginComputePass(nullptr, &beginDesc, &passEncoder);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

TEST_P(GfxCommandEncoderTest, BeginComputePassWithNullDescriptor)
{
    GfxCommandEncoder encoder = nullptr;
    GfxCommandEncoderDescriptor desc = {};
    desc.label = "test_encoder";
    ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &desc, &encoder), GFX_RESULT_SUCCESS);

    GfxComputePassEncoder passEncoder = nullptr;
    GfxResult result = gfxCommandEncoderBeginComputePass(encoder, nullptr, &passEncoder);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);

    gfxCommandEncoderDestroy(encoder);
}

TEST_P(GfxCommandEncoderTest, BeginComputePassWithNullOutput)
{
    GfxCommandEncoder encoder = nullptr;
    GfxCommandEncoderDescriptor desc = {};
    desc.label = "test_encoder";
    ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &desc, &encoder), GFX_RESULT_SUCCESS);

    GfxComputePassBeginDescriptor beginDesc = {};
    GfxResult result = gfxCommandEncoderBeginComputePass(encoder, &beginDesc, nullptr);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);

    gfxCommandEncoderDestroy(encoder);
}

TEST_P(GfxCommandEncoderTest, GenerateMipmapsWithNullEncoder)
{
    GfxResult result = gfxCommandEncoderGenerateMipmaps(nullptr, nullptr);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

TEST_P(GfxCommandEncoderTest, GenerateMipmapsWithNullTexture)
{
    GfxCommandEncoder encoder = nullptr;
    GfxCommandEncoderDescriptor desc = {};
    desc.label = "test_encoder";
    ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &desc, &encoder), GFX_RESULT_SUCCESS);

    GfxResult result = gfxCommandEncoderGenerateMipmaps(encoder, nullptr);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);

    gfxCommandEncoderDestroy(encoder);
}

TEST_P(GfxCommandEncoderTest, GenerateMipmapsRangeWithNullEncoder)
{
    GfxResult result = gfxCommandEncoderGenerateMipmapsRange(nullptr, nullptr, 0, 1);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

TEST_P(GfxCommandEncoderTest, GenerateMipmapsRangeWithNullTexture)
{
    GfxCommandEncoder encoder = nullptr;
    GfxCommandEncoderDescriptor desc = {};
    desc.label = "test_encoder";
    ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &desc, &encoder), GFX_RESULT_SUCCESS);

    GfxResult result = gfxCommandEncoderGenerateMipmapsRange(encoder, nullptr, 0, 1);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);

    gfxCommandEncoderDestroy(encoder);
}

TEST_P(GfxCommandEncoderTest, PipelineBarrierWithNullEncoder)
{
    GfxPipelineBarrierDescriptor barrierDesc = {};

    GfxResult result = gfxCommandEncoderPipelineBarrier(nullptr, &barrierDesc);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

TEST_P(GfxCommandEncoderTest, PipelineBarrierWithNullDescriptor)
{
    GfxCommandEncoder encoder = nullptr;
    GfxCommandEncoderDescriptor desc = {};
    desc.label = "test_encoder";
    ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &desc, &encoder), GFX_RESULT_SUCCESS);

    GfxResult result = gfxCommandEncoderPipelineBarrier(encoder, nullptr);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);

    gfxCommandEncoderDestroy(encoder);
}

TEST_P(GfxCommandEncoderTest, PipelineBarrierEmpty)
{
    GfxCommandEncoder encoder = nullptr;
    GfxCommandEncoderDescriptor desc = {};
    desc.label = "test_encoder";
    ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &desc, &encoder), GFX_RESULT_SUCCESS);

    GfxPipelineBarrierDescriptor barrierDesc = {};
    barrierDesc.memoryBarriers = nullptr;
    barrierDesc.memoryBarrierCount = 0;
    barrierDesc.bufferBarriers = nullptr;
    barrierDesc.bufferBarrierCount = 0;
    barrierDesc.textureBarriers = nullptr;
    barrierDesc.textureBarrierCount = 0;

    GfxResult result = gfxCommandEncoderPipelineBarrier(encoder, &barrierDesc);
    EXPECT_EQ(result, GFX_RESULT_SUCCESS);

    gfxCommandEncoderDestroy(encoder);
}

// A NONE source stage waits for nothing, as for a texture's first transition
TEST_P(GfxCommandEncoderTest, PipelineBarrierWithNoneSourceStage)
{
    GfxTextureDescriptor textureDesc = {};
    textureDesc.type = GFX_TEXTURE_TYPE_2D;
    textureDesc.size = { 64, 64, 1 };
    textureDesc.arrayLayerCount = 1;
    textureDesc.mipLevelCount = 1;
    textureDesc.sampleCount = GFX_SAMPLE_COUNT_1;
    textureDesc.format = GFX_FORMAT_R8G8B8A8_UNORM;
    textureDesc.usage = GFX_TEXTURE_USAGE_COPY_DST;
    GfxTexture texture = nullptr;
    ASSERT_EQ(gfxDeviceCreateTexture(device, &textureDesc, &texture), GFX_RESULT_SUCCESS);

    GfxCommandEncoderDescriptor encoderDesc = {};
    GfxCommandEncoder encoder = nullptr;
    ASSERT_EQ(gfxDeviceCreateCommandEncoder(device, &encoderDesc, &encoder), GFX_RESULT_SUCCESS);

    GfxTextureBarrier barrier = {};
    barrier.texture = texture;
    barrier.oldLayout = GFX_TEXTURE_LAYOUT_UNDEFINED;
    barrier.newLayout = GFX_TEXTURE_LAYOUT_TRANSFER_DST;
    barrier.srcStageMask = GFX_PIPELINE_STAGE_NONE;
    barrier.dstStageMask = GFX_PIPELINE_STAGE_TRANSFER;
    barrier.dstAccessMask = GFX_ACCESS_TRANSFER_WRITE;
    barrier.mipLevelCount = 1;
    barrier.arrayLayerCount = 1;
    GfxPipelineBarrierDescriptor barrierDesc = {};
    barrierDesc.textureBarriers = &barrier;
    barrierDesc.textureBarrierCount = 1;
    EXPECT_EQ(gfxCommandEncoderPipelineBarrier(encoder, &barrierDesc), GFX_RESULT_SUCCESS);

    gfxCommandEncoderDestroy(encoder);
    gfxTextureDestroy(texture);
}

// ===========================================================================
// Render Bundle Command Encoder Tests
// ===========================================================================

TEST_P(GfxCommandEncoderTest, CreateRenderBundleCommandEncoderWithNullDevice)
{
    GfxCommandEncoder encoder = nullptr;
    GfxRenderBundleEncoderDescriptor desc = {};
    desc.sType = GFX_STRUCTURE_TYPE_RENDER_BUNDLE_ENCODER_DESCRIPTOR;
    desc.label = "test_bundle_encoder";

    GfxResult result = gfxDeviceCreateRenderBundleCommandEncoder(nullptr, &desc, &encoder);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

TEST_P(GfxCommandEncoderTest, CreateRenderBundleCommandEncoderWithNullDescriptor)
{
    GfxCommandEncoder encoder = nullptr;

    GfxResult result = gfxDeviceCreateRenderBundleCommandEncoder(device, nullptr, &encoder);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

TEST_P(GfxCommandEncoderTest, CreateRenderBundleCommandEncoderWithNullOutput)
{
    GfxRenderBundleEncoderDescriptor desc = {};
    desc.sType = GFX_STRUCTURE_TYPE_RENDER_BUNDLE_ENCODER_DESCRIPTOR;
    desc.label = "test_bundle_encoder";

    GfxResult result = gfxDeviceCreateRenderBundleCommandEncoder(device, &desc, nullptr);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

// ===========================================================================
// Test Instantiation
// ===========================================================================

INSTANTIATE_TEST_SUITE_P(
    AllBackends,
    GfxCommandEncoderTest,
    testing::ValuesIn(getActiveBackends()),
    convertTestParamToString);

} // namespace
