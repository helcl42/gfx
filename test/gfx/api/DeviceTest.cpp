#include "CommonTest.h"

#include <chrono>
#include <cstdint>
#include <thread>
#include <vector>

// C API tests compiled with C++ for GoogleTest compatibility

// ===========================================================================
// Parameterized Tests - Run on both Vulkan and WebGPU backends
// ===========================================================================

namespace {

class GfxDeviceTest : public testing::TestWithParam<GfxBackend> {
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
        adapterDesc.preference = GFX_ADAPTER_PREFERENCE_HIGH_PERFORMANCE;

        if (gfxInstanceRequestAdapter(instance, &adapterDesc, &adapter) != GFX_RESULT_SUCCESS) {
            gfxInstanceDestroy(instance);
            gfxUnloadBackend(backend);
            GTEST_SKIP() << "Failed to get adapter";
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

    GfxBackend backend;
    GfxInstance instance = NULL;
    GfxAdapter adapter = NULL;
    GfxDevice device = NULL;
};

TEST_P(GfxDeviceTest, CreateDestroyDevice)
{
    GfxDeviceDescriptor desc = {};

    GfxResult result = gfxAdapterCreateDevice(adapter, &desc, &device);

    EXPECT_EQ(result, GFX_RESULT_SUCCESS);
    EXPECT_NE(device, nullptr);
}

TEST_P(GfxDeviceTest, CreateDeviceInvalidArguments)
{
    GfxDeviceDescriptor desc = {};

    // NULL output pointer
    GfxResult result = gfxAdapterCreateDevice(adapter, &desc, NULL);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);

    // NULL adapter
    result = gfxAdapterCreateDevice(NULL, &desc, &device);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);

    // NULL descriptor
    result = gfxAdapterCreateDevice(adapter, NULL, &device);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

// A queue request naming a family index the adapter doesn't expose must be rejected before device
// creation. Both backends validate this (WebGPU exposes a single synthetic family).
TEST_P(GfxDeviceTest, CreateDeviceRejectsOutOfRangeQueueFamily)
{
    GfxQueueRequest request = {};
    request.queueFamilyIndex = 1000000u; // no device has anywhere near this many families
    request.queueIndex = 0;
    request.priority = 1.0f;

    GfxDeviceDescriptor desc = {};
    desc.queueRequests = &request;
    desc.queueRequestCount = 1;

    GfxResult result = gfxAdapterCreateDevice(adapter, &desc, &device);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

// End-to-end demonstration of a cross-queue-family ownership transfer (QFOT): a buffer is RELEASED
// from one family and ACQUIRED on another, with a semaphore ordering the two submissions. This is the
// pattern the GfxBufferBarrier::src/dstQueueFamilyIndex fields exist for. Requires >=2 queue families,
// so it skips on single-family implementations (MoltenVK, most software Vulkan).
TEST_P(GfxDeviceTest, MultiFamilyQueueFamilyOwnershipTransfer)
{
    if (runningBackend(adapter) != GFX_BACKEND_VULKAN) {
        GTEST_SKIP() << "queue families / QFOT are a Vulkan concept";
    }

    uint32_t familyCount = 0;
    ASSERT_EQ(gfxAdapterEnumerateQueueFamilies(adapter, &familyCount, nullptr), GFX_RESULT_SUCCESS);
    if (familyCount < 2) {
        GTEST_SKIP() << "QFOT needs >=2 queue families (this device has " << familyCount << ")";
    }
    std::vector<GfxQueueFamilyProperties> families(familyCount);
    ASSERT_EQ(gfxAdapterEnumerateQueueFamilies(adapter, &familyCount, families.data()), GFX_RESULT_SUCCESS);

    uint32_t graphicsFamily = UINT32_MAX;
    for (uint32_t i = 0; i < familyCount; ++i) {
        if (families[i].flags & GFX_QUEUE_FLAG_GRAPHICS) {
            graphicsFamily = i;
            break;
        }
    }
    ASSERT_NE(graphicsFamily, UINT32_MAX);
    const uint32_t otherFamily = (graphicsFamily == 0) ? 1u : 0u; // any family distinct from graphics

    // Create a device with one queue on each family.
    GfxQueueRequest requests[2] = {};
    requests[0] = { graphicsFamily, 0, 1.0f };
    requests[1] = { otherFamily, 0, 1.0f };
    GfxDeviceDescriptor devDesc = {};
    devDesc.queueRequests = requests;
    devDesc.queueRequestCount = 2;

    GfxDevice dev = nullptr;
    ASSERT_EQ(gfxAdapterCreateDevice(adapter, &devDesc, &dev), GFX_RESULT_SUCCESS);

    GfxQueue graphicsQueue = nullptr;
    GfxQueue otherQueue = nullptr;
    ASSERT_EQ(gfxDeviceGetQueueByIndex(dev, graphicsFamily, 0, &graphicsQueue), GFX_RESULT_SUCCESS);
    ASSERT_EQ(gfxDeviceGetQueueByIndex(dev, otherFamily, 0, &otherQueue), GFX_RESULT_SUCCESS);
    ASSERT_NE(graphicsQueue, nullptr);
    ASSERT_NE(otherQueue, nullptr);

    GfxQueueInfo gInfo = {};
    GfxQueueInfo oInfo = {};
    gfxQueueGetInfo(graphicsQueue, &gInfo);
    gfxQueueGetInfo(otherQueue, &oInfo);
    EXPECT_EQ(gInfo.queueFamilyIndex, graphicsFamily);
    EXPECT_EQ(oInfo.queueFamilyIndex, otherFamily);

    GfxBufferDescriptor bufDesc = {};
    bufDesc.size = 256;
    bufDesc.usage = GFX_FLAGS(GFX_BUFFER_USAGE_STORAGE | GFX_BUFFER_USAGE_COPY_DST);
    bufDesc.memoryProperties = GFX_MEMORY_PROPERTY_DEVICE_LOCAL;
    GfxBuffer buffer = nullptr;
    ASSERT_EQ(gfxDeviceCreateBuffer(dev, &bufDesc, &buffer), GFX_RESULT_SUCCESS);

    // RELEASE barrier recorded on the source (other) family's queue.
    GfxBufferBarrier release = {};
    release.buffer = buffer;
    release.size = GFX_WHOLE_SIZE; // cover the whole buffer (0 is a zero-length range, not whole)
    release.srcStageMask = GFX_PIPELINE_STAGE_TRANSFER;
    release.dstStageMask = GFX_PIPELINE_STAGE_BOTTOM_OF_PIPE;
    release.srcAccessMask = GFX_ACCESS_TRANSFER_WRITE;
    release.dstAccessMask = GFX_ACCESS_NONE;
    release.srcQueueFamilyIndex = otherFamily;
    release.dstQueueFamilyIndex = graphicsFamily;

    GfxCommandEncoderDescriptor releaseDesc = {};
    releaseDesc.queue = otherQueue;
    GfxCommandEncoder releaseEnc = nullptr;
    ASSERT_EQ(gfxDeviceCreateCommandEncoder(dev, &releaseDesc, &releaseEnc), GFX_RESULT_SUCCESS);
    ASSERT_EQ(gfxCommandEncoderBegin(releaseEnc), GFX_RESULT_SUCCESS);
    GfxPipelineBarrierDescriptor releaseBarrier = {};
    releaseBarrier.bufferBarriers = &release;
    releaseBarrier.bufferBarrierCount = 1;
    ASSERT_EQ(gfxCommandEncoderPipelineBarrier(releaseEnc, &releaseBarrier), GFX_RESULT_SUCCESS);
    ASSERT_EQ(gfxCommandEncoderEnd(releaseEnc), GFX_RESULT_SUCCESS);

    // ACQUIRE barrier on the graphics queue (same family indices; opposite stage/access scopes).
    GfxBufferBarrier acquire = release;
    acquire.srcStageMask = GFX_PIPELINE_STAGE_TOP_OF_PIPE;
    acquire.dstStageMask = GFX_PIPELINE_STAGE_FRAGMENT_SHADER;
    acquire.srcAccessMask = GFX_ACCESS_NONE;
    acquire.dstAccessMask = GFX_ACCESS_SHADER_READ;

    GfxCommandEncoderDescriptor acquireDesc = {};
    acquireDesc.queue = graphicsQueue;
    GfxCommandEncoder acquireEnc = nullptr;
    ASSERT_EQ(gfxDeviceCreateCommandEncoder(dev, &acquireDesc, &acquireEnc), GFX_RESULT_SUCCESS);
    ASSERT_EQ(gfxCommandEncoderBegin(acquireEnc), GFX_RESULT_SUCCESS);
    GfxPipelineBarrierDescriptor acquireBarrier = {};
    acquireBarrier.bufferBarriers = &acquire;
    acquireBarrier.bufferBarrierCount = 1;
    ASSERT_EQ(gfxCommandEncoderPipelineBarrier(acquireEnc, &acquireBarrier), GFX_RESULT_SUCCESS);
    ASSERT_EQ(gfxCommandEncoderEnd(acquireEnc), GFX_RESULT_SUCCESS);

    // The release (source queue) must complete before the acquire (dest queue): order with a semaphore.
    GfxSemaphoreDescriptor semDesc = {};
    semDesc.sType = GFX_STRUCTURE_TYPE_SEMAPHORE_DESCRIPTOR;
    semDesc.type = GFX_SEMAPHORE_TYPE_BINARY;
    GfxSemaphore handoff = nullptr;
    ASSERT_EQ(gfxDeviceCreateSemaphore(dev, &semDesc, &handoff), GFX_RESULT_SUCCESS);

    GfxSubmitDescriptor releaseSubmit = {};
    releaseSubmit.commandEncoders = &releaseEnc;
    releaseSubmit.commandEncoderCount = 1;
    releaseSubmit.signalSemaphores = &handoff;
    releaseSubmit.signalSemaphoreCount = 1;
    EXPECT_EQ(gfxQueueSubmit(graphicsQueue, &releaseSubmit), GFX_RESULT_ERROR_INVALID_ARGUMENT);
    EXPECT_EQ(gfxQueueSubmit(otherQueue, &releaseSubmit), GFX_RESULT_SUCCESS);

    const GfxPipelineStageFlags waitStage = GFX_PIPELINE_STAGE_FRAGMENT_SHADER;
    GfxSubmitDescriptor acquireSubmit = {};
    acquireSubmit.commandEncoders = &acquireEnc;
    acquireSubmit.commandEncoderCount = 1;
    acquireSubmit.waitSemaphores = &handoff;
    acquireSubmit.waitStages = &waitStage;
    acquireSubmit.waitSemaphoreCount = 1;
    EXPECT_EQ(gfxQueueSubmit(graphicsQueue, &acquireSubmit), GFX_RESULT_SUCCESS);

    gfxDeviceWaitIdle(dev);

    gfxSemaphoreDestroy(handoff);
    gfxCommandEncoderDestroy(acquireEnc);
    gfxCommandEncoderDestroy(releaseEnc);
    gfxBufferDestroy(buffer);
    gfxDeviceDestroy(dev);
}

TEST_P(GfxDeviceTest, GetDefaultQueue)
{
    GfxDeviceDescriptor desc = {};

    GfxResult result = gfxAdapterCreateDevice(adapter, &desc, &device);
    ASSERT_EQ(result, GFX_RESULT_SUCCESS);
    ASSERT_NE(device, nullptr);

    GfxQueue queue = NULL;
    result = gfxDeviceGetQueue(device, &queue);

    EXPECT_EQ(result, GFX_RESULT_SUCCESS);
    EXPECT_NE(queue, nullptr);
}

TEST_P(GfxDeviceTest, GetQueueByIndex)
{
    // Get queue families first
    uint32_t queueFamilyCount = 0;
    GfxResult result = gfxAdapterEnumerateQueueFamilies(adapter, &queueFamilyCount, NULL);
    ASSERT_EQ(result, GFX_RESULT_SUCCESS);

    if (queueFamilyCount == 0) {
        GTEST_SKIP() << "No queue families available";
    }

    GfxQueueFamilyProperties* queueFamilies = new GfxQueueFamilyProperties[queueFamilyCount];
    result = gfxAdapterEnumerateQueueFamilies(adapter, &queueFamilyCount, queueFamilies);
    ASSERT_EQ(result, GFX_RESULT_SUCCESS);

    // Create device
    GfxDeviceDescriptor desc = {};

    result = gfxAdapterCreateDevice(adapter, &desc, &device);
    ASSERT_EQ(result, GFX_RESULT_SUCCESS);

    // Try to get queue from first family
    GfxQueue queue = NULL;
    result = gfxDeviceGetQueueByIndex(device, 0, 0, &queue);

    EXPECT_EQ(result, GFX_RESULT_SUCCESS);
    EXPECT_NE(queue, nullptr);

    delete[] queueFamilies;
}

TEST_P(GfxDeviceTest, GetQueueInvalidArguments)
{
    GfxDeviceDescriptor desc = {};

    GfxResult result = gfxAdapterCreateDevice(adapter, &desc, &device);
    ASSERT_EQ(result, GFX_RESULT_SUCCESS);

    // NULL device
    GfxQueue queue = NULL;
    result = gfxDeviceGetQueue(NULL, &queue);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);

    // NULL output pointer
    result = gfxDeviceGetQueue(device, NULL);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);

    // NULL device for GetQueueByIndex
    result = gfxDeviceGetQueueByIndex(NULL, 0, 0, &queue);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);

    // NULL output pointer for GetQueueByIndex
    result = gfxDeviceGetQueueByIndex(device, 0, 0, NULL);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

TEST_P(GfxDeviceTest, GetQueueInvalidIndex)
{
    GfxDeviceDescriptor desc = {};

    GfxResult result = gfxAdapterCreateDevice(adapter, &desc, &device);
    ASSERT_EQ(result, GFX_RESULT_SUCCESS);

    // Try to get queue with invalid family index
    GfxQueue queue = NULL;
    result = gfxDeviceGetQueueByIndex(device, 9999, 0, &queue);

    EXPECT_NE(result, GFX_RESULT_SUCCESS);
}

TEST_P(GfxDeviceTest, WaitIdle)
{
    GfxDeviceDescriptor desc = {};

    GfxResult result = gfxAdapterCreateDevice(adapter, &desc, &device);
    ASSERT_EQ(result, GFX_RESULT_SUCCESS);

    result = gfxDeviceWaitIdle(device);
    EXPECT_EQ(result, GFX_RESULT_SUCCESS);
}

TEST_P(GfxDeviceTest, GetLimits)
{
    GfxDeviceDescriptor desc = {};

    GfxResult result = gfxAdapterCreateDevice(adapter, &desc, &device);
    ASSERT_EQ(result, GFX_RESULT_SUCCESS);

    GfxDeviceLimits limits = {};
    result = gfxDeviceGetLimits(device, &limits);

    EXPECT_EQ(result, GFX_RESULT_SUCCESS);
    EXPECT_GT(limits.maxBufferSize, 0u);
    EXPECT_GT(limits.maxTextureDimension2D, 0u);
    EXPECT_GT(limits.maxBindGroups, 0u);
    EXPECT_GT(limits.maxColorAttachments, 0u);
    EXPECT_GT(limits.maxVertexAttributes, 0u);
    EXPECT_GT(limits.maxVertexBuffers, 0u);
    EXPECT_GT(limits.maxVertexBufferArrayStride, 0u);
    EXPECT_GT(limits.maxSamplerAnisotropy, 0u);
    EXPECT_GT(limits.maxComputeWorkgroupSizeX, 0u);
    EXPECT_GT(limits.maxComputeWorkgroupSizeY, 0u);
    EXPECT_GT(limits.maxComputeWorkgroupSizeZ, 0u);
    EXPECT_GT(limits.maxComputeInvocationsPerWorkgroup, 0u);
    EXPECT_GT(limits.maxComputeWorkgroupsPerDimension, 0u);
    EXPECT_GT(limits.maxComputeWorkgroupStorageSize, 0u);
}

// Devices are created with the adapter's full limits (Vulkan semantics on both
// backends; the WebGPU backend requests the adapter limits instead of the defaults)
TEST_P(GfxDeviceTest, DeviceLimitsMatchAdapterLimits)
{
    GfxDeviceDescriptor desc = {};
    ASSERT_EQ(gfxAdapterCreateDevice(adapter, &desc, &device), GFX_RESULT_SUCCESS);

    GfxDeviceLimits adapterLimits = {};
    GfxDeviceLimits deviceLimits = {};
    ASSERT_EQ(gfxAdapterGetLimits(adapter, &adapterLimits), GFX_RESULT_SUCCESS);
    ASSERT_EQ(gfxDeviceGetLimits(device, &deviceLimits), GFX_RESULT_SUCCESS);

    EXPECT_EQ(deviceLimits.maxTextureDimension2D, adapterLimits.maxTextureDimension2D);
    EXPECT_EQ(deviceLimits.maxTextureDimension3D, adapterLimits.maxTextureDimension3D);
    EXPECT_EQ(deviceLimits.maxTextureArrayLayers, adapterLimits.maxTextureArrayLayers);
    EXPECT_EQ(deviceLimits.maxBufferSize, adapterLimits.maxBufferSize);
    EXPECT_EQ(deviceLimits.maxBindGroups, adapterLimits.maxBindGroups);
    EXPECT_EQ(deviceLimits.maxColorAttachments, adapterLimits.maxColorAttachments);
    EXPECT_EQ(deviceLimits.maxComputeInvocationsPerWorkgroup, adapterLimits.maxComputeInvocationsPerWorkgroup);
    EXPECT_EQ(deviceLimits.maxComputeWorkgroupStorageSize, adapterLimits.maxComputeWorkgroupStorageSize);
}

TEST_P(GfxDeviceTest, MultipleDevices)
{
    // WebGPU backend doesn't support multiple devices from the same adapter
    if (runningBackend(adapter) == GFX_BACKEND_WEBGPU) {
        GTEST_SKIP() << "WebGPU doesn't support multiple devices from same adapter";
    }

    GfxDeviceDescriptor desc = {};

    GfxDevice device1 = NULL;
    GfxDevice device2 = NULL;

    GfxResult result1 = gfxAdapterCreateDevice(adapter, &desc, &device1);
    GfxResult result2 = gfxAdapterCreateDevice(adapter, &desc, &device2);

    EXPECT_EQ(result1, GFX_RESULT_SUCCESS);
    EXPECT_EQ(result2, GFX_RESULT_SUCCESS);
    EXPECT_NE(device1, nullptr);
    EXPECT_NE(device2, nullptr);
    EXPECT_NE(device1, device2);

    if (device1) {
        gfxDeviceDestroy(device1);
    }
    if (device2) {
        gfxDeviceDestroy(device2);
    }
}

// ===========================================================================
// Test Instantiation
// ===========================================================================

inline std::vector<GfxBackend> GetActiveBackends()
{
    return {
#if defined(GFX_ENABLE_VULKAN)
        GFX_BACKEND_VULKAN,
#endif
#if defined(GFX_ENABLE_WEBGPU)
        GFX_BACKEND_WEBGPU,
#endif
    };
}

TEST_P(GfxDeviceTest, GetNativeHandle)
{
    SKIP_NATIVE_HANDLES_ON_REMOTE();

    GfxDeviceDescriptor desc = {};
    GfxResult result = gfxAdapterCreateDevice(adapter, &desc, &device);
    ASSERT_EQ(result, GFX_RESULT_SUCCESS);
    ASSERT_NE(device, nullptr);

    void* handle = nullptr;
    result = gfxDeviceGetNativeHandle(device, &handle);
    EXPECT_EQ(result, GFX_RESULT_SUCCESS);
    EXPECT_NE(handle, nullptr);
}

TEST_P(GfxDeviceTest, GetNativeHandleNullDevice)
{
    void* handle = nullptr;
    GfxResult result = gfxDeviceGetNativeHandle(nullptr, &handle);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

TEST_P(GfxDeviceTest, GetNativeHandleNullOutput)
{
    GfxDeviceDescriptor desc = {};
    GfxResult result = gfxAdapterCreateDevice(adapter, &desc, &device);
    ASSERT_EQ(result, GFX_RESULT_SUCCESS);

    result = gfxDeviceGetNativeHandle(device, nullptr);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

INSTANTIATE_TEST_SUITE_P(
    AllBackends,
    GfxDeviceTest,
    testing::ValuesIn(getActiveBackends()),
    convertTestParamToString);

// ===========================================================================
// Non-Parameterized Tests - Backend-independent functionality
// ===========================================================================

TEST(GfxDeviceTestNonParam, DestroyNullDevice)
{
    GfxResult result = gfxDeviceDestroy(NULL);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

TEST_P(GfxDeviceTest, SupportsShaderFormatSPIRV)
{
    GfxDeviceDescriptor desc = {};
    GfxResult result = gfxAdapterCreateDevice(adapter, &desc, &device);
    ASSERT_EQ(result, GFX_RESULT_SUCCESS);
    ASSERT_NE(device, nullptr);

    bool supported = false;
    result = gfxDeviceSupportsShaderFormat(device, GFX_SHADER_SOURCE_SPIRV, &supported);

    EXPECT_EQ(result, GFX_RESULT_SUCCESS);
    // Both Vulkan and WebGPU support SPIR-V (except Emscripten)
    EXPECT_TRUE(supported);
}

TEST_P(GfxDeviceTest, SupportsShaderFormatWGSL)
{
    GfxDeviceDescriptor desc = {};
    GfxResult result = gfxAdapterCreateDevice(adapter, &desc, &device);
    ASSERT_EQ(result, GFX_RESULT_SUCCESS);
    ASSERT_NE(device, nullptr);

    bool supported = false;
    result = gfxDeviceSupportsShaderFormat(device, GFX_SHADER_SOURCE_WGSL, &supported);

    EXPECT_EQ(result, GFX_RESULT_SUCCESS);
    // Vulkan doesn't support WGSL, WebGPU does
    if (runningBackend(adapter) == GFX_BACKEND_VULKAN) {
        EXPECT_FALSE(supported);
    } else {
        EXPECT_TRUE(supported);
    }
}

TEST_P(GfxDeviceTest, SupportsShaderFormatNullDevice)
{
    bool supported = false;
    GfxResult result = gfxDeviceSupportsShaderFormat(NULL, GFX_SHADER_SOURCE_SPIRV, &supported);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

TEST_P(GfxDeviceTest, SupportsShaderFormatNullOutput)
{
    GfxDeviceDescriptor desc = {};
    GfxResult result = gfxAdapterCreateDevice(adapter, &desc, &device);
    ASSERT_EQ(result, GFX_RESULT_SUCCESS);
    ASSERT_NE(device, nullptr);

    result = gfxDeviceSupportsShaderFormat(device, GFX_SHADER_SOURCE_SPIRV, NULL);
    EXPECT_EQ(result, GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

TEST_P(GfxDeviceTest, SupportsFormat)
{
    GfxDeviceDescriptor desc = {};
    ASSERT_EQ(gfxAdapterCreateDevice(adapter, &desc, &device), GFX_RESULT_SUCCESS);

    bool supported = false;
    EXPECT_EQ(gfxDeviceSupportsFormat(device, GFX_FORMAT_R8G8B8A8_UNORM, &supported), GFX_RESULT_SUCCESS);
    EXPECT_TRUE(supported);
}

TEST_P(GfxDeviceTest, SupportsFormatNullDevice)
{
    bool supported = false;
    EXPECT_EQ(gfxDeviceSupportsFormat(NULL, GFX_FORMAT_R8G8B8A8_UNORM, &supported), GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

TEST_P(GfxDeviceTest, SupportsFormatNullOutput)
{
    GfxDeviceDescriptor desc = {};
    ASSERT_EQ(gfxAdapterCreateDevice(adapter, &desc, &device), GFX_RESULT_SUCCESS);

    EXPECT_EQ(gfxDeviceSupportsFormat(device, GFX_FORMAT_R8G8B8A8_UNORM, NULL), GFX_RESULT_ERROR_INVALID_ARGUMENT);
}

TEST_P(GfxDeviceTest, CreateTimelineSemaphoreRequiresExtension)
{
    GfxDeviceDescriptor desc = {};
    ASSERT_EQ(gfxAdapterCreateDevice(adapter, &desc, &device), GFX_RESULT_SUCCESS);

    GfxSemaphoreDescriptor semaphoreDesc = {};
    semaphoreDesc.type = GFX_SEMAPHORE_TYPE_TIMELINE;

    GfxSemaphore semaphore = nullptr;
    EXPECT_EQ(gfxDeviceCreateSemaphore(device, &semaphoreDesc, &semaphore), GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED);
    EXPECT_EQ(semaphore, nullptr);
}

TEST_P(GfxDeviceTest, CreateMultiviewRenderPassRequiresExtension)
{
    GfxDeviceDescriptor desc = {};
    ASSERT_EQ(gfxAdapterCreateDevice(adapter, &desc, &device), GFX_RESULT_SUCCESS);

    GfxRenderPassColorAttachment colorAttachment = {};
    colorAttachment.target.format = GFX_FORMAT_R8G8B8A8_UNORM;
    colorAttachment.target.sampleCount = GFX_SAMPLE_COUNT_1;
    colorAttachment.target.ops.loadOp = GFX_LOAD_OP_CLEAR;
    colorAttachment.target.ops.storeOp = GFX_STORE_OP_STORE;
    colorAttachment.target.finalLayout = GFX_TEXTURE_LAYOUT_COLOR_ATTACHMENT;

    GfxRenderPassMultiviewDescriptor multiviewDesc = {};
    multiviewDesc.sType = GFX_STRUCTURE_TYPE_RENDER_PASS_MULTIVIEW_DESCRIPTOR;
    multiviewDesc.viewMask = 0x3;

    GfxRenderPassDescriptor renderPassDesc = {};
    renderPassDesc.pNext = &multiviewDesc;
    renderPassDesc.colorAttachments = &colorAttachment;
    renderPassDesc.colorAttachmentCount = 1;

    GfxRenderPass renderPass = nullptr;
    EXPECT_EQ(gfxDeviceCreateRenderPass(device, &renderPassDesc, &renderPass), GFX_RESULT_ERROR_FEATURE_NOT_SUPPORTED);
    EXPECT_EQ(renderPass, nullptr);
}

// Access flags for layout tests
TEST_P(GfxDeviceTest, GetAccessFlagsForLayout)
{
    GfxDeviceDescriptor desc = {};
    ASSERT_EQ(gfxAdapterCreateDevice(adapter, &desc, &device), GFX_RESULT_SUCCESS);

    struct {
        GfxTextureLayout layout;
        GfxAccessFlags vulkanAccess;
    } const cases[] = {
        { GFX_TEXTURE_LAYOUT_UNDEFINED, GFX_ACCESS_NONE },
        { GFX_TEXTURE_LAYOUT_GENERAL, GFX_ACCESS_MEMORY_READ | GFX_ACCESS_MEMORY_WRITE },
        { GFX_TEXTURE_LAYOUT_COLOR_ATTACHMENT, GFX_ACCESS_COLOR_ATTACHMENT_READ | GFX_ACCESS_COLOR_ATTACHMENT_WRITE },
        { GFX_TEXTURE_LAYOUT_DEPTH_STENCIL_ATTACHMENT, GFX_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ | GFX_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE },
        { GFX_TEXTURE_LAYOUT_DEPTH_STENCIL_READ_ONLY, GFX_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ | GFX_ACCESS_SHADER_READ },
        { GFX_TEXTURE_LAYOUT_SHADER_READ_ONLY, GFX_ACCESS_SHADER_READ },
        { GFX_TEXTURE_LAYOUT_TRANSFER_SRC, GFX_ACCESS_TRANSFER_READ },
        { GFX_TEXTURE_LAYOUT_TRANSFER_DST, GFX_ACCESS_TRANSFER_WRITE },
        { GFX_TEXTURE_LAYOUT_PRESENT_SRC, GFX_ACCESS_NONE },
    };
    // WebGPU synchronizes implicitly, so it reports no access for any layout
    for (const auto& c : cases) {
        const GfxAccessFlags expected = (runningBackend(adapter) == GFX_BACKEND_VULKAN) ? c.vulkanAccess : GfxAccessFlags{ GFX_ACCESS_NONE };
        EXPECT_EQ(gfxDeviceGetAccessFlagsForLayout(device, c.layout), expected) << "layout " << c.layout;
    }
}

TEST_P(GfxDeviceTest, ARemoteServerRefusesADeviceDestroyedBeforeItsObjects)
{
    if (backend != GFX_BACKEND_REMOTE) {
        GTEST_SKIP() << "Only a remote server checks the order of destruction";
    }
    GfxDeviceDescriptor deviceDesc = {};
    deviceDesc.sType = GFX_STRUCTURE_TYPE_DEVICE_DESCRIPTOR;
    ASSERT_EQ(gfxAdapterCreateDevice(adapter, &deviceDesc, &device), GFX_RESULT_SUCCESS);
    GfxBufferDescriptor bufferDesc = {};
    bufferDesc.sType = GFX_STRUCTURE_TYPE_BUFFER_DESCRIPTOR;
    bufferDesc.size = 256;
    bufferDesc.usage = GFX_FLAGS(GFX_BUFFER_USAGE_MAP_WRITE | GFX_BUFFER_USAGE_COPY_SRC);
    bufferDesc.memoryProperties = GFX_FLAGS(GFX_MEMORY_PROPERTY_HOST_VISIBLE | GFX_MEMORY_PROPERTY_HOST_COHERENT);
    GfxBuffer buffer = nullptr;
    ASSERT_EQ(gfxDeviceCreateBuffer(device, &bufferDesc, &buffer), GFX_RESULT_SUCCESS);
    void* mapped = nullptr;
    ASSERT_EQ(gfxBufferMap(buffer, 0, bufferDesc.size, &mapped), GFX_RESULT_SUCCESS);

    gfxDeviceDestroy(device);
    EXPECT_EQ(gfxBufferUnmap(buffer), GFX_RESULT_SUCCESS);
    EXPECT_EQ(gfxBufferDestroy(buffer), GFX_RESULT_SUCCESS);

    ASSERT_EQ(gfxAdapterCreateDevice(adapter, &deviceDesc, &device), GFX_RESULT_SUCCESS);
    ASSERT_EQ(gfxDeviceCreateBuffer(device, &bufferDesc, &buffer), GFX_RESULT_SUCCESS);
    EXPECT_EQ(gfxBufferMap(buffer, 0, bufferDesc.size, &mapped), GFX_RESULT_SUCCESS);
    EXPECT_EQ(gfxBufferUnmap(buffer), GFX_RESULT_SUCCESS);
    EXPECT_EQ(gfxBufferDestroy(buffer), GFX_RESULT_SUCCESS);
}

TEST_P(GfxDeviceTest, ARemoteWaitOnADestroyedFenceEnds)
{
    if (backend != GFX_BACKEND_REMOTE) {
        GTEST_SKIP() << "Only a remote server holds a wait while the client destroys its fence";
    }
    GfxDeviceDescriptor deviceDesc = {};
    deviceDesc.sType = GFX_STRUCTURE_TYPE_DEVICE_DESCRIPTOR;
    ASSERT_EQ(gfxAdapterCreateDevice(adapter, &deviceDesc, &device), GFX_RESULT_SUCCESS);
    GfxFenceDescriptor fenceDesc = {};
    fenceDesc.sType = GFX_STRUCTURE_TYPE_FENCE_DESCRIPTOR;
    GfxFence fence = nullptr;
    ASSERT_EQ(gfxDeviceCreateFence(device, &fenceDesc, &fence), GFX_RESULT_SUCCESS);

    const auto start = std::chrono::steady_clock::now();
    GfxResult waited = GFX_RESULT_SUCCESS;
    std::thread waiter([&] { waited = gfxFenceWait(fence, std::chrono::nanoseconds(std::chrono::seconds(10)).count()); });
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    gfxFenceDestroy(fence);
    // A call also sends the commands batched before it
    EXPECT_EQ(gfxDeviceWaitIdle(device), GFX_RESULT_SUCCESS);
    waiter.join();
    EXPECT_EQ(waited, GFX_RESULT_ERROR_NOT_FOUND);
    EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::seconds(5));
}

} // namespace
